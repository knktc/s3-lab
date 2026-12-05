#pragma once

#include <driver/gpio.h>

// ============================================================
// 1. ST7789 240x320 SPI 显示屏 (ESP32-S3 左侧下方 GPIO9~GPIO14)
// ============================================================
#define LCD_HOST          SPI2_HOST
#define LCD_H_RES         240
#define LCD_V_RES         320
#define LCD_PIXEL_CLK_HZ  (40 * 1000 * 1000)

#define PIN_LCD_BLK       GPIO_NUM_9
#define PIN_LCD_CS        GPIO_NUM_10
#define PIN_LCD_SDA       GPIO_NUM_11   // MOSI (FSPID)
#define PIN_LCD_SCL       GPIO_NUM_12   // SCLK (FSPICLK)
#define PIN_LCD_DC        GPIO_NUM_13
#define PIN_LCD_RES       GPIO_NUM_14

// ============================================================
// 2. 四驱小车 2x DRV8833 电机驱动 (ESP32-S3 右侧排针，避开 35~37/0/45/48/19/20)
// ============================================================
// 两块 DRV8833 共用 STBY (拉高使能，拉低待机)
#define PIN_MOTOR_STBY    GPIO_NUM_21

// DRV8833 #1: 前轮 (左前 FL = A路, 右前 FR = B路)
#define PIN_M_FL_IN1      GPIO_NUM_1    // DRV8833 #1 AIN1
#define PIN_M_FL_IN2      GPIO_NUM_2    // DRV8833 #1 AIN2
#define PIN_M_FR_IN1      GPIO_NUM_42   // DRV8833 #1 BIN1
#define PIN_M_FR_IN2      GPIO_NUM_41   // DRV8833 #1 BIN2

// DRV8833 #2: 后轮 (左后 RL = A路, 右后 RR = B路)
#define PIN_M_RL_IN1      GPIO_NUM_40   // DRV8833 #2 AIN1
#define PIN_M_RL_IN2      GPIO_NUM_39   // DRV8833 #2 AIN2
#define PIN_M_RR_IN1      GPIO_NUM_38   // DRV8833 #2 BIN1
#define PIN_M_RR_IN2      GPIO_NUM_47   // DRV8833 #2 BIN2
