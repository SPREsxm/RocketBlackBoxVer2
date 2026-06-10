/**
 * @file timer.c
 * @brief High-precision ESP32-S3 GPTimer wrapper implementation
 */

#include "timer.h"
#include "esp_timer.h"
#include "driver/gptimer.h"
#include "esp_log.h"
#include <stdlib.h>

static const char *TAG = "timer";

/* Wrapper struct to hold timer + callback */
typedef struct {
    gptimer_handle_t   handle;
    timer_callback_t   callback;
    void              *user_arg;
    uint64_t           start_time_us;
    volatile bool      running;
} timer_instance_t;

/*===========================================================================
 * ISR Bridge
 *===========================================================================*/

static bool IRAM_ATTR timer_isr_bridge(gptimer_handle_t timer,
                                        const gptimer_alarm_event_data_t *edata,
                                        void *user_ctx) {
    timer_instance_t *inst = (timer_instance_t *)user_ctx;
    if (inst && inst->callback) {
        inst->callback(inst->user_arg);
    }
    return pdFALSE;  /* No yield from this ISR */
}

/*===========================================================================
 * API Implementation
 *===========================================================================*/

void *timer_init(uint32_t interval_us, timer_callback_t callback, void *arg) {
    timer_instance_t *inst = calloc(1, sizeof(timer_instance_t));
    if (!inst) {
        ESP_LOGE(TAG, "Failed to allocate timer instance");
        return NULL;
    }

    inst->callback  = callback;
    inst->user_arg  = arg;
    inst->running   = false;

    gptimer_config_t timer_cfg = {
        .clk_src       = GPTIMER_CLK_SRC_DEFAULT,
        .direction     = GPTIMER_COUNT_UP,
        .resolution_hz = 1000000,  /* 1 us resolution */
    };

    esp_err_t ret = gptimer_new_timer(&timer_cfg, &inst->handle);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to create timer: %s", esp_err_to_name(ret));
        free(inst);
        return NULL;
    }

    /* Set alarm */
    gptimer_alarm_config_t alarm_cfg = {
        .alarm_count  = interval_us,
        .reload_count = 0,
        .flags.auto_reload_on_alarm = true,
    };
    gptimer_set_alarm_action(inst->handle, &alarm_cfg);

    /* Register ISR */
    gptimer_event_callbacks_t cbs = {
        .on_alarm = timer_isr_bridge,
    };
    gptimer_register_event_callbacks(inst->handle, &cbs, inst);

    gptimer_enable(inst->handle);

    ESP_LOGD(TAG, "Timer created: interval=%lu us", interval_us);
    return inst;
}

bool timer_start(void *handle) {
    timer_instance_t *inst = (timer_instance_t *)handle;
    if (!inst) return false;

    inst->start_time_us = esp_timer_get_time();
    inst->running = true;

    esp_err_t ret = gptimer_start(inst->handle);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Timer start failed: %s", esp_err_to_name(ret));
        return false;
    }
    return true;
}

bool timer_stop(void *handle) {
    timer_instance_t *inst = (timer_instance_t *)handle;
    if (!inst) return false;

    inst->running = false;
    gptimer_stop(inst->handle);
    return true;
}

uint64_t timer_elapsed_us(void *handle) {
    timer_instance_t *inst = (timer_instance_t *)handle;
    if (!inst || !inst->running) return 0;
    return esp_timer_get_time() - inst->start_time_us;
}

uint64_t timer_micros(void) {
    return esp_timer_get_time();
}
