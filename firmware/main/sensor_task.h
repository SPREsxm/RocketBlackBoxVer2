/**
 * @file sensor_task.h
 * @brief 1000Hz sensor sampling task (Core 0, highest priority)
 */

#ifndef SENSOR_TASK_H
#define SENSOR_TASK_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

bool sensor_task_init(void);
uint32_t sensor_task_frame_count(void);
uint32_t sensor_task_frames_dropped(void);
uint32_t sensor_task_queue_high_water(void);

/**
 * @brief Change sample rate at runtime (updates GPTimer interval).
 * @param rate_hz  New rate: 500, 1000, or 2000
 * @return true on success, false if recording is active
 */
bool sensor_task_set_rate(uint16_t rate_hz);

/**
 * @brief Get current sample rate (Hz).
 */
uint16_t sensor_task_get_rate(void);

/** Reset launch trigger and landing detection state. */
void sensor_task_reset_trigger(void);

/** Enter low-power ARMED monitoring mode (10Hz, accel-only, no storage write). */
void sensor_task_enter_armed(uint16_t monitor_rate_hz);

/** Exit ARMED mode, switch to full sensor sampling at the configured rate. */
void sensor_task_enter_full_rate(void);

/** Called from ISR when a sensor read fails. */
void sensor_task_note_fail_kx134(void);
void sensor_task_note_fail_icm(void);
void sensor_task_note_fail_mmc(void);
void sensor_task_clear_fails(void);

#ifdef __cplusplus
}
#endif

#endif /* SENSOR_TASK_H */
