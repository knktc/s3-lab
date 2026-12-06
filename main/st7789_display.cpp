#include "st7789_display.h"

#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>

#include <driver/ledc.h>
#include <driver/spi_master.h>
#include <esp_check.h>
#include <esp_heap_caps.h>
#include <esp_lcd_panel_io.h>
#include <esp_lcd_panel_vendor.h>
#include <esp_log.h>

#include "board_pins.h"

static const char *TAG = "st7789";

static constexpr size_t kChunkLines = 24;
static constexpr size_t kChunkPixels = 320 * kChunkLines;

// 5x7 ASCII bitmap font for printable characters 0x20 (' ') .. 0x7E ('~')
static const uint8_t kFont5x7[][5] = {
    {0x00, 0x00, 0x00, 0x00, 0x00}, // ' '
    {0x00, 0x00, 0x5F, 0x00, 0x00}, // '!'
    {0x00, 0x07, 0x00, 0x07, 0x00}, // '"'
    {0x14, 0x7F, 0x14, 0x7F, 0x14}, // '#'
    {0x24, 0x2A, 0x7F, 0x2A, 0x12}, // '$'
    {0x23, 0x13, 0x08, 0x64, 0x62}, // '%'
    {0x36, 0x49, 0x55, 0x22, 0x50}, // '&'
    {0x00, 0x05, 0x03, 0x00, 0x00}, // '\''
    {0x00, 0x1C, 0x22, 0x41, 0x00}, // '('
    {0x00, 0x41, 0x22, 0x1C, 0x00}, // ')'
    {0x14, 0x08, 0x3E, 0x08, 0x14}, // '*'
    {0x08, 0x08, 0x3E, 0x08, 0x08}, // '+'
    {0x00, 0x50, 0x30, 0x00, 0x00}, // ','
    {0x08, 0x08, 0x08, 0x08, 0x08}, // '-'
    {0x00, 0x60, 0x60, 0x00, 0x00}, // '.'
    {0x20, 0x10, 0x08, 0x04, 0x02}, // '/'
    {0x3E, 0x51, 0x49, 0x45, 0x3E}, // '0'
    {0x00, 0x42, 0x7F, 0x40, 0x00}, // '1'
    {0x42, 0x61, 0x51, 0x49, 0x46}, // '2'
    {0x21, 0x41, 0x45, 0x4B, 0x31}, // '3'
    {0x18, 0x14, 0x12, 0x7F, 0x10}, // '4'
    {0x27, 0x45, 0x45, 0x45, 0x39}, // '5'
    {0x3C, 0x4A, 0x49, 0x49, 0x30}, // '6'
    {0x01, 0x71, 0x09, 0x05, 0x03}, // '7'
    {0x36, 0x49, 0x49, 0x49, 0x36}, // '8'
    {0x06, 0x49, 0x49, 0x29, 0x1E}, // '9'
    {0x00, 0x36, 0x36, 0x00, 0x00}, // ':'
    {0x00, 0x56, 0x36, 0x00, 0x00}, // ';'
    {0x08, 0x14, 0x22, 0x41, 0x00}, // '<'
    {0x14, 0x14, 0x14, 0x14, 0x14}, // '='
    {0x00, 0x41, 0x22, 0x14, 0x08}, // '>'
    {0x02, 0x01, 0x51, 0x09, 0x06}, // '?'
    {0x32, 0x49, 0x79, 0x41, 0x3E}, // '@'
    {0x7E, 0x11, 0x11, 0x11, 0x7E}, // 'A'
    {0x7F, 0x49, 0x49, 0x49, 0x36}, // 'B'
    {0x3E, 0x41, 0x41, 0x41, 0x22}, // 'C'
    {0x7F, 0x41, 0x41, 0x22, 0x1C}, // 'D'
    {0x7F, 0x49, 0x49, 0x49, 0x41}, // 'E'
    {0x7F, 0x09, 0x09, 0x09, 0x01}, // 'F'
    {0x3E, 0x41, 0x49, 0x49, 0x7A}, // 'G'
    {0x7F, 0x08, 0x08, 0x08, 0x7F}, // 'H'
    {0x00, 0x41, 0x7F, 0x41, 0x00}, // 'I'
    {0x20, 0x40, 0x41, 0x3F, 0x01}, // 'J'
    {0x7F, 0x08, 0x14, 0x22, 0x41}, // 'K'
    {0x7F, 0x40, 0x40, 0x40, 0x40}, // 'L'
    {0x7F, 0x02, 0x0C, 0x02, 0x7F}, // 'M'
    {0x7F, 0x04, 0x08, 0x10, 0x7F}, // 'N'
    {0x3E, 0x41, 0x41, 0x41, 0x3E}, // 'O'
    {0x7F, 0x09, 0x09, 0x09, 0x06}, // 'P'
    {0x3E, 0x41, 0x51, 0x21, 0x5E}, // 'Q'
    {0x7F, 0x09, 0x19, 0x29, 0x46}, // 'R'
    {0x46, 0x49, 0x49, 0x49, 0x31}, // 'S'
    {0x01, 0x01, 0x7F, 0x01, 0x01}, // 'T'
    {0x3F, 0x40, 0x40, 0x40, 0x3F}, // 'U'
    {0x1F, 0x20, 0x40, 0x20, 0x1F}, // 'V'
    {0x3F, 0x40, 0x38, 0x40, 0x3F}, // 'W'
    {0x63, 0x14, 0x08, 0x14, 0x63}, // 'X'
    {0x07, 0x08, 0x70, 0x08, 0x07}, // 'Y'
    {0x61, 0x51, 0x49, 0x45, 0x43}, // 'Z'
    {0x00, 0x7F, 0x41, 0x41, 0x00}, // '['
    {0x02, 0x04, 0x08, 0x10, 0x20}, // '\\'
    {0x00, 0x41, 0x41, 0x7F, 0x00}, // ']'
    {0x04, 0x02, 0x01, 0x02, 0x04}, // '^'
    {0x40, 0x40, 0x40, 0x40, 0x40}, // '_'
    {0x00, 0x01, 0x02, 0x04, 0x00}, // '`'
    {0x20, 0x54, 0x54, 0x54, 0x78}, // 'a'
    {0x7F, 0x48, 0x44, 0x44, 0x38}, // 'b'
    {0x38, 0x44, 0x44, 0x44, 0x20}, // 'c'
    {0x38, 0x44, 0x44, 0x48, 0x7F}, // 'd'
    {0x38, 0x54, 0x54, 0x54, 0x18}, // 'e'
    {0x08, 0x7E, 0x09, 0x01, 0x02}, // 'f'
    {0x0C, 0x52, 0x52, 0x52, 0x3E}, // 'g'
    {0x7F, 0x08, 0x04, 0x04, 0x78}, // 'h'
    {0x00, 0x44, 0x7D, 0x40, 0x00}, // 'i'
    {0x20, 0x40, 0x44, 0x3D, 0x00}, // 'j'
    {0x7F, 0x10, 0x28, 0x44, 0x00}, // 'k'
    {0x00, 0x41, 0x7F, 0x40, 0x00}, // 'l'
    {0x7C, 0x04, 0x18, 0x04, 0x78}, // 'm'
    {0x7C, 0x08, 0x04, 0x04, 0x78}, // 'n'
    {0x38, 0x44, 0x44, 0x44, 0x38}, // 'o'
    {0x7C, 0x14, 0x14, 0x14, 0x08}, // 'p'
    {0x08, 0x14, 0x14, 0x18, 0x7C}, // 'q'
    {0x7C, 0x08, 0x04, 0x04, 0x08}, // 'r'
    {0x48, 0x54, 0x54, 0x54, 0x20}, // 's'
    {0x04, 0x3F, 0x44, 0x40, 0x20}, // 't'
    {0x3C, 0x40, 0x40, 0x20, 0x7C}, // 'u'
    {0x1C, 0x20, 0x40, 0x20, 0x1C}, // 'v'
    {0x3C, 0x40, 0x30, 0x40, 0x3C}, // 'w'
    {0x44, 0x28, 0x10, 0x28, 0x44}, // 'x'
    {0x0C, 0x50, 0x50, 0x50, 0x3C}, // 'y'
    {0x44, 0x64, 0x54, 0x4C, 0x44}, // 'z'
    {0x00, 0x08, 0x36, 0x41, 0x00}, // '{'
    {0x00, 0x00, 0x7F, 0x00, 0x00}, // '|'
    {0x00, 0x41, 0x36, 0x08, 0x00}, // '}'
    {0x10, 0x08, 0x08, 0x10, 0x08}, // '~'
};

St7789Display &St7789Display::GetInstance()
{
    static St7789Display instance;
    return instance;
}

uint16_t St7789Display::Rgb888To565(uint8_t r, uint8_t g, uint8_t b)
{
    return static_cast<uint16_t>(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

uint16_t St7789Display::ParseHexColor(const std::string &hex, uint16_t fallback)
{
    if (hex.empty()) {
        return fallback;
    }
    const char *p = hex[0] == '#' ? hex.c_str() + 1 : hex.c_str();
    if (std::strlen(p) != 6) {
        return fallback;
    }
    char *end = nullptr;
    unsigned long val = std::strtoul(p, &end, 16);
    if (end == nullptr || *end != '\0') {
        return fallback;
    }
    uint8_t r = static_cast<uint8_t>((val >> 16) & 0xFF);
    uint8_t g = static_cast<uint8_t>((val >> 8) & 0xFF);
    uint8_t b = static_cast<uint8_t>(val & 0xFF);
    return Rgb888To565(r, g, b);
}

bool IRAM_ATTR St7789Display::NotifyColorTransDone(esp_lcd_panel_io_handle_t panel_io,
                                                   esp_lcd_panel_io_event_data_t *edata,
                                                   void *user_ctx)
{
    BaseType_t high_task_wakeup = pdFALSE;
    auto *self = static_cast<St7789Display *>(user_ctx);
    xSemaphoreGiveFromISR(self->trans_done_sem_, &high_task_wakeup);
    return high_task_wakeup == pdTRUE;
}

void St7789Display::DrawBitmapSync(int x1, int y1, int x2, int y2, const void *color_data)
{
    if (esp_lcd_panel_draw_bitmap(panel_, x1, y1, x2, y2, color_data) == ESP_OK) {
        xSemaphoreTake(trans_done_sem_, portMAX_DELAY);
    }
}

esp_err_t St7789Display::Init()
{
    mutex_ = xSemaphoreCreateMutex();
    trans_done_sem_ = xSemaphoreCreateBinary();
    if (!mutex_ || !trans_done_sem_) {
        return ESP_ERR_NO_MEM;
    }

    chunk_buf_ = static_cast<uint16_t *>(heap_caps_malloc(kChunkPixels * sizeof(uint16_t), MALLOC_CAP_DMA));
    if (!chunk_buf_) {
        return ESP_ERR_NO_MEM;
    }

    // 1. 初始化背光 PWM (LEDC)
    ledc_timer_config_t ledc_timer = {};
    ledc_timer.speed_mode = LEDC_LOW_SPEED_MODE;
    ledc_timer.timer_num = LEDC_TIMER_0;
    ledc_timer.duty_resolution = LEDC_TIMER_10_BIT;
    ledc_timer.freq_hz = 5000;
    ledc_timer.clk_cfg = LEDC_AUTO_CLK;
    ESP_RETURN_ON_ERROR(ledc_timer_config(&ledc_timer), TAG, "ledc timer init failed");

    ledc_channel_config_t ledc_ch = {};
    ledc_ch.speed_mode = LEDC_LOW_SPEED_MODE;
    ledc_ch.channel = LEDC_CHANNEL_0;
    ledc_ch.timer_sel = LEDC_TIMER_0;
    ledc_ch.gpio_num = PIN_LCD_BLK;
    ledc_ch.duty = 0;
    ledc_ch.hpoint = 0;
    ESP_RETURN_ON_ERROR(ledc_channel_config(&ledc_ch), TAG, "ledc channel init failed");

    // 2. 初始化 SPI 总线
    spi_bus_config_t buscfg = {};
    buscfg.sclk_io_num = PIN_LCD_SCL;
    buscfg.mosi_io_num = PIN_LCD_SDA;
    buscfg.miso_io_num = -1;
    buscfg.quadwp_io_num = -1;
    buscfg.quadhd_io_num = -1;
    buscfg.max_transfer_sz = kChunkPixels * sizeof(uint16_t);
    ESP_RETURN_ON_ERROR(spi_bus_initialize(LCD_HOST, &buscfg, SPI_DMA_CH_AUTO), TAG, "spi bus init failed");

    // 3. 创建面板 IO
    esp_lcd_panel_io_handle_t io_handle = nullptr;
    esp_lcd_panel_io_spi_config_t io_config = {};
    io_config.dc_gpio_num = PIN_LCD_DC;
    io_config.cs_gpio_num = PIN_LCD_CS;
    io_config.pclk_hz = LCD_PIXEL_CLK_HZ;
    io_config.lcd_cmd_bits = 8;
    io_config.lcd_param_bits = 8;
    io_config.spi_mode = 0;
    io_config.trans_queue_depth = 10;
    io_config.on_color_trans_done = NotifyColorTransDone;
    io_config.user_ctx = this;
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_io_spi(static_cast<esp_lcd_spi_bus_handle_t>(LCD_HOST),
                                                 &io_config, &io_handle),
                        TAG, "panel io init failed");

    // 4. 创建 ST7789 面板实例
    esp_lcd_panel_dev_config_t panel_config = {};
    panel_config.reset_gpio_num = PIN_LCD_RES;
    panel_config.rgb_ele_order = LCD_RGB_ELEMENT_ORDER_RGB;
    panel_config.bits_per_pixel = 16;
    ESP_RETURN_ON_ERROR(esp_lcd_new_panel_st7789(io_handle, &panel_config, &panel_), TAG, "st7789 panel init failed");

    ESP_RETURN_ON_ERROR(esp_lcd_panel_reset(panel_), TAG, "panel reset failed");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_init(panel_), TAG, "panel init failed");
    ESP_RETURN_ON_ERROR(esp_lcd_panel_invert_color(panel_, invert_), TAG, "invert color failed");
    ApplyRotationLocked();
    ESP_RETURN_ON_ERROR(esp_lcd_panel_disp_on_off(panel_, true), TAG, "disp on failed");

    SetBacklight(brightness_);
    ESP_LOGI(TAG, "ST7789 %dx%d 初始化完成", width_, height_);
    return ESP_OK;
}

void St7789Display::SetBacklight(uint8_t percent)
{
    if (percent > 100) {
        percent = 100;
    }
    xSemaphoreTake(mutex_, portMAX_DELAY);
    brightness_ = percent;
    uint32_t duty = (1023 * percent) / 100;
    ledc_set_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0, duty);
    ledc_update_duty(LEDC_LOW_SPEED_MODE, LEDC_CHANNEL_0);
    xSemaphoreGive(mutex_);
}

void St7789Display::SetPower(bool on)
{
    xSemaphoreTake(mutex_, portMAX_DELAY);
    power_on_ = on;
    if (panel_) {
        esp_lcd_panel_disp_on_off(panel_, on);
    }
    xSemaphoreGive(mutex_);
}

void St7789Display::SetInvert(bool invert)
{
    xSemaphoreTake(mutex_, portMAX_DELAY);
    invert_ = invert;
    if (panel_) {
        esp_lcd_panel_invert_color(panel_, invert);
    }
    xSemaphoreGive(mutex_);
}

void St7789Display::ApplyRotationLocked()
{
    if (!panel_) {
        return;
    }
    switch (rotation_ % 4) {
        case 0:
            esp_lcd_panel_swap_xy(panel_, false);
            esp_lcd_panel_mirror(panel_, false, false);
            width_ = LCD_H_RES;
            height_ = LCD_V_RES;
            break;
        case 1:
            esp_lcd_panel_swap_xy(panel_, true);
            esp_lcd_panel_mirror(panel_, true, false);
            width_ = LCD_V_RES;
            height_ = LCD_H_RES;
            break;
        case 2:
            esp_lcd_panel_swap_xy(panel_, false);
            esp_lcd_panel_mirror(panel_, true, true);
            width_ = LCD_H_RES;
            height_ = LCD_V_RES;
            break;
        case 3:
            esp_lcd_panel_swap_xy(panel_, true);
            esp_lcd_panel_mirror(panel_, false, true);
            width_ = LCD_V_RES;
            height_ = LCD_H_RES;
            break;
    }
}

void St7789Display::SetRotation(uint8_t rotation)
{
    xSemaphoreTake(mutex_, portMAX_DELAY);
    rotation_ = rotation % 4;
    car_screen_active_ = false;
    ApplyRotationLocked();
    xSemaphoreGive(mutex_);
}

void St7789Display::FillRectLocked(int x, int y, int w, int h, uint16_t rgb565)
{
    if (!panel_ || w <= 0 || h <= 0) {
        return;
    }
    int x2 = std::min<int>(x + w, width_);
    int y2 = std::min<int>(y + h, height_);
    x = std::max(0, x);
    y = std::max(0, y);
    if (x >= x2 || y >= y2) {
        return;
    }

    int rw = x2 - x;
    int rh = y2 - y;
    uint16_t swapped = SwapBytes(rgb565);

    int max_rows = std::max<int>(1, kChunkPixels / rw);
    int fill_count = std::min(rw * rh, rw * max_rows);
    for (int i = 0; i < fill_count; ++i) {
        chunk_buf_[i] = swapped;
    }

    for (int cy = y; cy < y2; cy += max_rows) {
        int rows = std::min(max_rows, y2 - cy);
        DrawBitmapSync(x, cy, x2, cy + rows, chunk_buf_);
    }
}

void St7789Display::FillColor(uint16_t rgb565)
{
    xSemaphoreTake(mutex_, portMAX_DELAY);
    car_screen_active_ = false;
    FillRectLocked(0, 0, width_, height_, rgb565);
    xSemaphoreGive(mutex_);
}

void St7789Display::FillRect(int x, int y, int w, int h, uint16_t rgb565)
{
    xSemaphoreTake(mutex_, portMAX_DELAY);
    car_screen_active_ = false;
    FillRectLocked(x, y, w, h, rgb565);
    xSemaphoreGive(mutex_);
}

void St7789Display::DrawTestPattern(TestPattern pattern)
{
    xSemaphoreTake(mutex_, portMAX_DELAY);
    car_screen_active_ = false;
    if (!panel_) {
        xSemaphoreGive(mutex_);
        return;
    }

    const int w = width_;
    const int h = height_;

    if (pattern == TestPattern::ColorBars) {
        static const uint16_t bars[] = {
            0xFFFF, 0xFFE0, 0x07FF, 0x07E0, 0xF81F, 0xF800, 0x001F, 0x0000
        };
        int bar_w = w / 8;
        for (int i = 0; i < 8; ++i) {
            int x0 = i * bar_w;
            int bw = (i == 7) ? (w - x0) : bar_w;
            FillRectLocked(x0, 0, bw, h, bars[i]);
        }
    } else if (pattern == TestPattern::Border) {
        FillRectLocked(0, 0, w, h, 0x0000);
        FillRectLocked(0, 0, w, 4, 0xF800);
        FillRectLocked(0, h - 4, w, 4, 0x07E0);
        FillRectLocked(0, 0, 4, h, 0x001F);
        FillRectLocked(w - 4, 0, 4, h, 0xFFE0);
        // 中心十字准星
        FillRectLocked(w / 2 - 1, 10, 2, h - 20, 0xFFFF);
        FillRectLocked(10, h / 2 - 1, w - 20, 2, 0xFFFF);
    } else {
        int max_rows = std::max<int>(1, kChunkPixels / w);
        for (int y0 = 0; y0 < h; y0 += max_rows) {
            int rows = std::min(max_rows, h - y0);
            for (int r = 0; r < rows; ++r) {
                int y = y0 + r;
                for (int x = 0; x < w; ++x) {
                    uint16_t c = 0x0000;
                    if (pattern == TestPattern::Grid) {
                        bool on_line = (x % 20 == 0) || (y % 20 == 0) || (x == w - 1) || (y == h - 1);
                        c = on_line ? 0x07FF : 0x0000;
                    } else if (pattern == TestPattern::Checkerboard) {
                        bool white = (((x / 20) + (y / 20)) & 1) == 0;
                        c = white ? 0xFFFF : 0x0000;
                    } else if (pattern == TestPattern::Gradient) {
                        uint8_t cr = static_cast<uint8_t>((x * 255) / std::max(1, w - 1));
                        uint8_t cg = static_cast<uint8_t>((y * 255) / std::max(1, h - 1));
                        uint8_t cb = static_cast<uint8_t>(255 - cr);
                        c = Rgb888To565(cr, cg, cb);
                    }
                    chunk_buf_[r * w + x] = SwapBytes(c);
                }
            }
            DrawBitmapSync(0, y0, w, y0 + rows, chunk_buf_);
        }
    }

    xSemaphoreGive(mutex_);
}

void St7789Display::DrawChar(int x, int y, char c, uint16_t fg, uint16_t bg, uint8_t scale)
{
    if (c < 0x20 || c > 0x7E) {
        c = '?';
    }
    const uint8_t *glyph = kFont5x7[c - 0x20];
    int cw = 5 * scale;
    int ch = 7 * scale;
    if (x < 0 || y < 0 || x + cw > width_ || y + ch > height_) {
        return;
    }

    uint16_t fg_s = SwapBytes(fg);
    uint16_t bg_s = SwapBytes(bg);

    for (int row = 0; row < 7; ++row) {
        for (int col = 0; col < 5; ++col) {
            bool on = (glyph[col] >> row) & 0x01;
            uint16_t px = on ? fg_s : bg_s;
            for (int sy = 0; sy < scale; ++sy) {
                for (int sx = 0; sx < scale; ++sx) {
                    int idx = (row * scale + sy) * cw + (col * scale + sx);
                    chunk_buf_[idx] = px;
                }
            }
        }
    }
    DrawBitmapSync(x, y, x + cw, y + ch, chunk_buf_);
}

void St7789Display::DrawText(int x, int y, const std::string &text, uint16_t fg, uint16_t bg, uint8_t scale)
{
    if (scale == 0) {
        scale = 1;
    }
    if (scale > 6) {
        scale = 6;
    }
    xSemaphoreTake(mutex_, portMAX_DELAY);
    int cx = x;
    int cy = y;
    int step_x = 6 * scale;
    int step_y = 9 * scale;
    for (char ch : text) {
        if (ch == '\n' || cx + 5 * scale > width_) {
            cx = x;
            cy += step_y;
            if (ch == '\n') {
                continue;
            }
        }
        if (cy + 7 * scale > height_) {
            break;
        }
        DrawChar(cx, cy, ch, fg, bg, scale);
        cx += step_x;
    }
    xSemaphoreGive(mutex_);
}

void St7789Display::ShowStatusScreen(const std::string &line1, const std::string &line2,
                                     const std::string &line3, uint16_t accent)
{
    xSemaphoreTake(mutex_, portMAX_DELAY);
    car_screen_active_ = false;
    FillRectLocked(0, 0, width_, height_, 0x0841); // 深蓝灰背景
    FillRectLocked(0, 0, width_, 6, accent);
    FillRectLocked(0, height_ - 6, width_, 6, accent);
    xSemaphoreGive(mutex_);

    DrawText(16, 28, line1, accent, 0x0841, 3);
    if (!line2.empty()) {
        DrawText(16, 76, line2, 0xFFFF, 0x0841, 2);
    }
    if (!line3.empty()) {
        DrawText(16, 148, line3, 0xBDF7, 0x0841, 2);
    }
}

static int SignOf(int v)
{
    return (v > 0) ? 1 : (v < 0 ? -1 : 0);
}

void St7789Display::ShowCarStatus(const std::string &action, int speed, bool enabled,
                                  int fl, int fr, int rl, int rr)
{
    uint16_t accent = 0x07E0; // 绿: 前进
    if (!enabled || action == "STANDBY") {
        accent = 0x8410; // 灰: 待机
    } else if (action == "STOP" || action == "BRAKE") {
        accent = 0xF800; // 红: 停止/刹车
    } else if (action == "LEFT" || action == "RIGHT") {
        accent = 0xFFE0; // 黄: 转向
    } else if (action == "BACKWARD") {
        accent = 0xFD20; // 橙: 后退
    } else if (action == "CUSTOM") {
        accent = 0x07FF; // 青: 单轮测试
    }

    const uint16_t bg = 0x0841;
    bool full_redraw = !car_screen_active_;

    xSemaphoreTake(mutex_, portMAX_DELAY);
    int w = width_;
    int h = height_;
    if (full_redraw) {
        FillRectLocked(0, 0, w, h, bg);
    }
    if (full_redraw || action != prev_car_action_ || enabled != prev_car_enabled_) {
        FillRectLocked(0, 0, w, 6, accent);
        FillRectLocked(0, h - 6, w, 6, accent);
    }
    xSemaphoreGive(mutex_);

    if (full_redraw) {
        DrawText(14, 16, "4WD CAR", 0x94B2, bg, 2);
    }

    if (full_redraw || action != prev_car_action_ || enabled != prev_car_enabled_) {
        char act_buf[16];
        std::snprintf(act_buf, sizeof(act_buf), "%-9s", action.c_str());
        DrawText(14, 42, act_buf, accent, bg, 3);
        prev_car_action_ = action;
    }

    if (full_redraw || speed != prev_car_speed_ || enabled != prev_car_enabled_) {
        char info[40];
        std::snprintf(info, sizeof(info), "SPD:%3d%%  EN:%-3s", speed, enabled ? "ON" : "OFF");
        DrawText(14, 76, info, 0xFFFF, bg, 2);
        prev_car_speed_ = speed;
        prev_car_enabled_ = enabled;
    }

    // 4 个车轮状态卡片 (2x2 网格)，仅局部刷新发生变化的轮子
    const int pad = 12;
    const int top_y = 108;
    const int box_w = (w - pad * 3) / 2;
    const int box_h = std::min(68, (h - top_y - pad * 3) / 2);

    struct WheelBox {
        const char *label;
        int val;
        int col;
        int row;
    };
    WheelBox wheels[4] = {
        {"FL", fl, 0, 0},
        {"FR", fr, 1, 0},
        {"RL", rl, 0, 1},
        {"RR", rr, 1, 1},
    };

    for (int i = 0; i < 4; ++i) {
        const auto &wb = wheels[i];
        int prev_val = prev_car_wheels_[i];
        if (!full_redraw && wb.val == prev_val) {
            continue;
        }

        int bx = pad + wb.col * (box_w + pad);
        int by = top_y + wb.row * (box_h + pad);
        uint16_t card_bg = 0x18E3;
        uint16_t val_fg = 0xBDF7;
        if (wb.val > 0) {
            card_bg = 0x0320; // 深绿
            val_fg = 0x07E0;
        } else if (wb.val < 0) {
            card_bg = 0x4100; // 深橙红
            val_fg = 0xFD20;
        }

        // 仅在首次绘制或正/反/停状态(背景色)切换时重绘卡片底色，避免闪烁
        if (full_redraw || SignOf(wb.val) != SignOf(prev_val)) {
            xSemaphoreTake(mutex_, portMAX_DELAY);
            FillRectLocked(bx, by, box_w, box_h, card_bg);
            xSemaphoreGive(mutex_);
            DrawText(bx + 8, by + 8, wb.label, 0xFFFF, card_bg, 2);
        }

        char vbuf[16];
        if (wb.val == 0) {
            std::snprintf(vbuf, sizeof(vbuf), "0%%    ");
        } else {
            std::snprintf(vbuf, sizeof(vbuf), "%+d%%   ", wb.val);
        }
        vbuf[6] = '\0';
        DrawText(bx + 8, by + 32, vbuf, val_fg, card_bg, 2);
        prev_car_wheels_[i] = wb.val;
    }

    car_screen_active_ = true;
}

DisplayState St7789Display::GetState() const
{
    xSemaphoreTake(mutex_, portMAX_DELAY);
    DisplayState st{width_, height_, brightness_, rotation_, invert_, power_on_};
    xSemaphoreGive(mutex_);
    return st;
}
