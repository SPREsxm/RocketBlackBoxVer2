/**
 * @file main.c
 * @brief Rocket Black Box v2 — System Entry Point
 *
 * Boot sequence:
 *   1. NVS init
 *   2. SPI/I2C bus init
 *   3. Sensor self-test (probe all chips)
 *   4. TF card mount
 *   5. OLED init + display results
 *   6. Create FreeRTOS tasks
 *   7. State: SELF_TEST → IDLE
 *
 * ESP32-S3, ESP-IDF v5.x, FreeRTOS dual-core.
 */

#include "config.h"
#include "config_store.h"
#include "data_packet.h"
#include "state_machine.h"
#include "sensor_task.h"
#include "storage_task.h"
#include "wifi_task.h"
#include "ui_task.h"
#include "drivers/kx134.h"
#include "drivers/icm42688.h"
#include "drivers/mmc5983.h"
#include "drivers/ms5611.h"
#include "drivers/ssd1306.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_task_wdt.h"
#include "driver/spi_common.h"
#include "nvs_flash.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"

static const char *TAG = "main";

/*===========================================================================
 * Global Queues
 *===========================================================================*/

QueueHandle_t g_storage_queue = NULL;

/*===========================================================================
 * Bus Initialization
 *===========================================================================*/

static bool spi_sensor_bus_init(void) {
    spi_bus_config_t cfg = {
        .mosi_io_num     = SENSOR_SPI_MOSI,
        .miso_io_num     = SENSOR_SPI_MISO,
        .sclk_io_num     = SENSOR_SPI_SCLK,
        .quadwp_io_num   = -1,
        .quadhd_io_num   = -1,
        .max_transfer_sz = 128,
    };
    esp_err_t ret = spi_bus_initialize(SENSOR_SPI_HOST, &cfg, SPI_DMA_CH_AUTO);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "SPI2 bus init failed: %s", esp_err_to_name(ret));
        return false;
    }
    return true;
}

/*===========================================================================
 * Sensor Self-Test
 *===========================================================================*/

static uint8_t run_self_test(void) {
    uint8_t result = 0;

    ESP_LOGI(TAG, "=== Sensor Self-Test ===");

    /* KX134-1211 (±64g accelerometer) */
    kx134_config_t kx134_cfg = {
        .spi_host = KX134_SPI_HOST, .cs_gpio = KX134_CS_GPIO,
        .range = KX134_RANGE_64G, .odr = KX134_ODR_1600HZ,
        .resolution = KX134_RES_HIGH, .averaging = KX134_AVG_NO,
    };
    if (kx134_init(&kx134_cfg) && kx134_probe()) {
        result |= SELFTEST_KX134_OK;
        ESP_LOGI(TAG, "  KX134-1211  : OK");
    } else {
        ESP_LOGE(TAG, "  KX134-1211  : FAIL");
    }

    /* ICM-42688-P (gyroscope) */
    icm_config_t icm_cfg = {
        .spi_host = ICM_SPI_HOST, .cs_gpio = ICM_CS_GPIO,
        .accel_fs = 0, .gyro_fs = ICM_GYRO_FS, .odr = ICM_ODR_1000HZ,
    };
    if (icm_init(&icm_cfg) && icm_probe()) {
        result |= SELFTEST_ICM_OK;
        ESP_LOGI(TAG, "  ICM-42688-P : OK");
    } else {
        ESP_LOGE(TAG, "  ICM-42688-P : FAIL");
    }

    /* MMC5983MA (magnetometer) */
    mmc_config_t mmc_cfg = {
        .spi_host = MMC_SPI_HOST, .cs_gpio = MMC_CS_GPIO,
        .bandwidth = MMC_BW_800HZ,
    };
    if (mmc_init(&mmc_cfg) && mmc_probe()) {
        result |= SELFTEST_MMC_OK;
        ESP_LOGI(TAG, "  MMC5983MA   : OK");
    } else {
        ESP_LOGE(TAG, "  MMC5983MA   : FAIL");
    }

    /* MS5611 (barometer, I2C) */
    ms5611_config_t ms5611_cfg = {
        .i2c_port = I2C_PORT, .i2c_addr = 0x76,
        .sda_gpio = I2C_SDA_GPIO, .scl_gpio = I2C_SCL_GPIO,
        .pressure_osr = MS5611_OSR_1024, .temp_osr = MS5611_OSR_1024,
    };
    if (ms5611_init(&ms5611_cfg) && ms5611_probe()) {
        result |= SELFTEST_MS5611_OK;
        ESP_LOGI(TAG, "  MS5611      : OK");
    } else {
        ESP_LOGE(TAG, "  MS5611      : FAIL");
    }

    ESP_LOGI(TAG, "Self-test result: 0x%02X %s",
             result, (result == SELFTEST_ALL_OK) ? "ALL OK" : "PARTIAL");
    return result;
}

/*===========================================================================
 * State Change Handler
 *
 * Called by state_monitor when a transition is detected.
 * Does the actual hardware work (start recording, open file, start WiFi).
 *===========================================================================*/

extern void sensor_task_start_recording(void);
extern void sensor_task_stop_recording(void);
extern bool storage_task_open_flight(char *name);
extern void storage_task_close_flight(void);

static void on_state_changed(system_state_t old, system_state_t new) {
    ESP_LOGI(TAG, "State: %s → %s",
             state_machine_name(old), state_machine_name(new));

    switch (new) {
    case STATE_ARMED:
        sensor_task_enter_armed(10);  /* 10 Hz monitoring */
        ESP_LOGI(TAG, "Armed — 10Hz accel-only monitoring");
        break;

    case STATE_RECORDING:
        /* If coming from ARMED: switch to full rate first, then open file */
        if (old == STATE_ARMED) {
            sensor_task_enter_full_rate();
        }
        {
            char filename[TF_FILENAME_MAX];
            if (storage_task_open_flight(filename)) {
                config_increment_flight();
                ESP_LOGI(TAG, "Flight #%lu: %s",
                         config_get_flight_number(), filename);
                sensor_task_start_recording();
            } else {
                ESP_LOGE(TAG, "Cannot create flight file");
                state_machine_post(EVENT_TF_ERROR);
            }
        }
        break;
    case STATE_IDLE:
        if (old == STATE_RECORDING) {
            sensor_task_stop_recording();
            storage_task_close_flight();
        }
        if (old == STATE_PLAYBACK) wifi_task_stop();
        break;
    case STATE_PLAYBACK:
        wifi_task_init();
        break;
    case STATE_ERROR:
        if (old == STATE_RECORDING) {
            sensor_task_stop_recording();
            storage_task_close_flight();
        }
        break;
    default: break;
    }
}

/*===========================================================================
 * State Monitor Task (10 Hz)
 *===========================================================================*/

static void state_monitor_task(void *arg) {
    system_state_t prev = STATE_BOOT;
    while (1) {
        system_state_t cur = state_machine_get();
        if (cur != prev) { on_state_changed(prev, cur); prev = cur; }

        float batt = ui_battery_voltage();
        if (batt < BATTERY_CRITICAL && cur != STATE_ERROR)
            state_machine_post(EVENT_BATTERY_CRITICAL);
        else if (batt < BATTERY_LOW_THRESHOLD && cur == STATE_RECORDING)
            state_machine_post(EVENT_BATTERY_LOW);

        vTaskDelay(pdMS_TO_TICKS(100));
    }
}

/*===========================================================================
 * Application Entry
 *===========================================================================*/

void app_main(void) {
    ESP_LOGI(TAG, "══════════════════════════════");
    ESP_LOGI(TAG, " Rocket Black Box v%s", DEVICE_VERSION);
    ESP_LOGI(TAG, " ESP32-S3 @ 240 MHz");
    ESP_LOGI(TAG, " Sensors: KX134+ICM+MMC+MS5611");
    ESP_LOGI(TAG, " Sample: %d Hz", SAMPLE_RATE_HZ);
    ESP_LOGI(TAG, "══════════════════════════════");

    /* --- Phase 1: Platform init --- */
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES) { nvs_flash_erase(); nvs_flash_init(); }
    config_store_init();

    if (!spi_sensor_bus_init()) { ESP_LOGE(TAG, "HALT: SPI bus"); return; }

    esp_netif_init();
    esp_event_loop_create_default();

    /* --- Phase 2: Self-test --- */
    state_machine_init();
    state_machine_force(STATE_SELF_TEST);

    uint8_t selftest = run_self_test();

    /* --- Phase 3: TF card --- */
    uint8_t tf_ok = storage_task_init() ? SELFTEST_TF_OK : 0;
    selftest |= tf_ok;

    /* --- Phase 4: UI init --- */
    ui_task_init();

    /* --- Phase 5: Create queues --- */
    g_storage_queue = xQueueCreate(STORAGE_QUEUE_DEPTH, RBF_FRAME_SIZE);

    /* --- Phase 6: Launch tasks --- */
    xTaskCreatePinnedToCore(sensor_task_func, "sensor",
                            TASK_STACK_SENSOR, NULL, TASK_PRIO_SENSOR, NULL, 0);
    xTaskCreatePinnedToCore(storage_task_func, "storage",
                            TASK_STACK_STORAGE, NULL, TASK_PRIO_STORAGE, NULL, 1);
    xTaskCreatePinnedToCore(wifi_task_func, "wifi",
                            TASK_STACK_WIFI, NULL, TASK_PRIO_WIFI, NULL, 1);
    xTaskCreatePinnedToCore(ui_task_func, "ui",
                            TASK_STACK_UI, NULL, TASK_PRIO_UI, NULL, 1);
    xTaskCreatePinnedToCore(state_monitor_task, "monitor",
                            TASK_STACK_MONITOR, NULL, TASK_PRIO_MONITOR, NULL, 1);

    /* --- Phase 7: Boot complete --- */
    if (selftest == SELFTEST_ALL_OK) {
        state_machine_post(EVENT_SELF_TEST_DONE);
    } else {
        ESP_LOGW(TAG, "Self-test partial: 0x%02X", selftest);
        state_machine_post(EVENT_SELF_TEST_DONE); /* Proceed with warnings */
    }

    ESP_LOGI(TAG, "System ready. State=%s",
             state_machine_name(state_machine_get()));

    /* Feed watchdog from app_main */
    esp_task_wdt_add(NULL);
    while (1) {
        esp_task_wdt_reset();
        vTaskDelay(pdMS_TO_TICKS(HEARTBEAT_MS));
    }
}
