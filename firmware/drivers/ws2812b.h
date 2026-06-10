/**
 * @file ws2812b.h
 * @brief WS2812B RGB LED driver using ESP32 RMT peripheral.
 */
#ifndef WS2812B_H
#define WS2812B_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Initialize RMT channel for WS2812B on the given GPIO. */
bool ws2812b_init(int gpio);

/** Set a single LED to R,G,B (0-255 each). */
void ws2812b_set(uint8_t r, uint8_t g, uint8_t b);

/** Convenience: show system state as a color. */
void ws2812b_show_state(int state);

#ifdef __cplusplus
}
#endif
#endif
