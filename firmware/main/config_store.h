/**
 * @file config_store.h
 * @brief NVS-backed persistent configuration for Rocket Black Box v2.
 *
 * Settings survive power cycles. Defaults apply on first boot.
 */

#ifndef CONFIG_STORE_H
#define CONFIG_STORE_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/* Valid sample rates */
#define RATE_500HZ   500
#define RATE_1000HZ  1000
#define RATE_2000HZ  2000
#define DEFAULT_RATE RATE_1000HZ

/* Valid rate count */
#define RATE_COUNT 3

/**
 * @brief Initialize NVS config (call once at boot, before any other access).
 * @return true on success
 */
bool config_store_init(void);

/**
 * @brief Get current sample rate (Hz). Falls back to DEFAULT_RATE if NVS unset.
 */
uint16_t config_get_sample_rate(void);

/**
 * @brief Set sample rate persistently. Valid: 500, 1000, 2000 Hz.
 * @param rate_hz  New sample rate
 * @return true if written successfully
 */
bool config_set_sample_rate(uint16_t rate_hz);

/**
 * @brief Cycle to the next sample rate: 500 → 1000 → 2000 → 500.
 * @return New rate
 */
uint16_t config_cycle_sample_rate(void);

/**
 * @brief Get a human-readable rate label.
 */
const char *config_rate_label(uint16_t rate_hz);

/* --- Trigger mode --- */

/**
 * @brief Get trigger mode (TRIGGER_MANUAL or TRIGGER_AUTO).
 */
trigger_mode_t config_get_trigger_mode(void);

/**
 * @brief Set trigger mode persistently.
 */
bool config_set_trigger_mode(trigger_mode_t mode);

/**
 * @brief Get human-readable trigger mode name.
 */
const char *config_trigger_mode_label(trigger_mode_t mode);

/** Increment and persist the flight counter. Returns new flight number. */
uint32_t config_increment_flight(void);

/** Get current flight number (without incrementing). */
uint32_t config_get_flight_number(void);

/** Store altitude reference pressure (hPa). Returns true on success. */
bool config_set_alt_ref(float pressure_hpa);

/** Get stored altitude reference, or 0 if not set. */
float config_get_alt_ref(void);

/** True if altitude reference has been set. */
bool config_has_alt_ref(void);

#ifdef __cplusplus
}
#endif

#endif /* CONFIG_STORE_H */
