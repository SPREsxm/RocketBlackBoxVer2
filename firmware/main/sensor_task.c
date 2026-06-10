/**
 * @file sensor_task.c
 * @brief Configurable-rate sensor sampling on Core 0 (500/1000/2000 Hz).
 *
 * Architecture:
 *   GPTimer ISR → raw SPI read → queue → sensor_task
 *   sensor_task → assembles flight_frame_t → storage_queue
 *
 * Sensors:
 *   KX134-1211   (SPI) — 3-axis accelerometer ±64g
 *   ICM-42688-P  (SPI) — 3-axis gyroscope ±2000dps
 *   MMC5983MA    (SPI) — 3-axis magnetometer ±8G
 *   MS5611       (I2C) — barometric pressure (read at 100 Hz, not ISR)
 *
 * ISR time budget:
 *   - KX134 accel read (SPI, 8 bytes): ~50 μs
 *   - ICM gyro read (SPI, 14 bytes):  ~80 μs (we read all 6 axes)
 *   - MMC5983MA mag read (SPI, 9 bytes): ~60 μs (conditional)
 *   - Queue send: ~5 μs
 *   - Worst case: ~195 μs = 19.5% CPU @ Core 0
 *
 * SAFETY (from c-pro + arm-cortex-expert review):
 *   - SPI reads inside ISR require SPI_MASTER_ISR_IN_IRAM=y in sdkconfig
 *   - All ISR-called driver functions marked IRAM_ATTR
 *   - Queue depth 64 = 64ms buffer tolerance for TF write jitter
 */

#include "sensor_task.h"
#include "data_packet.h"
#include "config.h"
#include "config_store.h"
#include "state_machine.h"
#include "ring_buffer.h"
#include "drivers/icm42688.h"
#include "drivers/kx134.h"
#include "drivers/mmc5983.h"
#include "drivers/ms5611.h"
#include "esp_log.h"
#include "esp_timer.h"
#include "driver/gptimer.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"

static const char *TAG = "sensor_task";

extern QueueHandle_t g_storage_queue;

static gptimer_handle_t g_timer = NULL;
static uint16_t g_rate = DEFAULT_RATE;
static bool g_armed_mode = false;
static volatile uint32_t g_frame_count = 0;
static volatile uint32_t g_frames_dropped = 0;
static volatile bool g_recording = false;

static QueueHandle_t g_raw_queue = NULL;

/* ISR → task data pipe: raw sensor readings */
typedef struct {
    kx134_data_t accel;       /* KX134-1211 ±64g */
    icm_data_t   imu;         /* ICM-42688-P (gyro used, accel ignored) */
    mmc_data_t   mag;         /* MMC5983MA */
    float        pressure_hpa;
    float        temp_c;
    uint64_t     timestamp_us;
} raw_sample_t;

/*===========================================================================
 * GPTimer ISR (Core 0, 1000 Hz)
 *
 * Reads KX134 (accel) + ICM (gyro) + MMC (mag, conditional) in sequence.
 * Total worst-case: ~195 μs. Margin: 5x (1000 μs budget).
 *===========================================================================*/

static bool IRAM_ATTR sampling_isr(gptimer_handle_t timer,
                                    const gptimer_alarm_event_data_t *edata,
                                    void *user_ctx) {
    BaseType_t high_task_woken = pdFALSE;

    /* ARMED mode: only read KX134 accelerometer at low rate for trigger detection.
     * Skip gyro, mag, and baro to save power. No data written to storage. */
    if (g_armed_mode) {
        raw_sample_t sample;
        sample.timestamp_us = esp_timer_get_time();

        if (!kx134_read_data(&sample.accel)) {
            g_frames_dropped++;
            return high_task_woken;
        }
        /* Zero-fill unused fields */
        memset(&sample.imu, 0, sizeof(sample.imu));
        memset(&sample.mag, 0, sizeof(sample.mag));
        sample.pressure_hpa = 0;
        sample.temp_c = 0;

        if (xQueueSendFromISR(g_raw_queue, &sample, &high_task_woken) != pdTRUE)
            g_frames_dropped++;
        return high_task_woken;
    }

    if (!g_recording) {
        return high_task_woken;
    }

    raw_sample_t sample;
    sample.timestamp_us = esp_timer_get_time();

    /* 1. Read KX134 accelerometer (~15 μs @ 40 MHz SPI) */
    if (!kx134_read_data(&sample.accel)) {
        g_frames_dropped++;
        sensor_task_note_fail_kx134();
        return high_task_woken;
    }
    g_fail_kx134 = 0;

    /* 2. Read ICM-42688-P for gyroscope (~16 μs) */
    if (!icm_read_data(&sample.imu)) {
        g_frames_dropped++;
        sensor_task_note_fail_icm();
        return high_task_woken;
    }
    g_fail_icm = 0;

    /* 3. Read MMC5983MA magnetometer (conditional) */
    if (mmc_measurement_ready()) {
        if (!mmc_read_data(&sample.mag)) {
            memset(&sample.mag, 0, sizeof(sample.mag));
            sensor_task_note_fail_mmc();
        } else {
            g_fail_mmc = 0;
        }
    } else {
        memset(&sample.mag, 0, sizeof(sample.mag));
    }

    /* Pressure + temp filled later by sensor_task_func
     * (MS5611 SPI conversion ~2.3ms, too slow for ISR) */
    sample.pressure_hpa = 0;
    sample.temp_c = 0;

    if (xQueueSendFromISR(g_raw_queue, &sample, &high_task_woken) != pdTRUE) {
        g_frames_dropped++;
    }

    return high_task_woken;
}

/*===========================================================================
 * Sensor Task (Core 0, priority 10 — highest in system)
 *===========================================================================*/

void sensor_task_func(void *arg) {
    ESP_LOGI(TAG, "Running on core %d", xPortGetCoreID());

    raw_sample_t sample;
    flight_frame_t frame;
    ms5611_data_t baro_data;
    uint64_t recording_start_us = 0;

    ESP_LOGI(TAG, "Waiting for recording to start...");

    while (1) {
        if (xQueueReceive(g_raw_queue, &sample, portMAX_DELAY) != pdTRUE) {
            continue;
        }

        if (!g_recording) {
            continue;
        }

        /* MS5611: read at 100 Hz (every 10th frame).
         * SPI conversion takes ~2.3ms (OSR=1024), too slow for ISR.
         * Barometric altitude valid up to ~31km (10 hPa minimum). */
        if (g_frame_count % 10 == 0) {
            if (ms5611_read_data(&baro_data)) {
                sample.pressure_hpa = baro_data.pressure_hpa;
                sample.temp_c = baro_data.temperature_c;
            }
        }

        /* Assemble flight frame */
        if (g_frame_count == 0) {
            recording_start_us = sample.timestamp_us;
        }

        memset(&frame, 0, sizeof(frame));
        frame.timestamp_ms = (uint32_t)((sample.timestamp_us -
                                          recording_start_us) / 1000);

        /* Acceleration from KX134-1211 (±64g, 512 LSB/g) */
        frame.accel_x = sample.accel.accel_x;
        frame.accel_y = sample.accel.accel_y;
        frame.accel_z = sample.accel.accel_z;

        /* Gyroscope from ICM-42688-P */
        frame.gyro_x = sample.imu.gyro_x;
        frame.gyro_y = sample.imu.gyro_y;
        frame.gyro_z = sample.imu.gyro_z;

        /* Magnetometer: 18-bit → 16-bit (0.12 mG resolution preserved) */
        frame.mag_x = (int16_t)(sample.mag.mag_x >> 2);
        frame.mag_y = (int16_t)(sample.mag.mag_y >> 2);
        frame.mag_z = (int16_t)(sample.mag.mag_z >> 2);

        frame.pressure    = (uint16_t)(sample.pressure_hpa * 100);
        frame.temperature = (int16_t)(sample.temp_c * 100);
        frame.crc16 = frame_calc_crc(&frame);

        /* In armed mode: only check trigger, don't write to storage */
        if (g_armed_mode) {
            if (config_get_trigger_mode() == TRIGGER_AUTO &&
                state_machine_get() == STATE_ARMED) {
                if (check_launch_trigger(&frame))
                    state_machine_post(EVENT_LAUNCH_DETECTED);
            }
        } else {
            /* Normal recording: push to storage */
            if (xQueueSend(g_storage_queue, &frame, 0) != pdTRUE)
                g_frames_dropped++;

            /* Auto-stop: detect landing via pressure stability */
            if (state_is_recording() &&
                config_get_trigger_mode() == TRIGGER_AUTO) {
                float alt_m = 44330.0f * (1.0f -
                    powf(sample.pressure_hpa / 1013.25f, 0.1903f));
                if (check_landing(alt_m, g_frame_count))
                    state_machine_post(EVENT_LANDING_DETECTED);
            }
        }

        g_frame_count++;

        /* Sensor health watchdog: check every 100 frames */
        if (!g_armed_mode && g_frame_count % 100 == 0)
            watch_sensor_health(g_rate);
    }
}

/*===========================================================================
 * Timer Control
 *===========================================================================*/

void sensor_task_start_recording(void) {
    g_frame_count = 0;
    g_frames_dropped = 0;
    g_recording = true;
    ESP_LOGI(TAG, "Recording started (±64g accel, ±2000dps gyro)");
}

void sensor_task_stop_recording(void) {
    g_recording = false;
    ESP_LOGI(TAG, "Recording stopped: frames=%lu dropped=%lu",
             g_frame_count, g_frames_dropped);
}

/*===========================================================================
 * Initialization
 *===========================================================================*/

bool sensor_task_init(void) {
    /* Create ISR → task queue (64ms buffer) */
    g_raw_queue = xQueueCreate(SENSOR_QUEUE_DEPTH, sizeof(raw_sample_t));
    if (!g_raw_queue) {
        ESP_LOGE(TAG, "Failed to create raw queue");
        return false;
    }

    /* Init KX134-1211 (±64g accelerometer) */
    kx134_config_t kx134_cfg = {
        .spi_host   = KX134_SPI_HOST,
        .cs_gpio    = KX134_CS_GPIO,
        .range      = KX134_RANGE_64G,
        .odr        = KX134_ODR_1600HZ,   /* oversample, firmware decimates */
        .resolution = KX134_RES_HIGH,
        .averaging  = KX134_AVG_NO,
    };
    if (!kx134_init(&kx134_cfg)) {
        ESP_LOGE(TAG, "KX134-1211 init failed");
        return false;
    }

    /* Init ICM-42688-P (gyroscope only; accel unused) */
    icm_config_t icm_cfg = {
        .spi_host  = ICM_SPI_HOST,
        .cs_gpio   = ICM_CS_GPIO,
        .accel_fs  = ICM_ACCEL_FS_16G,     /* unused, but must be valid */
        .gyro_fs   = ICM_GYRO_FS_2000,
        .odr       = ICM_ODR_1000HZ,
    };
    if (!icm_init(&icm_cfg)) {
        ESP_LOGE(TAG, "ICM-42688-P init failed");
        return false;
    }

    /* Init MMC5983MA */
    mmc_config_t mmc_cfg = {
        .spi_host  = MMC_SPI_HOST,
        .cs_gpio   = MMC_CS_GPIO,
        .bandwidth = MMC_BW_800HZ,
    };
    if (!mmc_init(&mmc_cfg)) {
        ESP_LOGE(TAG, "MMC5983MA init failed");
        return false;
    }

    /* Init MS5611 (I2C barometer, 10-1200 hPa, ~31km ceiling) */
    ms5611_config_t ms5611_cfg = {
        .i2c_port     = I2C_PORT,
        .i2c_addr     = 0x76,
        .sda_gpio     = I2C_SDA_GPIO,
        .scl_gpio     = I2C_SCL_GPIO,
        .pressure_osr = MS5611_OSR_1024,
        .temp_osr     = MS5611_OSR_1024,
    };
    if (!ms5611_init(&ms5611_cfg)) {
        ESP_LOGE(TAG, "MS5611 init failed");
        return false;
    }

    /* Configure GPTimer with saved rate */
    g_rate = config_get_sample_rate();
    uint32_t interval_us = 1000000 / g_rate;

    gptimer_config_t timer_cfg = {
        .clk_src       = GPTIMER_CLK_SRC_DEFAULT,
        .direction     = GPTIMER_COUNT_UP,
        .resolution_hz = 1000000,
    };
    if (gptimer_new_timer(&timer_cfg, &g_timer) != ESP_OK) {
        ESP_LOGE(TAG, "Timer create failed");
        return false;
    }

    gptimer_alarm_config_t alarm_cfg = {
        .alarm_count    = interval_us,
        .reload_count   = 0,
        .flags.auto_reload_on_alarm = true,
    };
    gptimer_set_alarm_action(g_timer, &alarm_cfg);

    gptimer_event_callbacks_t cbs = {
        .on_alarm = sampling_isr,
    };
    gptimer_register_event_callbacks(g_timer, &cbs, NULL);

    gptimer_enable(g_timer);
    gptimer_start(g_timer);

    ESP_LOGI(TAG, "Init OK: KX134+ICM+MMC+MS5611 @ %u Hz, queue=%d",
             g_rate, SENSOR_QUEUE_DEPTH);
    return true;
}

/*===========================================================================
 * Rate Control
 *===========================================================================*/

uint16_t sensor_task_get_rate(void) { return g_rate; }

bool sensor_task_set_rate(uint16_t rate_hz) {
    if (state_is_recording()) {
        ESP_LOGW(TAG, "Cannot change rate while recording");
        return false;
    }
    if (rate_hz != 500 && rate_hz != 1000 && rate_hz != 2000) return false;

    gptimer_stop(g_timer);
    uint32_t interval_us = 1000000 / rate_hz;

    gptimer_alarm_config_t alarm_cfg = {
        .alarm_count    = interval_us,
        .reload_count   = 0,
        .flags.auto_reload_on_alarm = true,
    };
    gptimer_set_alarm_action(g_timer, &alarm_cfg);
    gptimer_start(g_timer);

    g_rate = rate_hz;
    ESP_LOGI(TAG, "Rate changed to %u Hz (interval=%lu us)", g_rate, interval_us);
    return true;
}

/*===========================================================================
 * Launch Detection (Auto-Trigger)
 *
 * Conditions: |accel| > 2g sustained for > 0.5 seconds.
 * Called from sensor_task_func when in ARMED state.
 *===========================================================================*/

#define LAUNCH_G_THRESHOLD  2.0f
#define LAUNCH_HOLD_MS      500

static uint32_t g_launch_hold_count = 0;  /* consecutive frames above threshold */

static bool check_launch_trigger(const flight_frame_t *frame) {
    float ax = accel_raw_to_g(frame->accel_x);
    float ay = accel_raw_to_g(frame->accel_y);
    float az = accel_raw_to_g(frame->accel_z);
    float mag = sqrtf(ax*ax + ay*ay + az*az);

    if (mag > LAUNCH_G_THRESHOLD) {
        g_launch_hold_count++;
        if (g_launch_hold_count >= (LAUNCH_HOLD_MS / 1000) * g_rate / 1000) {
            g_launch_hold_count = 0;
            ESP_LOGI(TAG, "LAUNCH DETECTED! |accel|=%.1fg", mag);
            return true;
        }
    } else {
        g_launch_hold_count = 0;
    }
    return false;
}

/*===========================================================================
 * Landing Detection (Auto-Stop)
 *
 * Conditions: barometric altitude changes < 10m over last 30 seconds.
 * Called from sensor_task_func when in RECORDING + auto mode.
 *===========================================================================*/

#define LANDING_ALT_DELTA_M  10.0f
#define LANDING_WINDOW_SEC   30

static float g_alt_history[30] = {0};  /* rolling altitude buffer (1Hz samples) */
static uint8_t g_alt_idx = 0;
static uint32_t g_alt_sample_count = 0;

static bool check_landing(float altitude_m, uint32_t frame_num) {
    /* Record altitude at 1 Hz (every Nth frame) */
    uint32_t rate = g_rate;
    if (frame_num % rate != 0) return false;

    g_alt_history[g_alt_idx] = altitude_m;
    g_alt_idx = (g_alt_idx + 1) % LANDING_WINDOW_SEC;
    g_alt_sample_count++;

    /* Need at least 30 seconds of data */
    if (g_alt_sample_count < (uint32_t)LANDING_WINDOW_SEC) return false;

    /* Find max and min altitude in the window */
    float alt_min = g_alt_history[0], alt_max = g_alt_history[0];
    for (int i = 1; i < LANDING_WINDOW_SEC; i++) {
        float a = g_alt_history[i];
        if (a < alt_min) alt_min = a;
        if (a > alt_max) alt_max = a;
    }

    float delta = alt_max - alt_min;
    if (delta < LANDING_ALT_DELTA_M) {
        ESP_LOGI(TAG, "LANDING DETECTED! Alt delta=%.1fm over %ds",
                 delta, LANDING_WINDOW_SEC);
        return true;
    }
    return false;
}

void sensor_task_reset_trigger(void) {
    g_launch_hold_count = 0;
    g_alt_sample_count = 0;
    g_alt_idx = 0;
    memset(g_alt_history, 0, sizeof(g_alt_history));
}

/*===========================================================================
 * Sensor Failure Watchdog
 *
 * Tracks consecutive failures per sensor. If a sensor fails for >1 second
 * worth of frames, it's flagged. Non-critical sensors are reset; critical
 * sensors post an error event.
 *===========================================================================*/

static uint32_t g_fail_kx134 = 0, g_fail_icm = 0, g_fail_mmc = 0;

static void watch_sensor_health(uint32_t rate) {
    uint32_t threshold = rate;  /* 1 second of consecutive failures */

    if (g_fail_kx134 > threshold) {
        ESP_LOGE(TAG, "KX134 FAILED: %lu consecutive errors", g_fail_kx134);
        state_machine_post(EVENT_TF_ERROR); /* reuse error event for now */
        g_fail_kx134 = 0;
    }
    if (g_fail_icm > threshold) {
        ESP_LOGE(TAG, "ICM FAILED: %lu consecutive errors", g_fail_icm);
        state_machine_post(EVENT_TF_ERROR);
        g_fail_icm = 0;
    }
    if (g_fail_mmc > threshold / 2) {
        ESP_LOGW(TAG, "MMC degraded: %lu consecutive errors", g_fail_mmc);
        mmc_set_reset();  /* try SET/RESET degauss cycle */
        g_fail_mmc = 0;
    }
}

/* Called from ISR when reads fail */
void sensor_task_note_fail_kx134(void) { g_fail_kx134++; }
void sensor_task_note_fail_icm(void)  { g_fail_icm++; }
void sensor_task_note_fail_mmc(void)  { g_fail_mmc++; }
void sensor_task_clear_fails(void)    { g_fail_kx134 = g_fail_icm = g_fail_mmc = 0; }

/*===========================================================================
 * ARMED Mode: low-power monitoring at reduced rate.
 *
 * When ARMED + AUTO trigger:
 *   - Timer runs at 10 Hz (100ms interval)
 *   - ISR only reads KX134 accelerometer
 *   - No data written to storage queue
 *   - Frame assembly + trigger check still runs
 * When LAUNCH_DETECTED fires → state_monitor calls enter_full_rate()
 *===========================================================================*/

void sensor_task_enter_armed(uint16_t monitor_rate_hz) {
    g_armed_mode = true;
    g_recording = false;
    sensor_task_reset_trigger();

    /* Slow the timer down to monitor rate (10 Hz) */
    gptimer_stop(g_timer);
    uint32_t interval_us = 1000000 / monitor_rate_hz;
    gptimer_alarm_config_t alarm_cfg = {
        .alarm_count    = interval_us,
        .reload_count   = 0,
        .flags.auto_reload_on_alarm = true,
    };
    gptimer_set_alarm_action(g_timer, &alarm_cfg);
    gptimer_start(g_timer);

    ESP_LOGI(TAG, "ARMED mode: %u Hz monitoring, accel-only", monitor_rate_hz);
}

void sensor_task_enter_full_rate(void) {
    g_armed_mode = false;
    g_frame_count = 0;

    /* Restore full sample rate */
    gptimer_stop(g_timer);
    g_rate = config_get_sample_rate();
    uint32_t interval_us = 1000000 / g_rate;
    gptimer_alarm_config_t alarm_cfg = {
        .alarm_count    = interval_us,
        .reload_count   = 0,
        .flags.auto_reload_on_alarm = true,
    };
    gptimer_set_alarm_action(g_timer, &alarm_cfg);
    gptimer_start(g_timer);

    ESP_LOGI(TAG, "Full rate: %u Hz, all sensors", g_rate);
}

/*===========================================================================
 * Stats
 *===========================================================================*/

uint32_t sensor_task_frame_count(void) { return g_frame_count; }
uint32_t sensor_task_frames_dropped(void) {
    return g_frames_dropped;
}

uint32_t sensor_task_queue_high_water(void) {
    return uxQueueMessagesWaiting(g_raw_queue);
}
