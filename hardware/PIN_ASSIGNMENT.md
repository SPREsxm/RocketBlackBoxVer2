# Rocket Black Box v2 — MCU 引脚分配表

> 对应立创 EDA 原理图 `Schematic2`，ESP32-S3-WROOM-1-N16R8

---

## SPI2 (FSPI) — 传感器总线 @ 40MHz

四器件共享 MOSI / MISO / SCLK，各自独立 CS 片选。

| 网名 (新建) | MCU 引脚 | 连接器件引脚 |
|------|:---:|------|
| `SPI2_MOSI` | **GPIO11** | U4.14(SDI) + U2.2(SDI/SDA) + U6.16(AP_SDI) |
| `SPI2_MISO` | **GPIO12** | U4.1(SDO/AD0) + U2.1(SDO/ADDR) + U6.5(AP_SDO) |
| `SPI2_SCLK` | **GPIO13** | U4.13(SCL) + U2.12(SCLK/SCL) + U6.1(AP_SCLK) |
| `CS_ICM` | **GPIO10** | U4.12(CS) |
| `CS_KX134` | **GPIO14** | U2.10(nCS) |
| `CS_MMC` | **GPIO21** | U6.4(CS2) |
FINISH
---

## SPI3 — TF 卡 @ 20MHz

| 网名 (新建) | MCU 引脚 | 连接器件引脚 |
|------|:---:|------|
| `SPI3_MOSI` | **GPIO35** | CARD1.3(MOSI/CMD) |
| `SPI3_MISO` | **GPIO36** | CARD1.7(MISO/D0) |
| `SPI3_SCLK` | **GPIO37** | CARD1.5(SCLK) |
| `SPI3_CS` | **GPIO38** | CARD1.2(CS/D3) |

---

## I2C0 — MS5611 + SSD1306 OLED @ 400kHz

| 网名 | MCU 引脚 | 连接器件引脚 |
|------|:---:|------|
| `U9_SDA` (已有) | **GPIO4** | U9.7(SDA) + OLED SDA |
| `U9_SCL` (已有) | **GPIO5** | U9.8(SCL) + OLED SCL |

> I2C 地址: MS5611 = 0x76, SSD1306 = 0x3C, 同总线不冲突

---

## GPIO

| 网名 (新建) | MCU 引脚 | 连接器件引脚 | 备注 |
|------|:---:|------|------|
| `LED` | **GPIO6** | LED 阴极 (灌电流) | 3.3V → LED → 330Ω → GPIO6 |
| `BUZZER_PWM` | **GPIO7** | R19.2 (PWM_BUZZER_INPUT) | NPN 驱动，不可直驱 |
| `BTN_UP` | **GPIO9** | SW6 中间脚 | 内部上拉，按键到 GND |
| `BTN_DOWN` | **GPIO1** | SW3 中间脚 | 内部上拉，按键到 GND |
| `BTN_SELECT` | **GPIO2** | SW4 中间脚 | 内部上拉，按键到 GND |
| `BTN_BACK` | **GPIO8** | SW5 中间脚 | 内部上拉，按键到 GND |

---

## 中断（可选）

| 网名 (新建) | MCU 引脚 | 连接器件引脚 | 备注 |
|------|:---:|------|------|
| `INT_KX134` | **GPIO16** | U2.5(U2_INT1) | KX134 数据就绪 |
| `INT_ICM` | **GPIO17** | U4.4(U4_INT1) | ICM 数据就绪 |
| `INT_MMC` | **GPIO18** | U6.15(U6_INTB) | MMC 数据就绪 |

---

## 固定电平

| 器件引脚 | 连接 | 说明 |
|------|:---:|------|
| U2.4(TRIG) | GND | KX134 TRIG 接地 |
| U2.6(U2_INT2) | 悬空 | KX134 INT2 未使用 |
| U2.11(NC) | 悬空 | KX134 内部未连接 |
| U4.9(U4_INT2) | 悬空 | ICM INT2 未使用 |
| U4.1(SDO/AD0) | `SPI2_MISO` (GPIO12) | **SPI 模式下是 MISO 数据线，不能接地！** |
| U9.6(SDO) | 悬空 | MS5611 I2C 模式，SPI SDO 不用 |

---

## 板上已连接（勿动）

| GPIO | 功能 | 备注 |
|:---:|------|------|
| GPIO0 | BOOT 按键 (SW1/SW2) | Strapping 引脚 |
| GPIO15 | WS2812B LED (U5) | RGB 状态灯 |
| GPIO19 | USB D- | Native USB OTG |
| GPIO20 | USB D+ | Native USB OTG |
| GPIO43 | U0TXD → CH340X (U14.8) | 串口调试 |
| GPIO44 | U0RXD → CH340X (U14.9) | 串口调试 |

---

## GPIO 占用总览

```
GPIO0    BOOT (已用)       GPIO11   SPI2_MOSI         GPIO21   CS_MMC            GPIO31   Flash (禁用)       GPIO41   ─
GPIO1    BTN_DOWN          GPIO12   SPI2_MISO         GPIO22   ─                 GPIO32   Flash (禁用)       GPIO42   ─
GPIO2    BTN_SELECT        GPIO13   SPI2_SCLK         GPIO23   ─                 GPIO33   ─                  GPIO43   U0TXD (已用)
GPIO3    (JTAG, 留空)      GPIO14   CS_KX134          GPIO24   ─                 GPIO34   ─                  GPIO44   U0RXD (已用)
GPIO4    I2C_SDA           GPIO15   WS2812B (已用)    GPIO25   ─                 GPIO35   SPI3_MOSI          GPIO45   ─
GPIO5    I2C_SCL           GPIO16   INT_KX134         GPIO26   Flash (禁用)      GPIO36   SPI3_MISO          GPIO46   ─
GPIO6    LED               GPIO17   INT_ICM           GPIO27   Flash (禁用)      GPIO37   SPI3_SCLK          GPIO47   ─
GPIO7    BUZZER_PWM        GPIO18   INT_MMC           GPIO28   Flash (禁用)      GPIO38   SPI3_CS            GPIO48   ─
GPIO8    BTN_BACK          GPIO19   USB_D- (已用)     GPIO29   Flash (禁用)      GPIO39   ─
GPIO9    BTN_UP            GPIO20   USB_D+ (已用)     GPIO30   Flash (禁用)      GPIO40   ─
GPIO10   CS_ICM
```

`─` = 空闲 · `禁用` = 内部 Flash/PSRAM · `已用` = 板上已有

---

## PCB 走线优先级

```
1. SPI2 传感器总线 (40MHz, 最高优先):
   - GPIO11/12/13 星型拓扑, 每路串 22Ω 近 MCU 端
   - 四分支等长 ±2mm
   - 下方完整 GND 平面
   - 远离电源大电流区和天线

2. SPI3 TF 卡 (20MHz):
   - GPIO35-38 单独路径
   - 不与 SPI2 平行走线超过 5mm

3. I2C0 (400kHz):
   - GPIO4/5, 4.7kΩ 上拉至 3V3
   - 远离 SPI2 时钟线

4. WS2812B (800kHz NRZ):
   - GPIO15 单独走线, 串 33Ω
   - 对时序敏感, 不要跨 SPI 总线
```
