# Rocket Black Box v2 — 固件架构设计

## 1. 系统概览

```
                    ESP32-S3-WROOM-1 (240 MHz, 512KB SRAM, 8MB PSRAM, 16MB Flash)

┌──────────────────────────────────────────────────────────────────┐
│  Core 0 — 采样引擎 (实时)                   Core 1 — 服务引擎      │
│                                                                   │
│  GPTimer ISR (1 kHz)                       storage_task (Prio 8)   │
│    │                                        │                      │
│    ├─ KX134 SPI read (50μs)                 ├─ Queue receive       │
│    ├─ ICM SPI read (80μs)                   ├─ Batch buffer 16帧   │
│    ├─ MMC SPI read (60μs, cond)             ├─ f_write to FAT32    │
│    └─ Queue send → raw_queue                └─ f_sync on close     │
│         │                                                          │
│  sensor_task (Prio 10)                     wifi_task (Prio 5)      │
│    │                                        │                      │
│    ├─ Queue receive raw_queue               ├─ AP mode             │
│    ├─ MS5611 I2C read (100Hz, not ISR)      ├─ TCP server :8080    │
│    ├─ Assemble flight frame (28 bytes)      ├─ LIST/GET/DEL/INFO   │
│    ├─ CRC-16 compute                        └─ File streaming      │
│    └─ Queue send → storage_queue                                   │
│                                          ui_task (Prio 3)          │
│  state_machine_task (Prio 5)               │                       │
│    │                                       ├─ 50Hz button scan     │
│    ├─ Event queue receive                  ├─ 5Hz OLED refresh     │
│    └─ State transition logic               ├─ WS2812B RGB LED      │
│                                            ├─ Buzzer beep patterns │
│  state_monitor_task (Prio 5)               └─ Battery monitor      │
│    │                                                               │
│    ├─ Poll state changes                                           │
│    ├─ Call on_state_changed()                                      │
│    └─ Battery low/critical check                                   │
└──────────────────────────────────────────────────────────────────┘

IPC 通道:
  raw_queue:     ISR → sensor_task    (64 × ~50B = 3.2 KB)
  storage_queue: sensor_task → storage  (128 × 28B = 3.6 KB)
  event_queue:   any → state_machine    (16 × 4B = 64 B)
```

## 2. 任务设计

| 任务 | 核心 | 优先级 | 栈 | 周期 | 职责 |
|------|:---:|:---:|------|------|------|
| `sampling_isr` | 0 | HW | — | 1000 Hz | SPI 读取传感器 → raw_queue |
| `sensor_task` | 0 | 10 | 4KB | 事件驱动 | 组装帧 → storage_queue |
| `storage_task` | 1 | 8 | 8KB | 事件驱动 | 批量写 TF 卡 |
| `wifi_task` | 1 | 5 | 8KB | 事件驱动 | TCP 文件服务 |
| `state_machine` | 1 | 5 | 2KB | 事件驱动 | 状态转移 |
| `state_monitor` | 1 | 5 | 2KB | 10 Hz | 状态变化副作用 |
| `ui_task` | 1 | 3 | 4KB | 5 Hz | OLED + 按键 + LED |

## 3. 状态机

```
  [上电] → BOOT → SELF_TEST → IDLE
                                │
                    ┌───────────┼───────────┐
                    │ BTN_UP长按│           │ BTN_DOWN长按
                    ▼           │           ▼
               RECORDING        │       PLAYBACK
                    │           │           │
                    │ BTN_UP短按│           │ BTN_UP短按
                    └───────────┘           │
                         ▲                  │
                         └──────────────────┘
                                   │
                    ┌──────────────┘
                    │ 任何状态 + 致命错误
                    ▼
                  ERROR ──(BTN_BACK)──→ IDLE
```

| 状态 | OLED 显示 | LED | 蜂鸣器 |
|------|------|:---:|------|
| BOOT | "Booting..." 进度 | 灭 | — |
| SELF_TEST | 传感器检查结果 | 快闪 | 失败: 长鸣 |
| IDLE | 设备名 + 电池 + 文件数 | 灭 | — |
| RECORDING | "●REC" + 帧数 + 计时 | 常亮 | 开始: 三短鸣 |
| PLAYBACK | WiFi SSID + IP + 客户端 | 慢闪 | — |
| ERROR | 错误码 + 描述 | 快闪 | 急促鸣 |

## 4. 启动序列

```
1. Bootloader → app_main()
2. NVS flash init
3. SPI bus init (SPI2 for sensors, SPI3 for TF)
4. I2C bus init (I2C0 for MS5611 + OLED)
5. 传感器 probe (WHO_AM_I 检查)
   ├─ KX134 success/fail
   ├─ ICM success/fail
   ├─ MMC success/fail
   └─ MS5611 success/fail (PROM CRC)
6. TF 卡 mount
7. OLED init + 显示自检结果
8. 电池电压读取
9. 创建 FreeRTOS 任务
10. 进入 IDLE
```

## 5. 内存预算

| 项目 | 大小 | 位置 |
|------|------|------|
| raw_queue (64 × 50B) | 3.2 KB | SRAM |
| storage_queue (128 × 28B) | 3.6 KB | SRAM |
| TF 写缓冲 (16 × 28B) | 448 B | SRAM |
| OLED 帧缓冲 (128×64/8) | 1 KB | SRAM |
| FatFS 扇区缓冲 | 512 B | SRAM |
| FreeRTOS 内核 | ~8 KB | SRAM |
| WiFi 栈 | ~16 KB | SRAM |
| 各任务栈 | ~30 KB | SRAM |
| **合计** | **~63 KB** | 512 KB budget |
| 余量 | **449 KB** | 充足 |

## 6. 时序预算 @ 1000 Hz

| 操作 | 耗时 | 备注 |
|------|------|------|
| KX134 SPI 读取 (6B) | 15 μs | SPI 40MHz |
| ICM SPI 读取 (14B) | 16 μs | |
| MMC SPI 读取 (9B, 条件) | 14 μs | 不一定每帧 |
| Queue send | 3 μs | |
| **ISR 最坏合计** | **48 μs** | 4.8% CPU Core 0 |
| sensor_task 帧组装 | 10 μs | |
| MS5611 I2C (100Hz) | 2.5 ms | 只在 100Hz, 不计入 ISR |
| 帧 CRC 计算 | 5 μs | 查表法 |
| **Core 0 总占用** | **~8%** | 余量 92% |

## 7. TF 卡写入策略

```
f_open 时预分配最大文件 (可选)
每 16 帧 f_write 一批 (448 bytes)
飞行中不调 f_sync (保护 FAT 表)
录制结束时调 f_sync + f_close + 回写 header
```

## 8. WiFi 协议

见 `docs/protocol.md`。简述：
- AP SSID: `RocketBB-0001`, 无密码
- IP: 192.168.4.1:8080 TCP
- 命令: `LIST` `GET N` `DEL N` `INFO` `CONFIG KEY VAL`
- GET 响应: +OK <总字节> + 二进制流 + +DONE

## 9. 可靠性设计

| 机制 | 实现 |
|------|------|
| 看门狗 | ESP Task WDT, 5s 超时 |
| 掉电保护 | 录制中掉电 → f_close 在下次 mount 时修复 |
| 传感器故障 | probe 失败 → 出错状态 → OLED 提示 |
| TF 卡故障 | 写失败 → 丢帧计数 → OLED 显示 dropped |
| 电池监控 | 3.3V 阈值停止录制, 3.0V 强制关机 |
| 内存溢出 | 队列满 → 丢帧 (不崩溃) |
