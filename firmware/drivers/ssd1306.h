/**
 * @file ssd1306.h
 * @brief SSD1306 128x64 OLED display driver (I2C)
 */

#ifndef SSD1306_H
#define SSD1306_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * Configuration
 *===========================================================================*/

#define SSD1306_WIDTH   128
#define SSD1306_HEIGHT  64
#define SSD1306_PAGES   (SSD1306_HEIGHT / 8)  /* 8 pages */

/*===========================================================================
 * Initialization
 *===========================================================================*/

/**
 * @brief Initialize SSD1306 over I2C
 * @param i2c_port   I2C port number
 * @param sda_gpio   SDA pin
 * @param scl_gpio   SCL pin
 * @param i2c_addr   I2C address (usually 0x3C)
 * @return true on success
 */
bool ssd1306_init(int i2c_port, int sda_gpio, int scl_gpio, uint8_t i2c_addr);

/*===========================================================================
 * Drawing
 *===========================================================================*/

/** Clear entire display buffer */
void ssd1306_clear(void);

/** Flush buffer to display */
void ssd1306_flush(void);

/** Set one pixel in buffer */
void ssd1306_set_pixel(int x, int y, bool on);

/** Draw filled rectangle */
void ssd1306_fill_rect(int x, int y, int w, int h, bool on);

/** Draw horizontal line */
void ssd1306_hline(int x, int y, int w, bool on);

/** Draw a single character (5x7 font) */
void ssd1306_draw_char(int x, int y, char c, bool invert);

/** Draw a null-terminated string */
void ssd1306_draw_text(int x, int y, const char *text, bool invert);

/** Draw a 2-line-height large digit (for HUD mode) */
void ssd1306_draw_large_char(int x, int y, char c);

/** Set display contrast (0-255) */
void ssd1306_set_contrast(uint8_t contrast);

/** Invert display (true = inverted) */
void ssd1306_set_invert(bool invert);

/** Turn display on/off */
void ssd1306_set_display(bool on);

/*===========================================================================
 * Status Display Helpers
 *===========================================================================*/

/** Draw the idle screen (device name, status, battery) */
void ssd1306_draw_idle_screen(const char *status, float battery_v);

/** Draw the recording screen (frame count, elapsed time, battery) */
void ssd1306_draw_recording_screen(uint32_t frame_count,
                                    uint32_t elapsed_s,
                                    float battery_v);

/** Draw the playback screen (WiFi info, client count) */
void ssd1306_draw_playback_screen(const char *ip, int clients);

/** Draw error screen */
void ssd1306_draw_error_screen(const char *error_msg);

#ifdef __cplusplus
}
#endif

#endif /* SSD1306_H */
