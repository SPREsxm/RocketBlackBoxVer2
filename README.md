# 🚀 Rocket Black Box v2

探空火箭飞行数据采集与可视化系统 — 低成本、全栈、10 轴传感器、3D 轨迹重建。

## 功能

- ✅ **10 轴数据采集**: 加速度(3) + 角速度(3) + 磁场(3) + 气压(1)
- ✅ **1000 Hz 采样率**: 高精度飞行数据记录
- ✅ **TF 卡存储**: FAT32 文件系统，PC 直接读取
- ✅ **WiFi 无线下载**: ESP32-S3 内置 WiFi，TCP 协议
- ✅ **3D 轨迹可视化**: 传感器融合 + 积分重建 + HelixToolkit 渲染
- ✅ **OLED 显示屏**: 实时状态 (空闲/录制/WiFi/错误)
- ✅ **4 按键交互**: 录制启停、WiFi 模式切换
- ✅ **低成本**: 总物料 < ¥150

## 技术栈

| 层级 | 技术 | 说明 |
|------|------|------|
| **MCU** | ESP32-S3 | 双核 240MHz, WiFi, 512KB SRAM |
| **传感器** | ICM-42688-P + MMC5983MA + BMP390 | 10 轴 @ 1000Hz |
| **显示** | SSD1306 128×64 OLED | I2C |
| **存储** | TF 卡 (SPI) | FAT32, .rbf 格式 |
| **固件** | ESP-IDF + FreeRTOS | 双核任务分配 |
| **上位机** | WPF + .NET 8 | Windows 原生 |
| **3D 引擎** | HelixToolkit + Madgwick AHRS | 轨迹重建 |
| **PCB** | 立创 EDA | 2/4 层板 |

## 项目结构

```
RocketBlackBoxVer2/
├── firmware/          # ESP32-S3 固件 (ESP-IDF + FreeRTOS)
│   ├── main/          # 应用任务: sensor, storage, wifi, ui, state
│   ├── drivers/       # 传感器驱动: icm42688, mmc5983, bmp390, ssd1306
│   └── utils/         # 工具: ring_buffer, crc16, timer
├── host/              # Windows 上位机 (WPF + .NET 8)
│   └── RocketBlackBox.Host/
│       ├── Models/    # 数据模型: FlightFrame, FlightSession
│       ├── Services/  # 核心服务: RbfParser, SensorFusion, TrajectoryReconstructor, TcpClient
│       ├── ViewModels/# MVVM ViewModels
│       └── Views/     # XAML 视图: MainWindow, TrajectoryView, DownloadView
├── hardware/          # PCB 设计
│   ├── BOM.md         # 物料清单
│   └── PCB_GUIDE.md   # PCB 设计指南
└── docs/
    └── protocol.md    # WiFi 通信协议 + .rbf 数据格式
```

## 快速开始

### 固件 (ESP32-S3)

```bash
# 安装 ESP-IDF v5.1+
# 设置目标芯片
cd firmware
idf.py set-target esp32s3

# 编译
idf.py build

# 烧录
idf.py -p COMx flash monitor
```

### 上位机 (Windows)

```bash
# 需要 .NET 8 SDK
cd host
dotnet restore RocketBlackBox.Host.sln
dotnet build RocketBlackBox.Host.sln

# 运行
dotnet run --project RocketBlackBox.Host
```

### 硬件

1. 在立创 EDA 中新建工程
2. 添加 BOM 中的元件 (LCSC 编号)
3. 参考 `hardware/PCB_GUIDE.md` 布局布线
4. 导出 Gerber → 嘉立创下单

## 操作说明

| 按键 | 短按 | 长按 (2s) |
|------|------|-----------|
| UP | 停止录制 / 退出 WiFi | **开始录制** |
| DOWN | — | **进入 WiFi 模式** |
| SELECT | (预留) | (预留) |
| BACK | 清除错误 | (预留) |

## 状态指示

| 状态 | OLED 显示 | LED |
|------|-----------|-----|
| IDLE | "Ready" + 电池 | 灭 |
| RECORDING | "REC" + 帧计数 + 计时 | 常亮 |
| PLAYBACK | WiFi SSID + IP | 慢闪 |
| ERROR | 错误信息 | 快闪 |

## 性能指标

| 指标 | 值 | 备注 |
|------|-----|------|
| 采样率 | 1000 Hz | ±5 Hz 精度 |
| 帧大小 | 28 bytes | 含 CRC |
| 数据速率 | 28 KB/s | 1 分钟 ≈ 1.68 MB |
| TF 写入 | ~500 KB/s max | SPI 20MHz |
| WiFi 下载 | ~1 MB/s | TCP |
| 续航 | ~10 h | 500mAh 电池 |
| 成本 | < ¥150 | 含 PCB + 元件 |

## 许可证
Only can use by personaly, thank you!
