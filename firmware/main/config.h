/**
 * @file config.h
 * @brief Rocket Black Box v2 — Global Hardware & Firmware Configuration
 *
 * Generates the canonical pin assignment for ESP32-S3-WROOM-1-N16R8.
 * All macros are compile-time constants — no runtime overhead.
 */

#ifndef CONFIG_H
#define CONFIG_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * Device Identity
 *===========================================================================*/

#define DEVICE_NAME         "RocketBB"
#define DEVICE_VERSION      "2.0.0"
#define DEVICE_SERIAL       0x0001

/*===========================================================================
 * System
 *===========================================================================*/

#define WATCHDOG_TIMEOUT_SEC    5
#define HEARTBEAT_MS            1000

/*===========================================================================
 * WiFi AP
 *===========================================================================*/

#define WIFI_AP_SSID        "RocketBB-0001"
#define WIFI_AP_IP          "192.168.4.1"
#define WIFI_AP_PORT        8080
#define WIFI_AP_MAX_CLIENTS 1

/*===========================================================================
 * Sampling
 *===========================================================================*/

#define SAMPLE_RATE_HZ          1000
#define SAMPLE_INTERVAL_US      1000
#define SENSOR_QUEUE_DEPTH      64
#define STORAGE_QUEUE_DEPTH     128
#define STORAGE_WRITE_BATCH     16
#define EVENT_QUEUE_DEPTH       16

/*===========================================================================
 * SPI2 — Sensor Bus @ 40 MHz (FSPI)
 *===========================================================================*/

#define SENSOR_SPI_HOST         SPI2_HOST
#define SENSOR_SPI_MOSI         11
#define SENSOR_SPI_MISO         12
#define SENSOR_SPI_SCLK         13
#define SENSOR_SPI_SPEED_HZ     40000000

/* --- KX134-1211: ±64g 3-axis accelerometer --- */
#define KX134_CS_GPIO           14
#define KX134_SPI_HOST          SPI2_HOST
#define KX134_INT_GPIO          16

/* --- ICM-42688-P: ±2000dps 3-axis gyroscope --- */
#define ICM_CS_GPIO             10
#define ICM_SPI_HOST            SPI2_HOST
#define ICM_INT_GPIO            17
#define ICM_GYRO_FS             0       /* ±2000 dps */

/* --- MMC5983MA: ±8G 3-axis magnetometer --- */
#define MMC_CS_GPIO             21
#define MMC_SPI_HOST            SPI2_HOST
#define MMC_INT_GPIO            18

/*===========================================================================
 * SPI3 — TF Card @ 20 MHz
 *===========================================================================*/

#define TF_SPI_HOST             SPI3_HOST
#define TF_SPI_MOSI             35
#define TF_SPI_MISO             36
#define TF_SPI_SCLK             37
#define TF_CS_GPIO              38
#define TF_SPI_SPEED_HZ         20000000
#define TF_MOUNT_POINT          "/sdcard"
#define TF_MAX_FILES            64
#define TF_FILENAME_MAX         32
#define TF_FILE_EXT             ".rbf"

/*===========================================================================
 * I2C0 — MS5611 + SSD1306 @ 400 kHz
 *===========================================================================*/

#define I2C_PORT                I2C_NUM_0
#define I2C_SDA_GPIO            4
#define I2C_SCL_GPIO            5
#define I2C_SPEED_HZ            400000

#define MS5611_ADDR             0x76
#define SSD1306_ADDR            0x3C

/*===========================================================================
 * OLED (SSD1306)
 *===========================================================================*/

#define OLED_WIDTH              128
#define OLED_HEIGHT             64
#define OLED_REFRESH_MS         200     /* 5 Hz */

/*===========================================================================
 * Buttons (internal pull-up, press = low)
 *===========================================================================*/

#define BTN_UP_GPIO             9
#define BTN_DOWN_GPIO           1
#define BTN_SELECT_GPIO         2
#define BTN_BACK_GPIO           8

#define BTN_DEBOUNCE_MS         50
#define BTN_LONG_PRESS_MS       2000
#define BTN_SCAN_MS             20      /* 50 Hz */

/*===========================================================================
 * Indicators
 *===========================================================================*/

#define LED_STATUS_GPIO         6       /* Sink mode: 3V3→LED→R→GPIO */
#define BUZZER_GPIO             7       /* PWM → NPN base */
#define WS2812B_GPIO            15      /* RGB LED data */

/*===========================================================================
 * Battery Monitor
 *===========================================================================*/

#define BATTERY_ADC_CHANNEL     ADC_CHANNEL_0  /* GPIO3, ADC1_CH0 */
#define BATTERY_ADC_UNIT        ADC_UNIT_1
#define BATTERY_ADC_ATTEN       ADC_ATTEN_DB_12
#define BATTERY_ADC_BITWIDTH    ADC_BITWIDTH_12
#define BATTERY_DIVIDER_RATIO   0.6f    /* R23=20k upper, R27=30k lower */
#define BATTERY_LOW_THRESHOLD   3.3f    /* Stop recording */
#define BATTERY_CRITICAL        3.0f    /* Force shutdown */

/*===========================================================================
 * State Machine
 *===========================================================================*/

typedef enum {
    STATE_BOOT = 0,
    STATE_SELF_TEST,
    STATE_IDLE,
    STATE_ARMED,       /* Auto-trigger: waiting for launch */
    STATE_RECORDING,
    STATE_PLAYBACK,
    STATE_ERROR,
    STATE_COUNT
} system_state_t;

typedef enum {
    EVENT_BTN_UP_SHORT = 0,
    EVENT_BTN_UP_LONG,
    EVENT_BTN_DOWN_SHORT,
    EVENT_BTN_DOWN_LONG,
    EVENT_BTN_SELECT_SHORT,
    EVENT_BTN_SELECT_LONG,
    EVENT_BTN_BACK_SHORT,
    EVENT_BTN_BACK_LONG,
    EVENT_SELF_TEST_DONE,
    EVENT_SELF_TEST_FAIL,
    EVENT_LAUNCH_DETECTED,     /* Auto-trigger: >2g for 0.5s */
    EVENT_LANDING_DETECTED,    /* Auto-stop: altitude stable for 30s */
    EVENT_TF_FULL,
    EVENT_TF_ERROR,
    EVENT_BATTERY_LOW,
    EVENT_BATTERY_CRITICAL,
    EVENT_RECORD_DONE,
    EVENT_WIFI_CONNECTED,
    EVENT_WIFI_DISCONNECTED,
    EVENT_ERROR_CLEAR,
    EVENT_FORCE_EXIT,          /* 10s long-press to force IDLE */
    EVENT_ALT_REF_SET,         /* Altitude reference captured */
} system_event_t;

/* Trigger modes */
typedef enum {
    TRIGGER_MANUAL = 0,
    TRIGGER_AUTO   = 1,
} trigger_mode_t;

/*===========================================================================
 * FreeRTOS Task Priorities & Stacks
 *===========================================================================*/

#define TASK_PRIO_SENSOR        10
#define TASK_PRIO_STORAGE       8
#define TASK_PRIO_WIFI          5
#define TASK_PRIO_STATE         5
#define TASK_PRIO_MONITOR       5
#define TASK_PRIO_UI            3

#define TASK_STACK_SENSOR       4096
#define TASK_STACK_STORAGE      8192
#define TASK_STACK_WIFI         8192
#define TASK_STACK_STATE        2048
#define TASK_STACK_MONITOR      2048
#define TASK_STACK_UI           4096

/*===========================================================================
 * Self-Test Result Bitmask
 *===========================================================================*/

#define SELFTEST_KX134_OK       (1 << 0)
#define SELFTEST_ICM_OK         (1 << 1)
#define SELFTEST_MMC_OK         (1 << 2)
#define SELFTEST_MS5611_OK      (1 << 3)
#define SELFTEST_TF_OK          (1 << 4)
#define SELFTEST_ALL_OK         0x1F

#ifdef __cplusplus
}
#endif

#endif /* CONFIG_H */
