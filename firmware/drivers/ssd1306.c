/**
 * @file ssd1306.c
 * @brief SSD1306 128x64 OLED driver implementation
 *
 * I2C, framebuffer in RAM, 5x7 font, HUD large digits.
 */

#include "ssd1306.h"
#include "driver/i2c.h"
#include "esp_log.h"
#include <string.h>
#include <stdio.h>

static const char *TAG = "ssd1306";

static int     g_i2c_port;
static uint8_t g_i2c_addr;
static uint8_t g_fb[SSD1306_WIDTH * SSD1306_HEIGHT / 8];  /* 1KB */

/* 5x7 font (ASCII 32-90 ' ' to 'Z') embedded inline */
static const uint8_t font5x7[][5] = {
    [0]   = {0x00,0x00,0x00,0x00,0x00}, /* space */
    ['!'-32] = {0x00,0x00,0x5F,0x00,0x00},
    ['"'-32] = {0x00,0x07,0x00,0x07,0x00},
    ['#'-32] = {0x14,0x7F,0x14,0x7F,0x14},
    ['$'-32] = {0x24,0x2A,0x7F,0x2A,0x12},
    ['%'-32] = {0x23,0x13,0x08,0x64,0x62},
    ['&'-32] = {0x36,0x49,0x55,0x22,0x50},
    ['\''-32]= {0x00,0x05,0x03,0x00,0x00},
    ['('-32] = {0x00,0x1C,0x22,0x41,0x00},
    [')'-32] = {0x00,0x41,0x22,0x1C,0x00},
    ['*'-32] = {0x08,0x2A,0x1C,0x2A,0x08},
    ['+'-32] = {0x08,0x08,0x3E,0x08,0x08},
    [','-32] = {0x00,0x50,0x30,0x00,0x00},
    ['-'-32] = {0x08,0x08,0x08,0x08,0x08},
    ['.'-32] = {0x00,0x60,0x60,0x00,0x00},
    ['/'-32] = {0x20,0x10,0x08,0x04,0x02},
    ['0'-32] = {0x3E,0x51,0x49,0x45,0x3E},
    ['1'-32] = {0x00,0x42,0x7F,0x40,0x00},
    ['2'-32] = {0x42,0x61,0x51,0x49,0x46},
    ['3'-32] = {0x21,0x41,0x45,0x4B,0x31},
    ['4'-32] = {0x18,0x14,0x12,0x7F,0x10},
    ['5'-32] = {0x27,0x45,0x45,0x45,0x39},
    ['6'-32] = {0x3C,0x4A,0x49,0x49,0x30},
    ['7'-32] = {0x01,0x71,0x09,0x05,0x03},
    ['8'-32] = {0x36,0x49,0x49,0x49,0x36},
    ['9'-32] = {0x06,0x49,0x49,0x29,0x1E},
    [':'-32] = {0x00,0x36,0x36,0x00,0x00},
    [';'-32] = {0x00,0x56,0x36,0x00,0x00},
    ['<'-32] = {0x00,0x08,0x14,0x22,0x41},
    ['='-32] = {0x14,0x14,0x14,0x14,0x14},
    ['>'-32] = {0x41,0x22,0x14,0x08,0x00},
    ['?'-32] = {0x02,0x01,0x51,0x09,0x06},
    ['@'-32] = {0x32,0x49,0x79,0x41,0x3E},
};

static inline const uint8_t *get_font_char(char c) {
    if (c < ' ' || c > 'Z') return font5x7[0];
    return font5x7[c - ' '];
}

/*===========================================================================
 * I2C & Display Control
 *===========================================================================*/

static esp_err_t ssd1306_write_cmd(uint8_t cmd) {
    uint8_t buf[2] = { 0x00, cmd };  /* Co=0, D/C#=0 */
    return i2c_master_write_to_device(g_i2c_port, g_i2c_addr, buf, 2,
                                       pdMS_TO_TICKS(10));
}

static esp_err_t ssd1306_write_data(const uint8_t *data, size_t len) {
    /* SSD1306 needs Co=0, D/C#=1 for data.  We write prefix + data. */
    uint8_t *buf = malloc(len + 1);
    if (!buf) return ESP_FAIL;
    buf[0] = 0x40;
    memcpy(buf + 1, data, len);
    esp_err_t ret = i2c_master_write_to_device(g_i2c_port, g_i2c_addr,
                                                buf, len + 1,
                                                pdMS_TO_TICKS(20));
    free(buf);
    return ret;
}

bool ssd1306_init(int i2c_port, int sda_gpio, int scl_gpio, uint8_t i2c_addr) {
    g_i2c_port = i2c_port;
    g_i2c_addr = i2c_addr;

    /* I2C config (bus already initialized by BMP390 or dedicated init) */
    /* Only configure if not already done */

    /* Init sequence */
    ssd1306_write_cmd(0xAE);  /* Display OFF */
    ssd1306_write_cmd(0xD5);  /* Clock div */
    ssd1306_write_cmd(0x80);
    ssd1306_write_cmd(0xA8);  /* Mux ratio */
    ssd1306_write_cmd(0x3F);  /* 64 */
    ssd1306_write_cmd(0xD3);  /* Display offset */
    ssd1306_write_cmd(0x00);
    ssd1306_write_cmd(0x40);  /* Start line */
    ssd1306_write_cmd(0x8D);  /* Charge pump */
    ssd1306_write_cmd(0x14);
    ssd1306_write_cmd(0x20);  /* Memory mode: horizontal */
    ssd1306_write_cmd(0x00);
    ssd1306_write_cmd(0xA1);  /* Segment remap */
    ssd1306_write_cmd(0xC8);  /* COM scan dir */
    ssd1306_write_cmd(0xDA);  /* COM pins */
    ssd1306_write_cmd(0x12);
    ssd1306_write_cmd(0x81);  /* Contrast */
    ssd1306_write_cmd(0xCF);
    ssd1306_write_cmd(0xD9);  /* Pre-charge */
    ssd1306_write_cmd(0xF1);
    ssd1306_write_cmd(0xDB);  /* VCOM detect */
    ssd1306_write_cmd(0x40);
    ssd1306_write_cmd(0xA4);  /* Display all on resume */
    ssd1306_write_cmd(0xA6);  /* Normal (not inverted) */
    ssd1306_write_cmd(0xAF);  /* Display ON */

    ssd1306_clear();
    ssd1306_flush();

    ESP_LOGI(TAG, "Init OK");
    return true;
}

/*===========================================================================
 * Framebuffer Operations
 *===========================================================================*/

void ssd1306_clear(void) {
    memset(g_fb, 0, sizeof(g_fb));
}

void ssd1306_flush(void) {
    ssd1306_write_data(g_fb, sizeof(g_fb));
}

void ssd1306_set_pixel(int x, int y, bool on) {
    if (x < 0 || x >= SSD1306_WIDTH || y < 0 || y >= SSD1306_HEIGHT) return;
    size_t idx = x + (y / 8) * SSD1306_WIDTH;
    if (on)
        g_fb[idx] |= (1 << (y & 7));
    else
        g_fb[idx] &= ~(1 << (y & 7));
}

void ssd1306_fill_rect(int x, int y, int w, int h, bool on) {
    for (int dy = 0; dy < h; dy++)
        for (int dx = 0; dx < w; dx++)
            ssd1306_set_pixel(x + dx, y + dy, on);
}

void ssd1306_hline(int x, int y, int w, bool on) {
    ssd1306_fill_rect(x, y, w, 1, on);
}

void ssd1306_draw_char(int x, int y, char c, bool invert) {
    if (c < ' ' || c > 'Z') c = '?';
    const uint8_t *glyph = get_font_char(c);
    for (int col = 0; col < 5; col++) {
        uint8_t line = glyph[col];
        if (invert) line = ~line;
        for (int row = 0; row < 8; row++) {
            ssd1306_set_pixel(x + col, y + row, (line >> row) & 1);
        }
    }
}

void ssd1306_draw_text(int x, int y, const char *text, bool invert) {
    int cx = x;
    while (*text) {
        ssd1306_draw_char(cx, y, *text, invert);
        cx += 6;  /* 5px char + 1px gap */
        text++;
    }
}

void ssd1306_draw_large_char(int x, int y, char c) {
    /* Double-size digit for HUD: just draw normal char with 2× scale */
    /* Simulated by drawing filled rects for each pixel */
    const uint8_t *glyph = get_font_char(c);
    for (int col = 0; col < 5; col++) {
        for (int row = 0; row < 7; row++) {
            if (glyph[col] & (1 << row)) {
                ssd1306_fill_rect(x + col * 2, y + row * 2, 2, 2, true);
            }
        }
    }
}

void ssd1306_set_contrast(uint8_t contrast) {
    ssd1306_write_cmd(0x81);
    ssd1306_write_cmd(contrast);
}

void ssd1306_set_invert(bool invert) {
    ssd1306_write_cmd(invert ? 0xA7 : 0xA6);
}

void ssd1306_set_display(bool on) {
    ssd1306_write_cmd(on ? 0xAF : 0xAE);
}

/*===========================================================================
 * Status Screens
 *===========================================================================*/

void ssd1306_draw_idle_screen(const char *status, float battery_v) {
    ssd1306_clear();
    ssd1306_draw_text(0, 0, "ROCKET BB v2", false);
    ssd1306_hline(0, 9, 128, true);
    ssd1306_draw_text(0, 14, "Status:", false);
    ssd1306_draw_text(48, 14, status, false);

    char buf[32];
    snprintf(buf, sizeof(buf), "Batt: %.2fV", battery_v);
    ssd1306_draw_text(0, 24, buf, false);

    ssd1306_draw_text(0, 42, "[UP]   Start REC", false);
    ssd1306_draw_text(0, 52, "[DOWN] WiFi Mode", false);
    ssd1306_flush();
}

void ssd1306_draw_recording_screen(uint32_t frame_count,
                                    uint32_t elapsed_s, float battery_v) {
    ssd1306_clear();
    ssd1306_fill_rect(0, 0, 128, 10, true);  /* Top bar (inverted) */
    ssd1306_draw_text(0, 1, "REC", false);   /* White text on black bar */

    char buf[32];
    snprintf(buf, sizeof(buf), "%05lu", frame_count);
    ssd1306_draw_text(0, 16, "FRAMES:", false);
    ssd1306_draw_text(54, 16, buf, false);

    snprintf(buf, sizeof(buf), "%lu s", elapsed_s);
    ssd1306_draw_text(0, 28, buf, false);

    snprintf(buf, sizeof(buf), "%.1fV", battery_v);
    ssd1306_draw_text(0, 40, buf, false);

    ssd1306_draw_text(0, 52, "[UP] Stop REC", false);
    ssd1306_flush();
}

void ssd1306_draw_playback_screen(const char *ip, int clients) {
    ssd1306_clear();
    ssd1306_draw_text(0, 0, "WiFi MODE", false);
    ssd1306_hline(0, 9, 128, true);

    char buf[32];
    snprintf(buf, sizeof(buf), "SSID: RocketBB-%04X", 0x0001);
    ssd1306_draw_text(0, 14, buf, false);

    snprintf(buf, sizeof(buf), "IP: %s", ip);
    ssd1306_draw_text(0, 24, buf, false);

    snprintf(buf, sizeof(buf), "Clients: %d", clients);
    ssd1306_draw_text(0, 34, buf, false);

    ssd1306_draw_text(0, 52, "[UP] Exit WiFi", false);
    ssd1306_flush();
}

void ssd1306_draw_error_screen(const char *error_msg) {
    ssd1306_clear();
    ssd1306_fill_rect(0, 0, 128, 10, true);
    ssd1306_draw_text(0, 1, "ERROR", false);

    ssd1306_draw_text(0, 20, error_msg, false);
    ssd1306_draw_text(0, 52, "Press any key", false);
    ssd1306_flush();
}
