/**
 * @file ws2812b.c
 * @brief WS2812B single-LED driver using ESP32 RMT peripheral.
 *
 * WS2812B timing @ 80MHz RMT clock (12.5ns/tick):
 *   T0H: 0.35μs ≈ 28 ticks, T0L: 0.80μs ≈ 64 ticks
 *   T1H: 0.70μs ≈ 56 ticks, T1L: 0.60μs ≈ 48 ticks
 *   RES:  >50μs  → handled by rmt_transmit idle time
 *
 * Color order: GRB (Green-Red-Blue), 8 bits per channel, 24 bits total.
 */

#include "ws2812b.h"
#include "driver/rmt_tx.h"
#include "esp_log.h"
#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

static const char *TAG = "ws2812b";

static rmt_channel_handle_t g_chan = NULL;
static rmt_encoder_handle_t g_enc = NULL;
static rmt_symbol_word_t g_bits[24];  /* 24-bit frame buffer */

/* Simple pass-through encoder: copies pre-formatted symbols to RMT */
static size_t IRAM_ATTR enc_cb(rmt_encoder_t *enc, rmt_channel_handle_t ch,
    const void *data, size_t len, rmt_encode_state_t *state) {
    (void)enc; (void)ch;
    if (len == 0) { *state = RMT_ENCODING_COMPLETE; return 0; }
    *state = RMT_ENCODING_COMPLETE;
    return len;  /* Tell RMT how many RMT symbols to send */
}

static esp_err_t enc_del(rmt_encoder_t *e) { return ESP_OK; }
static esp_err_t enc_reset(rmt_encoder_t *e) { return ESP_OK; }

bool ws2812b_init(int gpio) {
    rmt_tx_channel_config_t cfg = {
        .gpio_num = gpio,
        .clk_src = RMT_CLK_SRC_DEFAULT,
        .resolution_hz = 80000000,
        .mem_block_symbols = 64,
        .trans_queue_depth = 2,
    };
    if (rmt_new_tx_channel(&cfg, &g_chan) != ESP_OK) {
        ESP_LOGE(TAG, "RMT channel failed"); return false;
    }

    rmt_encoder_config_t ecfg = {};
    ecfg.intr_priority = 1;
    g_enc = (rmt_encoder_handle_t)calloc(1, sizeof(rmt_encoder_t));
    g_enc->encode = enc_cb;
    g_enc->del = enc_del;
    g_enc->reset = enc_reset;

    rmt_enable(g_chan);
    ws2812b_set(0, 0, 0);
    ESP_LOGI(TAG, "Init GPIO%d", gpio);
    return true;
}

/* Encode one bit into a pair of RMT symbols (high then low) */
static inline void bit_to_rmt(int idx, bool bit) {
    if (bit) {
        g_bits[idx].duration0 = 56; g_bits[idx].level0 = 1;  /* T1H */
        g_bits[idx].duration1 = 48; g_bits[idx].level1 = 0;  /* T1L */
    } else {
        g_bits[idx].duration0 = 28; g_bits[idx].level0 = 1;  /* T0H */
        g_bits[idx].duration1 = 64; g_bits[idx].level1 = 0;  /* T0L */
    }
}

void ws2812b_set(uint8_t r, uint8_t g, uint8_t b) {
    /* Encode GRB: byte[g], byte[r], byte[b] → 24 RMT symbols */
    uint8_t grb[3] = { g, r, b };
    for (int byte = 0; byte < 3; byte++) {
        for (int bit = 0; bit < 8; bit++) {
            bit_to_rmt(byte * 8 + bit, grb[byte] & (0x80 >> bit));
        }
    }

    rmt_transmit_config_t tx = { .loop_count = 0 };
    rmt_transmit(g_chan, g_enc, g_bits, sizeof(g_bits), &tx);
    esp_rom_delay_us(60);  /* reset pulse */
}

void ws2812b_show_state(int s) {
    switch (s) {
    case 0: ws2812b_set(0, 0, 128); break;        /* Blue - boot */
    case 1: ws2812b_set(0, 64, 0); break;         /* Green - idle */
    case 2: ws2812b_set(128, 96, 0); break;       /* Yellow - armed */
    case 3: ws2812b_set(128, 0, 0); break;        /* Red - recording */
    case 4: ws2812b_set(0, 64, 128); break;        /* Cyan - wifi */
    case 5: ws2812b_set(128, 0, 128); break;       /* Purple - error */
    default: ws2812b_set(0, 0, 0); break;          /* Off */
    }
}
