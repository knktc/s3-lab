# 硬件引脚连接说明

本文档记录 `s3-lab` 项目中各外设与 ESP32-S3 开发板的引脚连接关系，对应的代码宏定义位于 [`main/board_pins.h`](../main/board_pins.h)。

## ESP32-S3 引脚使用注意事项

- **避免占用 Strapping 引脚**：`GPIO0`（BOOT）、`GPIO3`、`GPIO45`、`GPIO46`
- **避免占用内置通信/外设引脚**：
  - `GPIO19` / `GPIO20`：原生 USB (`D-` / `D+`)
  - `GPIO43` / `GPIO44`：`UART0` (`U0TXD` / `U0RXD`)
  - `GPIO48`：板载 RGB LED
  - `GPIO35` ~ `GPIO37`：Octal PSRAM/Flash 常用引脚

---

## 1. ST7789 显示屏（240×320 SPI）

使用 ESP32-S3 左侧连续排针 `GPIO9` ~ `GPIO14`（SPI2 / FSPI）：

| ST7789 引脚（从左到右） | ESP32-S3 引脚 | 宏定义 (`board_pins.h`) | 说明 |
|---|---|---|---|
| `GND` | `GND` | - | 电源地 |
| `3V3` | `3V3` | - | 3.3V 供电（**切勿接 5V**） |
| `SCL` | `GPIO12` | `PIN_LCD_SCL` | SPI 时钟 (`FSPICLK`) |
| `SDA` | `GPIO11` | `PIN_LCD_SDA` | SPI 数据 (`FSPID` / MOSI) |
| `RES` | `GPIO14` | `PIN_LCD_RES` | 屏幕复位 |
| `DC` | `GPIO13` | `PIN_LCD_DC` | 数据/命令选择 |
| `CS` | `GPIO10` | `PIN_LCD_CS` | SPI 片选 (`FSPICS0`) |
| `BLK` | `GPIO9` | `PIN_LCD_BLK` | 背光控制（LEDC PWM 调光） |

### 外接电源供电注意事项
- 如果 ST7789 使用独立的外部 3.3V 电源供电：
  1. **必须共地**：将外部电源负极、ST7789 的 `GND`、ESP32-S3 的 `GND` 连在一起；
  2. **不要共正极**：外部 3.3V 正极只接屏幕 `3V3`，不要再连接到 ESP32-S3 的 `3V3` 引脚。

---

## 2. 四驱小车：2× DRV8833 + 4× TT 电机

使用 ESP32-S3 **右侧排针**（与左侧 ST7789 屏幕分离走线，并避开了 `GPIO35~37` PSRAM、`GPIO0/45` Strapping、`GPIO48` RGB、`GPIO19/20` USB 及 `GPIO43/44` UART0）。

### 2.1 控制端接线（ESP32-S3 右侧排针 → 两块 DRV8833 左侧控制排针）

#### DRV8833 #1（前轮：左前 FL + 右前 FR）

| DRV8833 #1 引脚 | ESP32-S3 右侧引脚 | 宏定义 (`board_pins.h`) | 对应电机 |
|---|---|---|---|
| `AIN1` | `GPIO1` | `PIN_M_FL_IN1` | 左前轮 (FL) 正/反转输入 1 |
| `AIN2` | `GPIO2` | `PIN_M_FL_IN2` | 左前轮 (FL) 正/反转输入 2 |
| `BIN1` | `GPIO42` | `PIN_M_FR_IN1` | 右前轮 (FR) 正/反转输入 1 |
| `BIN2` | `GPIO41` | `PIN_M_FR_IN2` | 右前轮 (FR) 正/反转输入 2 |
| `STBY` | `GPIO21` | `PIN_MOTOR_STBY` | 驱动使能（与 DRV8833 #2 的 `STBY` 并联） |
| `GND` | 右侧 `GND` | - | 逻辑共地 |

#### DRV8833 #2（后轮：左后 RL + 右后 RR）

| DRV8833 #2 引脚 | ESP32-S3 右侧引脚 | 宏定义 (`board_pins.h`) | 对应电机 |
|---|---|---|---|
| `AIN1` | `GPIO40` | `PIN_M_RL_IN1` | 左后轮 (RL) 正/反转输入 1 |
| `AIN2` | `GPIO39` | `PIN_M_RL_IN2` | 左后轮 (RL) 正/反转输入 2 |
| `BIN1` | `GPIO38` | `PIN_M_RR_IN1` | 右后轮 (RR) 正/反转输入 1 |
| `BIN2` | `GPIO47` | `PIN_M_RR_IN2` | 右后轮 (RR) 正/反转输入 2 |
| `STBY` | `GPIO21` | `PIN_MOTOR_STBY` | 驱动使能（与 DRV8833 #1 的 `STBY` 并联） |
| `GND` | 右侧 `GND` | - | 逻辑共地 |

### 2.2 功率端与电机接线（DRV8833 右侧功率排针）

- **DRV8833 #1**：`AO1 / AO2` 接 **左前 (FL)** TT 电机；`BO1 / BO2` 接 **右前 (FR)** TT 电机。
- **DRV8833 #2**：`AO1 / AO2` 接 **左后 (RL)** TT 电机；`BO1 / BO2` 接 **右后 (RR)** TT 电机。
- **电机转向校准**：可在网页「单轮独立测试」中逐个点「正转」测试；如果某个轮子实际向后转，直接对调该电机接在 `AO1/AO2`（或 `BO1/BO2`）上的两根线即可。

### 2.3 电机供电安全注意事项（重要）
1. **必须独立供电**：两块 DRV8833 的 `VM` 接独立电池电源（推荐 **2 节 18650 串联 7.4V** 或 **4 节 5 号电池 6V**，DRV8833 支持 **2.7V ~ 10.8V**，切勿超过 10.8V）。
2. **切勿从 ESP32-S3 取电驱动电机**：不要把 `VM` 接到 ESP32-S3 的 `3V3` 或 `5V0`（4 个 TT 电机启动/堵转电流可达 1.5A–3A，会导致板子欠压重启或损坏）。
3. **必须共地**：外部电池负极、两块 DRV8833 的 `GND`、ESP32-S3 的 `GND` 全部连在一起。

