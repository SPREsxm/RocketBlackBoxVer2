/**
 * @file timer.h
 * @brief High-precision ESP32-S3 GPTimer wrapper for 1000Hz sampling
 */

#ifndef TIMER_H
#define TIMER_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Timer callback type
 * @param arg User-supplied argument
 */
typedef void (*timer_callback_t)(void *arg);

/**
 * @brief Initialize a high-precision periodic timer
 * @param interval_us   Interval in microseconds (e.g. 1000 for 1kHz)
 * @param callback      ISR-level callback (keep it SHORT)
 * @param arg           Passed to callback
 * @return Timer handle, or NULL on failure
 */
void *timer_init(uint32_t interval_us, timer_callback_t callback, void *arg);

/**
 * @brief Start the timer
 */
bool timer_start(void *handle);

/**
 * @brief Stop the timer
 */
bool timer_stop(void *handle);

/**
 * @brief Get elapsed microseconds since timer start
 */
uint64_t timer_elapsed_us(void *handle);

/**
 * @brief Get system microsecond timestamp
 */
uint64_t timer_micros(void);

/**
 * @brief Get system millisecond timestamp
 */
static inline uint64_t timer_millis(void) {
    return timer_micros() / 1000;
}

#ifdef __cplusplus
}
#endif

#endif /* TIMER_H */
