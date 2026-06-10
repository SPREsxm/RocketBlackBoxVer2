/**
 * @file config_store.c
 * @brief NVS-backed configuration storage.
 *
 * Uses ESP-IDF NVS (Non-Volatile Storage) library.
 * Keys stored in "rocketbb" namespace.
 */

#include "config_store.h"
#include "nvs_flash.h"
#include "nvs.h"
#include "esp_log.h"
#include <string.h>

static const char *TAG = "config_store";
static const char *NVS_NS = "rocketbb";

#define KEY_SAMPLE_RATE  "sample_rate"
#define KEY_FLIGHT_NUM   "flight_num"
#define KEY_TRIGGER_MODE "trig_mode"

static uint16_t g_rate = DEFAULT_RATE;
static uint32_t g_flight_num = 0;
static trigger_mode_t g_trigger = TRIGGER_MANUAL;

/* Rate table for cycling */
static const uint16_t rate_table[RATE_COUNT] = {
    RATE_500HZ, RATE_1000HZ, RATE_2000HZ
};

bool config_store_init(void) {
    nvs_handle_t handle;
    esp_err_t err = nvs_open(NVS_NS, NVS_READWRITE, &handle);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "NVS open failed, using defaults");
        return false;
    }

    /* Read sample rate */
    uint16_t rate = 0;
    err = nvs_get_u16(handle, KEY_SAMPLE_RATE, &rate);
    if (err == ESP_OK && (rate == 500 || rate == 1000 || rate == 2000)) {
        g_rate = rate;
    } else {
        g_rate = DEFAULT_RATE;
        nvs_set_u16(handle, KEY_SAMPLE_RATE, g_rate);
        nvs_commit(handle);
    }

    /* Read flight number */
    uint32_t fn = 0;
    err = nvs_get_u32(handle, KEY_FLIGHT_NUM, &fn);
    g_flight_num = (err == ESP_OK) ? fn : 0;

    /* Read trigger mode */
    uint8_t tm = TRIGGER_MANUAL;
    err = nvs_get_u8(handle, KEY_TRIGGER_MODE, &tm);
    g_trigger = (err == ESP_OK && tm <= TRIGGER_AUTO) ? (trigger_mode_t)tm : TRIGGER_MANUAL;

    /* Read altitude reference */
    uint32_t alt_raw = 0;
    err = nvs_get_u32(handle, "alt_ref", &alt_raw);
    if (err == ESP_OK) g_alt_ref_hpa = *(float *)&alt_raw;

    nvs_close(handle);

    ESP_LOGI(TAG, "Loaded: rate=%uHz, flight=#%lu, trigger=%s",
             g_rate, g_flight_num,
             g_trigger == TRIGGER_AUTO ? "AUTO" : "MANUAL");
    return true;
}

uint16_t config_get_sample_rate(void) {
    return g_rate;
}

bool config_set_sample_rate(uint16_t rate_hz) {
    if (rate_hz != 500 && rate_hz != 1000 && rate_hz != 2000) {
        ESP_LOGW(TAG, "Invalid rate %u Hz (valid: 500,1000,2000)", rate_hz);
        return false;
    }

    nvs_handle_t handle;
    esp_err_t err = nvs_open(NVS_NS, NVS_READWRITE, &handle);
    if (err != ESP_OK) return false;

    g_rate = rate_hz;
    nvs_set_u16(handle, KEY_SAMPLE_RATE, g_rate);
    nvs_commit(handle);
    nvs_close(handle);

    ESP_LOGI(TAG, "Sample rate set to %u Hz", g_rate);
    return true;
}

uint16_t config_cycle_sample_rate(void) {
    /* Find current index and advance */
    for (int i = 0; i < RATE_COUNT; i++) {
        if (rate_table[i] == g_rate) {
            uint16_t next = rate_table[(i + 1) % RATE_COUNT];
            config_set_sample_rate(next);
            return next;
        }
    }
    /* Fallback */
    config_set_sample_rate(RATE_1000HZ);
    return RATE_1000HZ;
}

const char *config_rate_label(uint16_t rate_hz) {
    switch (rate_hz) {
        case RATE_500HZ:  return "500Hz";
        case RATE_1000HZ: return "1000Hz";
        case RATE_2000HZ: return "2000Hz";
        default: return "?Hz";
    }
}

/*===========================================================================
 * Trigger Mode
 *===========================================================================*/

trigger_mode_t config_get_trigger_mode(void) { return g_trigger; }

bool config_set_trigger_mode(trigger_mode_t mode) {
    if (mode > TRIGGER_AUTO) return false;
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READWRITE, &h) != ESP_OK) return false;
    g_trigger = mode;
    nvs_set_u8(h, KEY_TRIGGER_MODE, (uint8_t)mode);
    nvs_commit(h);
    nvs_close(h);
    ESP_LOGI(TAG, "Trigger mode: %s",
             mode == TRIGGER_AUTO ? "AUTO" : "MANUAL");
    return true;
}

const char *config_trigger_mode_label(trigger_mode_t mode) {
    return mode == TRIGGER_AUTO ? "AUTO" : "MANUAL";
}

/*===========================================================================
 * Flight Number
 *===========================================================================*/

uint32_t config_get_flight_number(void) { return g_flight_num; }

/*===========================================================================
 * Altitude Reference
 *===========================================================================*/

static float g_alt_ref_hpa = 0;

bool config_set_alt_ref(float pressure_hpa) {
    g_alt_ref_hpa = pressure_hpa;
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READWRITE, &h) != ESP_OK) return false;
    nvs_set_u32(h, "alt_ref", *(uint32_t *)&pressure_hpa);
    nvs_commit(h);
    nvs_close(h);
    ms5611_set_sea_level_hpa(pressure_hpa);
    ESP_LOGI(TAG, "Alt ref: %.1f hPa", pressure_hpa);
    return true;
}

float config_get_alt_ref(void) { return g_alt_ref_hpa; }
bool config_has_alt_ref(void) { return g_alt_ref_hpa > 1.0f; }

uint32_t config_increment_flight(void) {
    g_flight_num++;
    nvs_handle_t h;
    if (nvs_open(NVS_NS, NVS_READWRITE, &h) == ESP_OK) {
        nvs_set_u32(h, KEY_FLIGHT_NUM, g_flight_num);
        nvs_commit(h);
        nvs_close(h);
    }
    ESP_LOGI(TAG, "Flight #%lu", g_flight_num);
    return g_flight_num;
}
