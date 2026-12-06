#pragma once

#include <cstdint>
#include <string>

#include <esp_err.h>
#include <esp_lcd_panel_io.h>
#include <esp_lcd_panel_ops.h>
#include <freertos/FreeRTOS.h>
#include <freertos/semphr.h>

enum class TestPattern {
    ColorBars,
    Grid,
    Checkerboard,
    Gradient,
    Border,
};

struct DisplayState {
    uint16_t width;
    uint16_t height;
    uint8_t brightness;
    uint8_t rotation;
    bool invert;
    bool power_on;
};

class St7789Display {
public:
    static St7789Display &GetInstance();

    esp_err_t Init();

    void SetBacklight(uint8_t percent);
    void SetPower(bool on);
    void SetInvert(bool invert);
    void SetRotation(uint8_t rotation);

    void FillColor(uint16_t rgb565);
    void FillRect(int x, int y, int w, int h, uint16_t rgb565);
    void DrawTestPattern(TestPattern pattern);
    void DrawText(int x, int y, const std::string &text, uint16_t fg, uint16_t bg, uint8_t scale = 2);
    void ShowStatusScreen(const std::string &line1, const std::string &line2,
                          const std::string &line3 = "", uint16_t accent = 0x07E0);
    void ShowCarStatus(const std::string &action, int speed, bool enabled,
                       int fl, int fr, int rl, int rr);

    DisplayState GetState() const;

    static uint16_t Rgb888To565(uint8_t r, uint8_t g, uint8_t b);
    static uint16_t ParseHexColor(const std::string &hex, uint16_t fallback = 0xFFFF);

private:
    St7789Display() = default;

    void DrawBitmapSync(int x1, int y1, int x2, int y2, const void *color_data);
    void DrawChar(int x, int y, char c, uint16_t fg, uint16_t bg, uint8_t scale);
    void FillRectLocked(int x, int y, int w, int h, uint16_t rgb565);
    void ApplyRotationLocked();

    static bool NotifyColorTransDone(esp_lcd_panel_io_handle_t panel_io,
                                     esp_lcd_panel_io_event_data_t *edata,
                                     void *user_ctx);
    static uint16_t SwapBytes(uint16_t c) { return static_cast<uint16_t>((c >> 8) | (c << 8)); }

    esp_lcd_panel_handle_t panel_ = nullptr;
    SemaphoreHandle_t mutex_ = nullptr;
    SemaphoreHandle_t trans_done_sem_ = nullptr;
    uint16_t *chunk_buf_ = nullptr;

    uint16_t width_ = 240;
    uint16_t height_ = 320;
    uint8_t brightness_ = 80;
    uint8_t rotation_ = 0;
    bool invert_ = true;
    bool power_on_ = true;

    // 局部刷新缓存，消除四驱仪表盘闪烁
    bool car_screen_active_ = false;
    std::string prev_car_action_;
    int prev_car_speed_ = -1;
    bool prev_car_enabled_ = false;
    int prev_car_wheels_[4] = {999, 999, 999, 999};
};
