#include "car_drive.h"

#include <algorithm>

#include <driver/gpio.h>
#include <driver/ledc.h>
#include <esp_check.h>
#include <esp_log.h>

#include "board_pins.h"

static const char *TAG = "car_drive";

static constexpr ledc_timer_t kMotorLedcTimer = LEDC_TIMER_1;
static constexpr uint32_t kMotorPwmFreqHz = 20000; // 20kHz 超出人耳听觉范围，消除啸叫
static constexpr uint32_t kMotorMaxDuty = 1023;    // 10-bit

CarDrive &CarDrive::GetInstance()
{
    static CarDrive instance;
    return instance;
}

esp_err_t CarDrive::Init()
{
    mutex_ = xSemaphoreCreateMutex();
    if (!mutex_) {
        return ESP_ERR_NO_MEM;
    }

    motors_[0] = {PIN_M_FL_IN1, PIN_M_FL_IN2, LEDC_CHANNEL_1, 0, 0};
    motors_[1] = {PIN_M_FR_IN1, PIN_M_FR_IN2, LEDC_CHANNEL_2, 0, 0};
    motors_[2] = {PIN_M_RL_IN1, PIN_M_RL_IN2, LEDC_CHANNEL_3, 0, 0};
    motors_[3] = {PIN_M_RR_IN1, PIN_M_RR_IN2, LEDC_CHANNEL_4, 0, 0};

    // 1. 初始化 STBY 引脚，上电先保持低电平防止电机抖动
    gpio_config_t stby_cfg = {};
    stby_cfg.pin_bit_mask = (1ULL << PIN_MOTOR_STBY);
    stby_cfg.mode = GPIO_MODE_OUTPUT;
    ESP_RETURN_ON_ERROR(gpio_config(&stby_cfg), TAG, "stby gpio init failed");
    gpio_set_level(PIN_MOTOR_STBY, 0);

    // 2. 初始化 8 个电机输入脚为低电平
    uint64_t motor_mask = 0;
    for (auto &m : motors_) {
        motor_mask |= (1ULL << m.in1) | (1ULL << m.in2);
    }
    gpio_config_t motor_cfg = {};
    motor_cfg.pin_bit_mask = motor_mask;
    motor_cfg.mode = GPIO_MODE_OUTPUT;
    ESP_RETURN_ON_ERROR(gpio_config(&motor_cfg), TAG, "motor gpio init failed");
    for (auto &m : motors_) {
        gpio_set_level(static_cast<gpio_num_t>(m.in1), 0);
        gpio_set_level(static_cast<gpio_num_t>(m.in2), 0);
    }

    // 3. 初始化电机 PWM 定时器 (LEDC_TIMER_1, 2kHz, 10-bit)
    ledc_timer_config_t timer_cfg = {};
    timer_cfg.speed_mode = LEDC_LOW_SPEED_MODE;
    timer_cfg.timer_num = kMotorLedcTimer;
    timer_cfg.duty_resolution = LEDC_TIMER_10_BIT;
    timer_cfg.freq_hz = kMotorPwmFreqHz;
    timer_cfg.clk_cfg = LEDC_AUTO_CLK;
    ESP_RETURN_ON_ERROR(ledc_timer_config(&timer_cfg), TAG, "motor ledc timer init failed");

    // 初始化默认使能 STBY
    enabled_ = true;
    gpio_set_level(PIN_MOTOR_STBY, 1);

    ESP_LOGI(TAG, "DRV8833 四驱控制初始化完成 (STBY=GPIO%d)", PIN_MOTOR_STBY);
    return ESP_OK;
}

static void SetPinOutputLevel(int pin, int level)
{
    gpio_num_t g = static_cast<gpio_num_t>(pin);
    gpio_reset_pin(g);
    gpio_set_direction(g, GPIO_MODE_OUTPUT);
    gpio_set_level(g, level);
}

static void AttachLedcToPin(int ch, int pin, uint32_t duty)
{
    ledc_channel_config_t cfg = {};
    cfg.speed_mode = LEDC_LOW_SPEED_MODE;
    cfg.channel = static_cast<ledc_channel_t>(ch);
    cfg.timer_sel = kMotorLedcTimer;
    cfg.gpio_num = pin;
    cfg.duty = duty;
    cfg.hpoint = 0;
    ledc_channel_config(&cfg);
}

void CarDrive::ApplyMotorLocked(MotorChannel &m, int speed_pct, bool brake)
{
    speed_pct = std::max(-100, std::min(100, speed_pct));
    ledc_channel_t ch = static_cast<ledc_channel_t>(m.ledc_ch);

    if (brake) {
        if (m.mode == 1 || m.mode == -1) {
            ledc_stop(LEDC_LOW_SPEED_MODE, ch, 0);
        }
        SetPinOutputLevel(m.in1, 1);
        SetPinOutputLevel(m.in2, 1);
        m.speed = 0;
        m.mode = 2;
        return;
    }

    if (speed_pct == 0) {
        if (m.mode == 1 || m.mode == -1) {
            ledc_stop(LEDC_LOW_SPEED_MODE, ch, 0);
        }
        SetPinOutputLevel(m.in1, 0);
        SetPinOutputLevel(m.in2, 0);
        m.speed = 0;
        m.mode = 0;
        return;
    }

    // DRV8833 慢衰减 (Slow Decay) 模式：低速扭矩更强
    // 正转: IN1=HIGH, IN2=PWM(1023 - duty)；反转: IN2=HIGH, IN1=PWM(1023 - duty)
    uint32_t drive_duty = (kMotorMaxDuty * static_cast<uint32_t>(std::abs(speed_pct))) / 100;
    uint32_t inv_duty = kMotorMaxDuty - drive_duty;

    if (speed_pct > 0) {
        if (m.mode != 1) {
            if (m.mode == -1) {
                ledc_stop(LEDC_LOW_SPEED_MODE, ch, 1);
            }
            SetPinOutputLevel(m.in1, 1);
            AttachLedcToPin(m.ledc_ch, m.in2, inv_duty);
            m.mode = 1;
        } else {
            ledc_set_duty(LEDC_LOW_SPEED_MODE, ch, inv_duty);
            ledc_update_duty(LEDC_LOW_SPEED_MODE, ch);
        }
    } else {
        if (m.mode != -1) {
            if (m.mode == 1) {
                ledc_stop(LEDC_LOW_SPEED_MODE, ch, 1);
            }
            SetPinOutputLevel(m.in2, 1);
            AttachLedcToPin(m.ledc_ch, m.in1, inv_duty);
            m.mode = -1;
        } else {
            ledc_set_duty(LEDC_LOW_SPEED_MODE, ch, inv_duty);
            ledc_update_duty(LEDC_LOW_SPEED_MODE, ch);
        }
    }
    m.speed = speed_pct;
}

void CarDrive::StopAllLocked(bool brake)
{
    for (auto &m : motors_) {
        ApplyMotorLocked(m, 0, brake);
    }
}

void CarDrive::SetEnabled(bool enabled)
{
    xSemaphoreTake(mutex_, portMAX_DELAY);
    enabled_ = enabled;
    if (!enabled_) {
        StopAllLocked(false);
        action_ = "STANDBY";
    } else if (action_ == "STANDBY") {
        action_ = "STOP";
    }
    gpio_set_level(PIN_MOTOR_STBY, enabled_ ? 1 : 0);
    xSemaphoreGive(mutex_);
}

void CarDrive::SetSpeed(int speed_pct)
{
    xSemaphoreTake(mutex_, portMAX_DELAY);
    default_speed_ = std::max(0, std::min(100, speed_pct));
    // 运行中实时按当前方向更新每个正在转动的电机速度
    if (enabled_) {
        for (auto &m : motors_) {
            if (m.speed > 0) {
                ApplyMotorLocked(m, default_speed_, false);
            } else if (m.speed < 0) {
                ApplyMotorLocked(m, -default_speed_, false);
            }
        }
    }
    xSemaphoreGive(mutex_);
}

void CarDrive::SetMotor(MotorId id, int speed_pct)
{
    int idx = static_cast<int>(id);
    if (idx < 0 || idx > 3) {
        return;
    }
    xSemaphoreTake(mutex_, portMAX_DELAY);
    if (!enabled_) {
        enabled_ = true;
        gpio_set_level(PIN_MOTOR_STBY, 1);
    }
    ApplyMotorLocked(motors_[idx], speed_pct, false);
    action_ = "CUSTOM";
    xSemaphoreGive(mutex_);
}

void CarDrive::SetDifferential(int left_pct, int right_pct, const std::string &action_label)
{
    xSemaphoreTake(mutex_, portMAX_DELAY);
    if (!enabled_ && (left_pct != 0 || right_pct != 0)) {
        enabled_ = true;
        gpio_set_level(PIN_MOTOR_STBY, 1);
    }
    ApplyMotorLocked(motors_[0], left_pct, false);
    ApplyMotorLocked(motors_[2], left_pct, false);
    ApplyMotorLocked(motors_[1], right_pct, false);
    ApplyMotorLocked(motors_[3], right_pct, false);
    action_ = action_label;
    xSemaphoreGive(mutex_);
}

void CarDrive::ExecuteCommand(const std::string &cmd, int speed_pct)
{
    xSemaphoreTake(mutex_, portMAX_DELAY);
    if (speed_pct >= 0) {
        default_speed_ = std::max(0, std::min(100, speed_pct));
    }
    int spd = default_speed_;

    if (cmd == "stop") {
        StopAllLocked(false);
        action_ = "STOP";
    } else if (cmd == "brake") {
        StopAllLocked(true);
        action_ = "BRAKE";
    } else {
        if (!enabled_) {
            enabled_ = true;
            gpio_set_level(PIN_MOTOR_STBY, 1);
        }
        if (cmd == "forward") {
            ApplyMotorLocked(motors_[0], spd);
            ApplyMotorLocked(motors_[1], spd);
            ApplyMotorLocked(motors_[2], spd);
            ApplyMotorLocked(motors_[3], spd);
            action_ = "FORWARD";
        } else if (cmd == "backward") {
            ApplyMotorLocked(motors_[0], -spd);
            ApplyMotorLocked(motors_[1], -spd);
            ApplyMotorLocked(motors_[2], -spd);
            ApplyMotorLocked(motors_[3], -spd);
            action_ = "BACKWARD";
        } else if (cmd == "left") {
            ApplyMotorLocked(motors_[0], -spd);
            ApplyMotorLocked(motors_[1], spd);
            ApplyMotorLocked(motors_[2], -spd);
            ApplyMotorLocked(motors_[3], spd);
            action_ = "LEFT";
        } else if (cmd == "right") {
            ApplyMotorLocked(motors_[0], spd);
            ApplyMotorLocked(motors_[1], -spd);
            ApplyMotorLocked(motors_[2], spd);
            ApplyMotorLocked(motors_[3], -spd);
            action_ = "RIGHT";
        }
    }
    xSemaphoreGive(mutex_);
}

CarState CarDrive::GetState() const
{
    xSemaphoreTake(mutex_, portMAX_DELAY);
    CarState st{
        action_,
        default_speed_,
        enabled_,
        motors_[0].speed,
        motors_[1].speed,
        motors_[2].speed,
        motors_[3].speed,
    };
    xSemaphoreGive(mutex_);
    return st;
}
