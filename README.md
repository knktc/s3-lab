# s3-lab

基于 **ESP-IDF** 的 ESP32-S3 硬件调试与四驱小车实验工程。

## 已实现功能

- **Wi-Fi 配网与自动重连**：基于 `78/esp-wifi-connect`，未保存凭据时自动开启 `S3-Lab-*` 配网热点（访问 `http://192.168.4.1` 配网），连网后自动记忆并重连。
- **Xbox 手柄 BLE 蓝牙直连**：基于 NimBLE GATT Client，严格完成加密配对（Bonding + Secure Connections）后订阅 HID 报文，支持摇杆无级差速转向、扳机油门、十字键控车与断连急停保护。
- **四驱电机驱动（2× DRV8833 + 4× TT 电机）**：采用 DRV8833 慢衰减（Slow Decay）高扭矩模式与 20kHz 静音 PWM，支持运行中实时调速、H 桥刹车、`STBY` 使能控制及单轮独立测试。
- **ST7789 (240×320) 显示屏**：支持 LEDC PWM 背光调光、反色切换、四方向旋转、测试图案/文字/矩形绘制，以及**局部无闪烁刷新**的四驱实时状态仪表盘与 Wi-Fi 状态页（显示 SSID 和 IP）。
- **内置 Web 调试台**：连网后自动启动 HTTP 服务（屏幕与串口均会显示 `http://<设备IP>`），双标签页分别控制四驱小车（支持键盘 `W/A/S/D` + 空格）与 ST7789 显示屏。

## 项目结构

```text
s3-lab/
├── CMakeLists.txt
├── partitions.csv            # 自定义分区表（4MB Flash，3MB factory app 分区）
├── sdkconfig.defaults        # ESP32-S3、NimBLE、Wi-Fi/BLE 共存及分区表默认配置
├── docs/
│   └── wiring.md             # 完整硬件接线表与供电注意事项
└── main/
    ├── board_pins.h          # ST7789 与 2× DRV8833 引脚宏定义
    ├── car_drive.{h,cpp}     # 四驱电机 PWM 驱动（Slow Decay + 20kHz）
    ├── st7789_display.{h,cpp}# ST7789 SPI DMA 驱动与局部刷新仪表盘
    ├── xbox_controller.{h,cpp}# NimBLE 直连 Xbox 手柄驱动与差速混控
    ├── web_server.{h,cpp}    # HTTP 服务与控制 API (/api/status, /api/control, /api/car)
    ├── web_ui.h              # 内置离线 Web 控制面板页面
    └── main.cpp              # 应用入口与独立 UI 事件任务
```

## 硬件接线

完整引脚分配与供电安全注意事项请查看：
- 接线文档：[docs/wiring.md](docs/wiring.md)
- 代码引脚定义：[main/board_pins.h](main/board_pins.h)

简要分区：
- **ESP32-S3 左侧（`GPIO9` ~ `GPIO14`）**：ST7789 240×320 SPI 显示屏
- **ESP32-S3 右侧（`GPIO1, 2, 42, 41, 40, 39, 38, 47, 21`）**：2× DRV8833 电机驱动（前轮 + 后轮 + 共用 `STBY`）
- **空闲安全引脚（`GPIO4 ~ 8, 15 ~ 18`）**：预留用于后续扩展麦克风/功放（I2S）或传感器

## 快速开始

### 1. 编译与烧录
使用 VS Code **ESP-IDF** 插件（目标芯片 `esp32s3`，烧录方式 `UART`），或命令行执行：

```bash
idf.py set-target esp32s3
idf.py build
idf.py -p <串口设备> flash monitor
```

### 2. Wi-Fi 配网与 Web 调试台
1. 首次启动若未配网，手机或电脑连接 `S3-Lab-*` 热点并访问 `http://192.168.4.1` 配置 Wi-Fi；
2. 连网成功后，ST7789 屏幕与串口会显示设备局域网地址 `http://<IP>`，浏览器打开即可使用 Web 调试台。

### 3. Xbox 手柄 BLE 直连操控
1. 打开支持 BLE 的 Xbox 手柄（Xbox Series S|X 或已升级 BLE 固件的 Xbox One S/X），长按顶部配对键至西瓜灯**快闪**；
2. ESP32-S3 会自动扫描、加密配对并订阅手柄输入，配对完成后西瓜灯**常亮**，屏幕显示 `XBOX READY`。

| 手柄按键 / 摇杆 | 功能 |
|---|---|
| `RT` / `LT` 扳机 | 无级前进 / 后退油门（赛车游戏模式，8% 防误触死区） |
| 左摇杆（左右） | 仅控制左右差速转向（15% 死区，不踩扳机时可原地转向） |
| 十字键 (D-Pad) | 按当前档位速度前进 / 后退 / 原地左转 / 原地右转 |
| `LB` / `RB` | 降低 / 提高十字键默认速度档位（每次 ±10%） |
| `A` / `B` | 滑行停止 (`STOP`) / 紧急刹车 (`BRAKE`) |
| 蓝牙断开 | 自动触发急停保护，立即停止四轮电机 |
