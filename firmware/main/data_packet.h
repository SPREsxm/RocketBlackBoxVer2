/**
 * @file data_packet.h
 * @brief Rocket Black Box v2 — Binary data format definition
 *
 * Single frame: 28 bytes
 * File header: 128 bytes (38-byte core + 26-byte avionics status + 64-byte reserved)
 * 1000 Hz → 28 KB/s → 1.68 MB/min
 */

#ifndef DATA_PACKET_H
#define DATA_PACKET_H

#include <stdint.h>
#include <stdbool.h>
#include <string.h>

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * Constants
 *===========================================================================*/

#define RBF_MAGIC            0x32464252  /* "RBF2" LE */
#define RBF_VERSION          0x00010001  /* bumped: +avionics block */
#define RBF_HEADER_SIZE      128
#define RBF_FRAME_SIZE       28

#define SAMPLE_RATE_HZ       1000
#define SAMPLE_INTERVAL_US   1000

/*===========================================================================
 * Single Frame (28 bytes)
 *===========================================================================*/

#pragma pack(push, 1)
typedef struct {
    uint32_t timestamp_ms;   /*  0: Flight elapsed ms */
    int16_t  accel_x;        /*  4: Accel X, LSB/g */
    int16_t  accel_y;        /*  6: Accel Y */
    int16_t  accel_z;        /*  8: Accel Z */
    int16_t  gyro_x;         /* 10: Gyro X, LSB/dps */
    int16_t  gyro_y;         /* 12: Gyro Y */
    int16_t  gyro_z;         /* 14: Gyro Z */
    int16_t  mag_x;          /* 16: Mag X */
    int16_t  mag_y;          /* 18: Mag Y */
    int16_t  mag_z;          /* 20: Mag Z */
    uint16_t pressure;       /* 22: Pressure, 0.01 hPa */
    int16_t  temperature;    /* 24: Temperature, 0.01 C */
    uint16_t crc16;          /* 26: CRC-16/CCITT of bytes 0-25 */
} __attribute__((packed)) flight_frame_t;
#pragma pack(pop)

_Static_assert(sizeof(flight_frame_t) == RBF_FRAME_SIZE,
               "flight_frame_t must be 28 bytes");

/*===========================================================================
 * Avionics Status Block (26 bytes)
 *
 * Captured once at recording start, written into the header.
 * Updated fields (max_drop_consecutive, error_flags) are written
 * back when the file is closed.
 *===========================================================================*/

#pragma pack(push, 1)
typedef struct {
    uint8_t  selftest_mask;          /*  0: bitmask of passed sensors (SELFTEST_*) */
    uint8_t  sensor_count;           /*  1: number of sensors detected (0-4) */
    uint16_t battery_start_mv;       /*  2: battery voltage at recording start (mV) */
    int16_t  board_temp_start;       /*  4: onboard temp at start (0.01 °C) */
    uint8_t  firmware_ver_major;     /*  6: firmware major version */
    uint8_t  firmware_ver_minor;     /*  7: firmware minor version */
    uint8_t  firmware_ver_patch;     /*  8: firmware patch version */
    uint8_t  device_serial;          /*  9: device serial number (0-255) */
    uint32_t flight_number;          /* 10: monotonic flight counter */
    uint16_t max_drop_consecutive;   /* 14: max consecutive dropped frames */
    uint8_t  error_flags;            /* 16: error flags during flight (bitmask) */
    uint8_t  padding;                /* 17: alignment */
    uint32_t avionics_crc;           /* 18: CRC-32 of bytes 0-17 for integrity */
    uint16_t avionics_size;          /* 22: size of this block (26) for forward compat */
    uint16_t reserved_av;            /* 24: reserved for future avionics fields */
} __attribute__((packed)) avionics_status_t;
#pragma pack(pop)

_Static_assert(sizeof(avionics_status_t) == 26,
               "avionics_status_t must be 26 bytes");

/*===========================================================================
 * File Header (128 bytes)
 *
 *  0-37 : core header
 * 38-63 : avionics status
 * 64-127: reserved (sensor calibration, thermal log, etc.)
 *===========================================================================*/

#pragma pack(push, 1)
typedef struct {
    /* --- Core (38 bytes) --- */
    uint32_t magic;           /*   0: "RBF2" */
    uint32_t version;         /*   4: 0x00010001 */
    uint32_t frame_count;     /*   8: total frames (filled on close) */
    uint32_t sample_rate;     /*  12: Hz */
    uint64_t start_utc;       /*  16: Unix UTC timestamp */
    uint32_t frame_size;      /*  24: 28 */
    int16_t  accel_scale;     /*  28: KX134 LSB/g */
    int16_t  gyro_scale;      /*  30: ICM LSB/dps × 10 */
    int16_t  mag_scale;       /*  32: MMC LSB/Gauss */
    uint16_t pressure_scale;  /*  34: MS5611 LSB/hPa × 100 */
    int16_t  temp_scale;      /*  36: MS5611 LSB/°C × 100 */
    /* --- Avionics (26 bytes) --- */
    avionics_status_t avionics; /* 38-63: hardware status snapshot */
    /* --- Reserved (64 bytes) --- */
    uint8_t  reserved[64];    /*  64-127: future use (calibration, thermal log) */
} __attribute__((packed)) rbf_header_t;
#pragma pack(pop)

_Static_assert(sizeof(rbf_header_t) == RBF_HEADER_SIZE,
               "rbf_header_t must be 128 bytes");

/*===========================================================================
 * Avionics error flags (bitmask)
 *===========================================================================*/

#define AVIONICS_ERR_SENSOR_TIMEOUT   (1 << 0)  /* A sensor stopped responding */
#define AVIONICS_ERR_TF_WRITE_FAIL    (1 << 1)  /* TF card write error */
#define AVIONICS_ERR_BATTERY_LOW      (1 << 2)  /* Battery dropped below threshold */
#define AVIONICS_ERR_OVER_TEMP        (1 << 3)  /* Board temperature exceeded limit */
#define AVIONICS_ERR_SPI_CRC          (1 << 4)  /* SPI communication CRC mismatch */

/*===========================================================================
 * Sensor scales
 *===========================================================================*/

#define ACCEL_SCALE_64G     512     /* KX134-1211 ±64g → 512 LSB/g */
#define ACCEL_SCALE_8G      4096    /* KX134-1211 ±8g ground mode */
#define GYRO_SCALE_2000DPS  16.4f   /* ICM-42688-P ±2000 dps */
#define MAG_SCALE_8GAUSS    4096    /* MMC5983MA ±8G */
#define PRESSURE_SCALE      100     /* MS5611: 0.01 hPa / LSB */
#define TEMP_SCALE          100     /* 0.01 °C / LSB */

/*===========================================================================
 * Helper macros
 *===========================================================================*/

#define RBF_FRAME_COUNT(h)   ((h)->frame_count)
#define RBF_DATA_SIZE(h)     ((h)->frame_count * RBF_FRAME_SIZE)
#define RBF_FILE_SIZE(h)     (RBF_HEADER_SIZE + RBF_DATA_SIZE(h))

static inline float accel_raw_to_g(int16_t raw) { return (float)raw / ACCEL_SCALE_64G; }
static inline float gyro_raw_to_dps(int16_t raw) { return (float)raw / GYRO_SCALE_2000DPS; }
static inline float mag_raw_to_gauss(int16_t raw) { return (float)raw / MAG_SCALE_8GAUSS; }
static inline float pressure_raw_to_hpa(uint16_t raw) { return (float)raw / PRESSURE_SCALE; }
static inline float temp_raw_to_c(int16_t raw) { return (float)raw / TEMP_SCALE; }

/*===========================================================================
 * CRC-16/CCITT for frames
 *===========================================================================*/

static inline uint16_t crc16_ccitt(const uint8_t *data, size_t len) {
    uint16_t crc = 0xFFFF;
    for (size_t i = 0; i < len; i++) {
        crc ^= (uint16_t)data[i] << 8;
        for (int j = 0; j < 8; j++)
            crc = (crc & 0x8000) ? (crc << 1) ^ 0x1021 : (crc << 1);
    }
    return crc;
}

static inline uint16_t frame_calc_crc(const flight_frame_t *f) {
    return crc16_ccitt((const uint8_t *)f, 26);
}

static inline bool frame_crc_ok(const flight_frame_t *f) {
    return f->crc16 == frame_calc_crc(f);
}

/*===========================================================================
 * CRC-32 for avionics block
 *===========================================================================*/

static inline uint32_t crc32_ieee(const uint8_t *data, size_t len) {
    uint32_t crc = 0xFFFFFFFF;
    for (size_t i = 0; i < len; i++) {
        crc ^= data[i];
        for (int j = 0; j < 8; j++)
            crc = (crc & 1) ? (crc >> 1) ^ 0xEDB88320 : (crc >> 1);
    }
    return ~crc;
}

#ifdef __cplusplus
}
#endif

#endif /* DATA_PACKET_H */
