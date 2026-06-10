/**
 * @file state_machine.c
 * @brief Event-driven state machine.
 *
 * States:  BOOT → SELF_TEST → IDLE ⇄ RECORDING
 *                               IDLE ⇄ PLAYBACK
 *                               Any   → ERROR → IDLE
 */

#include "state_machine.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "esp_timer.h"

static const char *TAG = "state_machine";

static system_state_t g_state = STATE_BOOT;
static uint64_t g_entered_at_ms = 0;
static QueueHandle_t g_event_queue = NULL;

static const char *state_names[STATE_COUNT] = {
    [STATE_BOOT]       = "BOOT",
    [STATE_SELF_TEST]  = "SELF_TEST",
    [STATE_IDLE]       = "IDLE",
    [STATE_ARMED]      = "ARMED",
    [STATE_RECORDING]  = "REC",
    [STATE_PLAYBACK]   = "WiFi",
    [STATE_ERROR]      = "ERROR",
};

/*===========================================================================
 * Transition Table
 *===========================================================================*/

typedef struct { system_state_t from; system_event_t ev; system_state_t to; } trans_t;

static const trans_t trans[] = {
    /* Boot sequence */
    { STATE_BOOT,       EVENT_SELF_TEST_DONE,  STATE_IDLE      },
    { STATE_SELF_TEST,  EVENT_SELF_TEST_DONE,  STATE_IDLE      },
    { STATE_SELF_TEST,  EVENT_SELF_TEST_FAIL,  STATE_ERROR     },

    /* Manual recording — stop requires 10s hold (anti-vibration) */
    { STATE_IDLE,       EVENT_BTN_UP_LONG,     STATE_RECORDING },
    { STATE_RECORDING,  EVENT_FORCE_EXIT,      STATE_IDLE      },

    /* Auto-trigger: ARMED flow */
    { STATE_IDLE,       EVENT_BTN_UP_SHORT,    STATE_ARMED     },
    { STATE_ARMED,      EVENT_BTN_UP_SHORT,    STATE_IDLE      },
    { STATE_ARMED,      EVENT_LAUNCH_DETECTED, STATE_RECORDING },

    /* Auto-stop */
    { STATE_RECORDING,  EVENT_LANDING_DETECTED,STATE_IDLE      },
    { STATE_RECORDING,  EVENT_TF_FULL,         STATE_IDLE      },
    { STATE_RECORDING,  EVENT_TF_ERROR,        STATE_ERROR     },
    { STATE_RECORDING,  EVENT_BATTERY_LOW,     STATE_IDLE      },

    /* Playback (WiFi) */
    { STATE_IDLE,       EVENT_BTN_DOWN_LONG,   STATE_PLAYBACK  },
    { STATE_PLAYBACK,   EVENT_BTN_UP_SHORT,    STATE_IDLE      },

    /* Force exit (5s BACK from any recording/armed/playback state) */
    { STATE_ARMED,      EVENT_FORCE_EXIT,      STATE_IDLE      },
    { STATE_RECORDING,  EVENT_FORCE_EXIT,      STATE_IDLE      },
    { STATE_PLAYBACK,   EVENT_FORCE_EXIT,      STATE_IDLE      },

    /* Error recovery */
    { STATE_IDLE,       EVENT_TF_ERROR,        STATE_ERROR     },
    { STATE_IDLE,       EVENT_BATTERY_CRITICAL,STATE_ERROR     },
    { STATE_ERROR,      EVENT_ERROR_CLEAR,     STATE_IDLE      },
};

#define N_TRANS (sizeof(trans) / sizeof(trans[0]))

/*===========================================================================
 * API
 *===========================================================================*/

void state_machine_init(void) {
    g_event_queue = xQueueCreate(EVENT_QUEUE_DEPTH, sizeof(system_event_t));
    g_state = STATE_BOOT;
    g_entered_at_ms = esp_timer_get_time() / 1000;
}

system_state_t state_machine_get(void) { return g_state; }

const char *state_machine_name(system_state_t s) {
    return (s < STATE_COUNT) ? state_names[s] : "?";
}

uint64_t state_machine_entered_at_ms(void) { return g_entered_at_ms; }

void state_machine_force(system_state_t s) {
    g_state = s;
    g_entered_at_ms = esp_timer_get_time() / 1000;
}

void state_machine_post(system_event_t e) {
    if (!g_event_queue) return;
    BaseType_t woken = pdFALSE;
    xQueueSendFromISR(g_event_queue, &e, &woken);
    if (woken) portYIELD_FROM_ISR();
}

/*===========================================================================
 * State Machine Task
 *===========================================================================*/

void state_machine_task(void *arg) {
    ESP_LOGI(TAG, "Started");
    while (1) {
        system_event_t e;
        if (xQueueReceive(g_event_queue, &e, pdMS_TO_TICKS(100)) != pdTRUE)
            continue;

        bool found = false;
        for (size_t i = 0; i < N_TRANS; i++) {
            if (trans[i].from == g_state && trans[i].ev == e) {
                system_state_t old = g_state;
                g_state = trans[i].to;
                g_entered_at_ms = esp_timer_get_time() / 1000;
                ESP_LOGI(TAG, "%s + %d → %s",
                         state_names[old], e, state_names[g_state]);
                found = true;
                break;
            }
        }
        if (!found)
            ESP_LOGW(TAG, "No transition: %s + %d", state_names[g_state], e);
    }
}
