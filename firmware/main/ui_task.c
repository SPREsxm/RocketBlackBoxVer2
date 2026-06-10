/**
 * @file ui_task.c
 * @brief OLED display + buttons + LED + buzzer task.
 *
 * Refresh rate: OLED at 5 Hz, buttons at 50 Hz.
 *
 * OLED layout (128×64 pixels, 8 pages × 128 cols):
 *
 *  BOOT screen:
 *  ┌──────────────────────────────┐
 *  │  ROCKET BLACK BOX v2        │  p0 (y=0)
 *  │  ────────────────────────   │  p1 (y=8)
 *  │  Booting...                 │  p2 (y=16)
 *  │  [spinner animation]        │  p3-p5
 *  │                             │
 *  │  Sensors: 4/4  TF: OK       │  p7 (y=56)
 *  └──────────────────────────────┘
 *
 *  IDLE screen:
 *  ┌──────────────────────────────┐
 *  │  ROCKET BB v2    ██ 3.95V  │  p0  电池图标 + 电压
 *  │  ────────────────────────   │  p1  分割线
 *  │  Status: Ready              │  p2
 *  │  Files: 12     Free: 7.2G  │  p3
 *  │                             │
 *  │  ┌─ UP ──────────────┐     │  p5  按键提示区
 *  │  │ Hold: Start REC    │     │  p6
 *  │  └────────────────────┘     │
 *  │  ┌─ DOWN ────────────┐     │  p7
 *  │  │ Hold: WiFi Mode   │     │
 *  └──────────────────────────────┘
 *
 *  RECORDING screen:
 *  ┌──────────────────────────────┐
 *  │  ● RECORDING   ██ 3.85V    │  p0  录制指示 + 电池
 *  │  ────────────────────────   │  p1
 *  │  FRAMES:  00048291         │  p2  大字帧计数
 *  │  TIME:    00:48.3          │  p3  飞行时间
 *  │  DROP:     0               │  p4  丢帧数
 *  │  SIZE:     1.32 MB         │  p5  文件大小
 *  │                             │
 *  │  ┌─ UP ──────────────┐     │  p7
 *  │  │ Press: Stop REC    │     │
 *  └──────────────────────────────┘
 *
 *  PLAYBACK screen:
 *  ┌──────────────────────────────┐
 *  │  WiFi MODE                  │  p0
 *  │  ────────────────────────   │  p1
 *  │  SSID: RocketBB-0001       │  p2
 *  │  IP:   192.168.4.1         │  p3
 *  │  Port: 8080                │  p4
 *  │  Clients: 0                │  p5
 *  │                             │
 *  │  ┌─ UP ──────────────┐     │  p7
 *  │  │ Press: Exit WiFi   │     │
 *  └──────────────────────────────┘
 *
 *  ERROR screen:
 *  ┌──────────────────────────────┐
 *  │  ⚠ SYSTEM ERROR             │  p0
 *  │  ────────────────────────   │  p1
 *  │  [error message]            │  p2-p5
 *  │                             │
 *  │  Press BACK to continue     │  p7
 *  └──────────────────────────────┘
 */

#include "ui_task.h"
#include "state_machine.h"
#include "sensor_task.h"
#include "storage_task.h"
#include "wifi_task.h"
#include "config_store.h"
#include "drivers/ssd1306.h"
#include "drivers/ws2812b.h"
#include "config.h"
#include "esp_log.h"
#include "driver/gpio.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_adc/adc_oneshot.h"
#include "esp_timer.h"
#include <stdio.h>

static const char *TAG = "ui_task";

/*===========================================================================
 * Button State
 *===========================================================================*/

typedef struct {
    int      gpio;
    bool     pressed;
    uint64_t press_time_ms;
    bool     long_sent;
} button_t;

static button_t g_btns[4];

static const int btn_gpios[4] = { BTN_UP_GPIO, BTN_DOWN_GPIO,
                                   BTN_SELECT_GPIO, BTN_BACK_GPIO };
static const system_event_t short_events[4] = {
    EVENT_BTN_UP_SHORT, EVENT_BTN_DOWN_SHORT,
    EVENT_BTN_SELECT_SHORT, EVENT_BTN_BACK_SHORT
};
static const system_event_t long_events[4] = {
    EVENT_BTN_UP_LONG, EVENT_BTN_DOWN_LONG,
    EVENT_BTN_SELECT_LONG, EVENT_BTN_BACK_LONG
};

static void buttons_init(void) {
    for (int i = 0; i < 4; i++) {
        gpio_config_t cfg = {
            .pin_bit_mask = 1ULL << btn_gpios[i],
            .mode = GPIO_MODE_INPUT,
            .pull_up_en = GPIO_PULLUP_ENABLE,
        };
        gpio_config(&cfg);
        g_btns[i].gpio = btn_gpios[i];
        g_btns[i].pressed = false;
        g_btns[i].long_sent = false;
    }
}

static void buttons_scan(void) {
    uint64_t now = esp_timer_get_time() / 1000;
    for (int i = 0; i < 4; i++) {
        bool cur = (gpio_get_level(g_btns[i].gpio) == 0); /* active low */
        if (cur && !g_btns[i].pressed) {
            g_btns[i].pressed = true;
            g_btns[i].press_time_ms = now;
            g_btns[i].long_sent = false;
        } else if (cur && !g_btns[i].long_sent &&
                   (now - g_btns[i].press_time_ms > BTN_LONG_PRESS_MS)) {
            g_btns[i].long_sent = true;
            state_machine_post(long_events[i]);
        } else if (!cur && g_btns[i].pressed) {
            if (!g_btns[i].long_sent)
                state_machine_post(short_events[i]);
            g_btns[i].pressed = false;
        }
    }
}

/*===========================================================================
 * Battery ADC
 *===========================================================================*/

static adc_oneshot_unit_handle_t g_adc = NULL;

static void battery_init(void) {
    adc_oneshot_unit_init_cfg_t init = { .unit_id = BATTERY_ADC_UNIT };
    adc_oneshot_new_unit(&init, &g_adc);
    adc_oneshot_chan_cfg_t chan = {
        .atten = BATTERY_ADC_ATTEN,
        .bitwidth = BATTERY_ADC_BITWIDTH,
    };
    adc_oneshot_config_channel(g_adc, BATTERY_ADC_CHANNEL, &chan);
}

float ui_battery_voltage(void) {
    int raw = 0;
    adc_oneshot_read(g_adc, BATTERY_ADC_CHANNEL, &raw);
    return (float)raw * 3.3f / 4095.0f / BATTERY_DIVIDER_RATIO;
}

/*===========================================================================
 * Buzzers
 *===========================================================================*/

static void buzzer_init(void) {
    gpio_config_t cfg = {
        .pin_bit_mask = 1ULL << BUZZER_GPIO,
        .mode = GPIO_MODE_OUTPUT,
    };
    gpio_config(&cfg);
    gpio_set_level(BUZZER_GPIO, 0);
}

static void buzzer_beep(int count, int duration_ms) {
    for (int i = 0; i < count; i++) {
        gpio_set_level(BUZZER_GPIO, 1);
        vTaskDelay(pdMS_TO_TICKS(duration_ms));
        gpio_set_level(BUZZER_GPIO, 0);
        if (i < count - 1) vTaskDelay(pdMS_TO_TICKS(duration_ms));
    }
}

/*===========================================================================
 * LED
 *===========================================================================*/

static void led_init(void) {
    gpio_config_t cfg = {
        .pin_bit_mask = 1ULL << LED_STATUS_GPIO,
        .mode = GPIO_MODE_OUTPUT,
    };
    gpio_config(&cfg);
    gpio_set_level(LED_STATUS_GPIO, 1); /* off (sink mode) */
}

static void led_set(bool on) {
    gpio_set_level(LED_STATUS_GPIO, on ? 0 : 1);
}

/*===========================================================================
 * OLED Screens
 *===========================================================================*/

static void draw_boot_screen(uint8_t selftest) {
    ssd1306_clear();
    ssd1306_draw_text(0, 0, "ROCKET BLACK BOX v2", false);
    ssd1306_hline(0, 9, 128, true);
    ssd1306_draw_text(0, 16, "Booting...", false);

    int sensors = ((selftest & 0x0F) == 0x0F) ? 4 :
                  ((selftest>>0)&1) + ((selftest>>1)&1) +
                  ((selftest>>2)&1) + ((selftest>>3)&1);
    char buf[32];
    snprintf(buf, sizeof(buf), "Sensors: %d/4  TF: %s",
             sensors, (selftest & SELFTEST_TF_OK) ? "OK" : "FAIL");
    ssd1306_draw_text(0, 48, buf, false);
    ssd1306_flush();
}

static void draw_idle_screen(int file_count, float batt_v, uint16_t rate) {
    ssd1306_clear();
    char buf[32];

    /* Line 0: title + battery */
    snprintf(buf, sizeof(buf), "ROCKET BB v2  %3.2fV", batt_v);
    ssd1306_draw_text(0, 0, buf, false);
    ssd1306_hline(0, 9, 128, true);

    /* Line 2: status + trigger mode + rate */
    const char *trig = config_get_trigger_mode() == TRIGGER_AUTO ? "AUTO" : "MAN";
    snprintf(buf, sizeof(buf), "Ready %s %uHz", trig, rate);
    ssd1306_draw_text(0, 16, buf, false);

    /* Line 3: altitude reference */
    if (config_has_alt_ref()) {
        float alt_ref_hpa = config_get_alt_ref();
        float alt_ref_m = 44330.0f * (1.0f - powf(alt_ref_hpa / 1013.25f, 0.1903f));
        snprintf(buf, sizeof(buf), "Ref:%.0fm  Files:%2d", alt_ref_m, file_count);
    } else {
        snprintf(buf, sizeof(buf), "REF NOT SET  Files:%2d", file_count);
    }
    ssd1306_draw_text(0, 24, buf, false);

    /* Line 3: storage info */
    uint64_t free_bytes = storage_task_free_space();
    snprintf(buf, sizeof(buf), "Files:%2d Free:%4.1fG",
             file_count, free_bytes / (1024.0 * 1024.0 * 1024.0));
    ssd1306_draw_text(0, 24, buf, false);

    /* Button hints */
    ssd1306_draw_text(0, 36, "SEL:Rate  Hold:Mode", false);
    ssd1306_draw_text(0, 44, "BACK:Set Alt Ref", false);
    ssd1306_draw_text(0, 52, "UP:ARM  DN:WiFi", false);

    ssd1306_flush();
}

static void draw_recording_screen(uint32_t frames, uint32_t elapsed_s,
                                   uint32_t dropped, float batt_v) {
    ssd1306_clear();
    char buf[32];

    /* Inverted top bar */
    ssd1306_fill_rect(0, 0, 128, 10, true);
    snprintf(buf, sizeof(buf), " REC  %3.2fV", batt_v);
    ssd1306_draw_text(0, 1, buf, true);  /* white text on black bg */
    ssd1306_hline(0, 11, 128, true);

    /* Frame count (large) */
    snprintf(buf, sizeof(buf), "%08lu", frames);
    ssd1306_draw_text(0, 16, buf, false);

    /* Elapsed time */
    snprintf(buf, sizeof(buf), "T: %02lu:%02lu.%01lu",
             elapsed_s / 60, elapsed_s % 60, (elapsed_s * 10) % 10);
    ssd1306_draw_text(0, 26, buf, false);

    /* Drops + size */
    uint32_t bytes = frames * RBF_FRAME_SIZE;
    snprintf(buf, sizeof(buf), "Drop: %lu  %lu KB", dropped, bytes / 1024);
    ssd1306_draw_text(0, 36, buf, false);

    /* Stop hint */
    ssd1306_draw_text(0, 52, "Hold UP 10s: Stop", false);

    ssd1306_flush();
}

static void draw_playback_screen(int clients) {
    ssd1306_clear();

    ssd1306_draw_text(0, 0, "WiFi MODE", false);
    ssd1306_hline(0, 9, 128, true);

    ssd1306_draw_text(0, 16, "SSID: RocketBB-0001", false);
    ssd1306_draw_text(0, 24, "IP:   192.168.4.1", false);
    ssd1306_draw_text(0, 32, "Port: 8080", false);

    char buf[32];
    snprintf(buf, sizeof(buf), "Clients: %d", clients);
    ssd1306_draw_text(0, 40, buf, false);

    ssd1306_draw_text(0, 52, "Press UP: Exit WiFi", false);

    ssd1306_flush();
}

static void draw_error_screen(const char *msg) {
    ssd1306_clear();
    ssd1306_fill_rect(0, 0, 128, 10, true);
    ssd1306_draw_text(0, 1, "SYSTEM ERROR", true);
    ssd1306_hline(0, 11, 128, true);

    ssd1306_draw_text(0, 20, msg, false);
    ssd1306_draw_text(0, 52, "Press BACK to retry", false);

    ssd1306_flush();
}

static void draw_armed_screen(float batt_v, uint16_t rate_hz,
                                trigger_mode_t trig_mode) {
    ssd1306_clear();
    char buf[32];

    /* Title bar */
    ssd1306_fill_rect(0, 0, 128, 10, true);
    snprintf(buf, sizeof(buf), " ARMED  %3.2fV", batt_v);
    ssd1306_draw_text(0, 1, buf, true);
    ssd1306_hline(0, 11, 128, true);

    snprintf(buf, sizeof(buf), "Mode: %s @ %uHz",
             trig_mode == TRIGGER_AUTO ? "AUTO" : "MANUAL", rate_hz);
    ssd1306_draw_text(0, 16, buf, false);

    if (trig_mode == TRIGGER_AUTO) {
        ssd1306_draw_text(0, 26, "Waiting for launch...", false);
        ssd1306_draw_text(0, 36, "Trigger: >2g x0.5s", false);
    } else {
        ssd1306_draw_text(0, 26, "Manual trigger mode", false);
        ssd1306_draw_text(0, 36, "Hold UP to start", false);
    }

    ssd1306_draw_text(0, 52, "UP: Cancel ARM", false);

    ssd1306_flush();
}

/**
 * @brief Draw a transient notification overlay on the current screen.
 * Called immediately when a major state change occurs.
 */
static void show_notification(const char *line1, const char *line2) {
    /* We just draw it once — the next OLED refresh will show the new screen.
     * But we want it visible long enough to read, so we block briefly. */
    ssd1306_draw_text(0, 32, line1, false);
    ssd1306_draw_text(0, 44, line2, false);
    ssd1306_flush();
}

/*===========================================================================
 * Init
 *===========================================================================*/

bool ui_task_init(void) {
    buttons_init();
    battery_init();
    led_init();
    buzzer_init();
    ws2812b_init(WS2812B_GPIO);
    ws2812b_show_state(0);  /* Blue = booting */

    if (!ssd1306_init(I2C_PORT, I2C_SDA_GPIO, I2C_SCL_GPIO, SSD1306_ADDR)) {
        ESP_LOGE(TAG, "OLED init failed");
        return false;
    }
    return true;
}

/*===========================================================================
 * UI Task
 *===========================================================================*/

void ui_task_func(void *arg) {
    ESP_LOGI(TAG, "Running on core %d", xPortGetCoreID());

    uint32_t last_oled = 0, last_btn = 0;
    system_state_t prev_state = STATE_BOOT;
    static int file_count = 0;

    /* Scan files once at boot */
    char filelist[1024];
    file_count = storage_task_list_files(filelist, sizeof(filelist));

    while (1) {
        uint32_t now = esp_timer_get_time() / 1000;

        /* Buttons at 50 Hz */
        if (now - last_btn >= BTN_SCAN_MS) {
            buttons_scan();
            last_btn = now;
        }

        /* UP hold 10s during RECORDING → force stop (anti-vibration safety) */
        {
            static bool up10_held = false;
            static uint64_t up10_start = 0;
            bool up_now = (gpio_get_level(BTN_UP_GPIO) == 0);
            system_state_t st = state_machine_get();

            if (up_now && !up10_held && st == STATE_RECORDING) {
                up10_held = true;
                up10_start = now;
            } else if (up_now && up10_held && st == STATE_RECORDING) {
                if (now - up10_start >= 10000) {
                    state_machine_post(EVENT_FORCE_EXIT);
                    ESP_LOGI(TAG, "REC stop (10s UP hold)");
                    up10_held = false;
                }
            } else if (!up_now) {
                up10_held = false;
            }
        }

        /* BACK in IDLE → capture altitude reference */
        {
            static bool back_was = false;
            bool back_now = (gpio_get_level(BTN_BACK_GPIO) == 0);
            if (!back_was && back_now && state_is_idle()) {
                extern void ms5611_set_sea_level_hpa(float);
                extern float ms5611_read_temp_c(void);
                ms5611_data_t baro;
                extern bool ms5611_read_data(ms5611_data_t *data);
                if (ms5611_read_data(&baro)) {
                    config_set_alt_ref(baro.pressure_hpa);
                    ESP_LOGI(TAG, "Alt ref set: %.1f hPa (%.0f m)",
                             baro.pressure_hpa, baro.altitude_m);
                }
            }
            back_was = back_now;
        }

        /* SELECT in IDLE: short = rate, long = trigger mode */
        {
            static bool sel_pressed = false;
            static uint64_t sel_press_start = 0;
            bool sel_now = (gpio_get_level(BTN_SELECT_GPIO) == 0);

            if (sel_now && !sel_pressed) {
                sel_pressed = true;
                sel_press_start = now;
            } else if (!sel_now && sel_pressed) {
                uint64_t held = now - sel_press_start;
                if (state_is_idle()) {
                    if (held >= BTN_LONG_PRESS_MS) {
                        /* Long press → toggle trigger mode */
                        trigger_mode_t cur = config_get_trigger_mode();
                        trigger_mode_t next = (cur == TRIGGER_AUTO) ?
                            TRIGGER_MANUAL : TRIGGER_AUTO;
                        config_set_trigger_mode(next);
                        ESP_LOGI(TAG, "Trigger mode: %s",
                                 next == TRIGGER_AUTO ? "AUTO" : "MANUAL");
                    } else if (held >= BTN_DEBOUNCE_MS) {
                        /* Short press → cycle rate */
                        uint16_t new_rate = config_cycle_sample_rate();
                        sensor_task_set_rate(new_rate);
                        ESP_LOGI(TAG, "Rate: %u Hz", new_rate);
                    }
                }
                sel_pressed = false;
            }
        }

        /* OLED at 5 Hz */
        if (now - last_oled >= OLED_REFRESH_MS) {
            system_state_t st = state_machine_get();
            float batt = ui_battery_voltage();

            switch (st) {
            case STATE_BOOT:
            case STATE_SELF_TEST:
                draw_boot_screen(0x1F);
                led_set((now / 250) % 2);
                ws2812b_show_state(0);  /* Blue */
                break;

            case STATE_IDLE:
                draw_idle_screen(file_count, batt, sensor_task_get_rate());
                led_set(false);
                ws2812b_show_state(1);  /* Green */
                break;

            case STATE_ARMED:
                draw_armed_screen(batt, sensor_task_get_rate(),
                                  config_get_trigger_mode());
                led_set((now / 1000) % 2);
                ws2812b_show_state(2);  /* Yellow */
                break;

            case STATE_RECORDING: {
                uint32_t frames = sensor_task_frame_count();
                uint32_t elapsed = frames / SAMPLE_RATE_HZ;
                uint32_t dropped = sensor_task_frames_dropped();
                draw_recording_screen(frames, elapsed, dropped, batt);
                led_set(true);
                break;
            }

            case STATE_PLAYBACK:
                draw_playback_screen(wifi_task_client_count());
                led_set((now / 500) % 2);
                ws2812b_show_state(4);  /* Cyan */
                break;

            case STATE_ERROR:
                draw_error_screen("Check hardware");
                led_set((now / 200) % 2);
                ws2812b_show_state(5);  /* Purple */
                break;

            default: break;
            }

            /* State change side-effects in UI */
            if (st != prev_state) {
                switch (st) {
                case STATE_ARMED:
                    show_notification("SYSTEM ARMED",
                        config_get_trigger_mode() == TRIGGER_AUTO ?
                        "Waiting for launch..." : "Hold UP to record");
                    buzzer_beep(2, 100); break;
                case STATE_RECORDING:
                    show_notification("RECORDING STARTED",
                        prev_state == STATE_ARMED ? "Launch detected!" :
                        "Manual start");
                    buzzer_beep(3, 80); break;
                case STATE_IDLE:
                    if (prev_state == STATE_RECORDING)
                        show_notification("RECORDING STOPPED",
                            config_get_trigger_mode() == TRIGGER_AUTO ?
                            "Landing detected" : "Manual stop");
                    else if (prev_state == STATE_ARMED)
                        show_notification("ARMED CANCELLED", "");
                    break;
                case STATE_PLAYBACK:
                    buzzer_beep(1, 200); break;
                case STATE_ERROR:
                    show_notification("ERROR", "Check hardware");
                    buzzer_beep(5, 50); break;
                default: break;
                }
                prev_state = st;
            }

            last_oled = now;
        }

        vTaskDelay(pdMS_TO_TICKS(10));
    }
}
