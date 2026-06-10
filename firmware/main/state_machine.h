/**
 * @file state_machine.h
 * @brief Global state machine for Rocket Black Box v2.
 */

#ifndef STATE_MACHINE_H
#define STATE_MACHINE_H

#include "config.h"

#ifdef __cplusplus
extern "C" {
#endif

void state_machine_init(void);
system_state_t state_machine_get(void);
const char *state_machine_name(system_state_t s);
uint64_t state_machine_entered_at_ms(void);

/** Force state without going through event queue (boot sequence). */
void state_machine_force(system_state_t s);

/** Post event. Safe from ISR. */
void state_machine_post(system_event_t e);

/* Convenience checks */
static inline bool state_is_recording(void)  { return state_machine_get() == STATE_RECORDING; }
static inline bool state_is_playback(void)   { return state_machine_get() == STATE_PLAYBACK; }
static inline bool state_is_idle(void)       { return state_machine_get() == STATE_IDLE; }
static inline bool state_is_error(void)      { return state_machine_get() == STATE_ERROR; }

/** The FreeRTOS task entry (called by xTaskCreate). */
void state_machine_task(void *arg);

#ifdef __cplusplus
}
#endif

#endif
