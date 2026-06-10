# Rocket Black Box v2 — 通信协议文档

## 1. 物理层

| 参数 | 值 |
|------|-----|
| 物理介质 | WiFi 802.11b/g/n |
| 模式 | ESP32-S3 AP 模式 |
| SSID | `RocketBB-0001` (0001 = 设备 ID) |
| 加密 | 无 (Open) |
| IP | `192.168.4.1` |
| 端口 | `8080` |
| 传输层 | TCP |
| 应用层 | 文本命令 + 二进制数据 |

## 2. 命令格式

### 通用规则
- 所有命令以 `\n` 结尾
- 响应以 `+OK`、`-ERR` 或 `+DONE` 结尾
- 每条命令独立连接处理（无状态）

---

## 3. 命令列表

### 3.1 LIST — 列出飞行文件

```
发送: LIST\n
响应:
  +OK\n
  FILE 001 20260606_143022.rbf 1680000\n
  FILE 002 20260606_150510.rbf 2520000\n
  .\n
```

每行格式: `FILE <索引> <文件名> <字节大小>`

### 3.2 GET — 下载文件

```
发送: GET 001\n
响应:
  +OK 1680000\n
  [二进制数据流, 总长 1680000 字节]
  +DONE\n
```

### 3.3 DEL — 删除文件

```
发送: DEL 001\n
响应:
  +OK\n
```

### 3.4 INFO — 设备信息

```
发送: INFO\n
响应:
  +OK\n
  DEVICE:RocketBlackBox\n
  VERSION:2.0.0\n
  STATUS:IDLE\n
  FREE_SPACE:15654912\n
  FRAMES:0\n
  RATE:1000\n
  BATTERY:3.85\n
```

### 3.5 CONFIG — 配置参数 (可选)

```
发送: CONFIG RATE 500\n
响应:
  +OK\n
```

---

## 4. 数据格式 (.rbf 文件)

### 文件头部 (128 字节)

```
Offset  Size  Field          Description
────────────────────────────────────────────
 0       4    magic          0x32464252 ("RBF2", LE)
 4       4    version        0x00010000
 8       4    frame_count    总帧数
12       4    sample_rate    采样率 (Hz)
16       8    start_utc      起始 UTC Unix 时间戳
24       4    frame_size     每帧字节数 (28)
28       2    accel_scale    加速度 LSB/g
30       2    gyro_scale     角速度 LSB/dps
32       2    mag_scale      磁场 LSB/Gauss
34       2    pressure_scale 气压 LSB/hPa × 100
36       2    temp_scale     温度 LSB/°C × 100
38      90    reserved       保留 (校准数据)
────────────────────────────────────────────
128 字节
```

### 数据帧 (28 字节)

```
Offset  Size  Field         Description
────────────────────────────────────────
 0       4    timestamp_ms  飞行毫秒 (uint32 LE)
 4       2    accel_x       加速度 X, int16 LE
 6       2    accel_y       加速度 Y
 8       2    accel_z       加速度 Z
10       2    gyro_x        角速度 X, int16 LE
12       2    gyro_y        角速度 Y
14       2    gyro_z        角速度 Z
16       2    mag_x         磁场 X, int16 LE
18       2    mag_y         磁场 Y
20       2    mag_z         磁场 Z
22       2    pressure      气压, uint16 LE (×0.01 hPa)
24       2    temperature   温度, int16 LE (×0.01 °C)
26       2    crc16         CRC-16/CCITT of bytes 0-25
────────────────────────────────────────
28 字节
```

### CRC 计算
- 算法: CRC-16/CCITT
- 多项式: x^16 + x^12 + x^5 + 1 (0x1021)
- 初始值: 0xFFFF
- 计算范围: 帧的字节 0-25

### 物理量转换
```
加速度 (g)    = raw_accel / 2048
角速度 (dps)  = raw_gyro  / 16.4
磁场 (Gauss)  = raw_mag   / 4096
气压 (hPa)    = raw_pressure / 100
温度 (°C)     = raw_temp     / 100
```

---

## 5. 错误码

| 响应 | 含义 |
|------|------|
| `-ERR` | 通用错误 (命令格式错、文件不存在等) |
| `+OK` | 命令成功 |
| `+DONE` | 传输完成 |
