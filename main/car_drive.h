#pragma once

#include <cstdint>
#include <string>

#include <esp_err.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

enum class MotorId : int {
    FrontLeft = 0,
    FrontRight = 1,
    RearLeft = 2,
    RearRight = 3,
};

struct CarState {
    std::string action;
    int speed;
    bool enabled;
    int fl;
    int fr;
    int rl;
    int rr;
};

class CarDrive {
public:
    static CarDrive &GetInstance();

    esp_err_t Init();

    void SetEnabled(bool enabled);
    void SetSpeed(int speed_pct);
    void SetMotor(MotorId id, int speed_pct);
    void SetDifferential(int left_pct, int right_pct, const std::string &action_label = "XBOX");
    void ExecuteCommand(const std::string &cmd, int speed_pct = -1);
    CarState GetState() const;

private:
    CarDrive() = default;

    struct MotorChannel {
        int in1;
        int in2;
        int ledc_ch;
        int speed; // -100..100
        int mode;  // 0=coast, 1=fwd, -1=rev, 2=brake
    };

    void ApplyMotorLocked(MotorChannel &m, int speed_pct, bool brake = false);
    void StopAllLocked(bool brake);

    SemaphoreHandle_t mutex_ = nullptr;
    MotorChannel motors_[4] = {};
    std::string action_ = "STOP";
    int default_speed_ = 60;
    bool enabled_ = true;
};
