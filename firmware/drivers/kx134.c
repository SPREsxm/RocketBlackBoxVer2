/**
 * @file kx134.c
 * @brief KX134-1211 ±64g accelerometer driver implementation
 *
 * SPI communication at 40 MHz.
 * Register read:  | R/W(1)=1 | ADDR(7) | dummy | DATA |
 * Register write: | R/W(1)=0 | ADDR(7) | DATA |
 *
 * Acceleration data: 16-bit signed, left-justified.
 * Raw value / scale = g.
 */

#include "kx134.h"
#include "driver/spi_master.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include <string.h>

static const char *TAG = "kx134";

static spi_device_handle_t spi_dev = NULL;
static kx134_range_t g_range = KX134_RANGE_64G;

/*===========================================================================
 * SPI Helpers
 *
 * KX134 SPI protocol:
 *   Write: first byte bit[7] = 0, bits[6:0] = register address
 *   Read:  first byte bit[7] = 1, bits[6:0] = register address
 *          second byte = data (single read) or burst
 *===========================================================================*/

static esp_err_t kx134_write_reg(uint8_t reg, uint8_t val) {
    uint8_t tx[2] = { reg & 0x7F, val };
    spi_transaction_t t = {
        .length    = 16,
        .tx_buffer = tx,
        .rx_buffer = NULL,
    };
    return spi_device_transmit(spi_dev, &t);
}

static esp_err_t kx134_read_reg(uint8_t reg, uint8_t *val) {
    uint8_t tx[2] = { reg | 0x80, 0x00 };  /* MSB=1 for read */
    uint8_t rx[2] = {0};
    spi_transaction_t t = {
        .length    = 16,
        .tx_buffer = tx,
        .rx_buffer = rx,
    };
    esp_err_t ret = spi_device_transmit(spi_dev, &t);
    *val = rx[1];
    return ret;
}

/**
 * @brief Burst-read 6 bytes from XOUT_L through ZOUT_H
 *
 * KX134 supports auto-increment on burst read from XOUT registers.
 * We send: 0x88 (read XOUT_L) + 7 dummy bytes = 8 total
 * Receives: dummy + XOUT_L + XOUT_H + YOUT_L + YOUT_H + ZOUT_L + ZOUT_H + dummy
 *
 * Actually KX134 returns the register value on the NEXT byte after the address.
 * For burst: send address byte, then 6 clock bytes. The received bytes 2-7
 * contain X_L, X_H, Y_L, Y_H, Z_L, Z_H.
 *
 * We use a simpler approach: send 8 bytes, receive 8 bytes, extract from index 2.
 */
static esp_err_t kx134_read_accel_burst(uint8_t *buf6) {
    uint8_t tx[8] = { KX134_REG_XOUT_L | 0x80, 0, 0, 0, 0, 0, 0, 0 };
    uint8_t rx[8] = {0};
    spi_transaction_t t = {
        .length    = 64,          /* 8 bytes × 8 bits */
        .tx_buffer = tx,
        .rx_buffer = rx,
    };
    esp_err_t ret = spi_device_transmit(spi_dev, &t);
    if (ret == ESP_OK) {
        /* rx[0] = dummy (during address byte)
         * rx[1] = XOUT_L, rx[2] = XOUT_H
         * rx[3] = YOUT_L, rx[4] = YOUT_H
         * rx[5] = ZOUT_L, rx[6] = ZOUT_H */
        memcpy(buf6, rx + 1, 6);
    }
    return ret;
}

/*===========================================================================
 * Data Read (IRAM_ATTR for ISR safety)
 *===========================================================================*/

bool IRAM_ATTR kx134_read_data(kx134_data_t *data) {
    uint8_t buf[6];
    if (kx134_read_accel_burst(buf) != ESP_OK) {
        return false;
    }

    /* KX134 outputs left-justified 16-bit, big-endian byte order
     * buf[0]=XL, buf[1]=XH, buf[2]=YL, buf[3]=YH, buf[4]=ZL, buf[5]=ZH
     * Actually KX134 uses MSB-first: High byte first, then low byte.
     * Check: XOUT_H at reg 0x09, XOUT_L at reg 0x08.
     * Burst starts at 0x08 (XOUT_L), so buf[0]=XOUT_L, buf[1]=XOUT_H.
     * 16-bit value = (XOUT_H << 8) | XOUT_L.
     */
    data->accel_x = (int16_t)((buf[1] << 8) | buf[0]);
    data->accel_y = (int16_t)((buf[3] << 8) | buf[2]);
    data->accel_z = (int16_t)((buf[5] << 8) | buf[4]);

    return true;
}

/*===========================================================================
 * Range Switching
 *===========================================================================*/

bool kx134_set_range(kx134_range_t range) {
    /* CNTL2 register: bits[1:0] = GSEL (range select)
     * Must be in standby to change range */
    kx134_write_reg(KX134_REG_CNTL1, KX134_MODE_STANDBY);
    esp_rom_delay_us(100);

    uint8_t cntl2;
    kx134_read_reg(KX134_REG_CNTL2, &cntl2);
    cntl2 = (cntl2 & 0xFC) | (range & 0x03);
    kx134_write_reg(KX134_REG_CNTL2, cntl2);

    /* Back to operating */
    kx134_write_reg(KX134_REG_CNTL1, KX134_MODE_OPERATE);
    esp_rom_delay_us(100);

    g_range = range;
    ESP_LOGI(TAG, "Range switched to ±%d g",
             range == KX134_RANGE_8G  ? 8  :
             range == KX134_RANGE_16G ? 16 :
             range == KX134_RANGE_32G ? 32 : 64);
    return true;
}

uint16_t kx134_get_scale(void) {
    switch (g_range) {
        case KX134_RANGE_8G:  return 4096;
        case KX134_RANGE_16G: return 2048;
        case KX134_RANGE_32G: return 1024;
        case KX134_RANGE_64G: return 512;
        default: return 512;
    }
}

/*===========================================================================
 * Initialization
 *===========================================================================*/

bool kx134_init(const kx134_config_t *cfg) {
    g_range = cfg->range;

    /* Add device to SPI bus */
    spi_device_interface_config_t dev_cfg = {
        .clock_speed_hz = 40000000,   /* 40 MHz */
        .mode           = 0,           /* CPOL=0, CPHA=0 */
        .spics_io_num   = cfg->cs_gpio,
        .queue_size     = 4,
        .flags          = SPI_DEVICE_HALFDUPLEX,
    };
    if (spi_bus_add_device(cfg->spi_host, &dev_cfg, &spi_dev) != ESP_OK) {
        ESP_LOGE(TAG, "SPI device add failed");
        return false;
    }

    /* Verify chip */
    if (!kx134_probe()) {
        ESP_LOGE(TAG, "WHO_AM_I mismatch (expected 0x46)");
        return false;
    }

    /* Software reset: write 0x80 to CNTL2 */
    kx134_write_reg(KX134_REG_CNTL2, 0x80);
    esp_rom_delay_us(2000);

    /* Configure operating mode:
     * CNTL1: OPERATE mode | ODR bits[3:0]
     * CNTL2: Range bits[1:0] | Resolution bit[6]
     * CNTL3: ODR fine bits[7:5] | Averaging bits[2:0]
     */
    uint8_t cntl1 = KX134_MODE_OPERATE | (cfg->odr & 0x0F);
    uint8_t cntl2 = (cfg->resolution & 0x40) | (cfg->range & 0x03);
    uint8_t cntl3 = (cfg->averaging & 0x07);

    /* ODR fine adjustment for exact 1000 Hz:
     * ODR = 1600 Hz base, use averaging to get effective 1000 Hz.
     * With AVG_2X: effective ODR = 1600 / 2 = 800 Hz (close to 1000).
     * With AVG_NO at ODR_1600: we get 1600 Hz raw.
     * We'll sample at 1600 Hz and down-sample in firmware. */
    if (cfg->odr >= KX134_ODR_1600HZ) {
        cntl3 |= 0x00;  /* ODR fine = 0 for standard ODR */
    }

    kx134_write_reg(KX134_REG_CNTL1, cntl1);
    kx134_write_reg(KX134_REG_CNTL2, cntl2);
    kx134_write_reg(KX134_REG_CNTL3, cntl3);

    /* BUF_CNTL1: disable buffer (we poll) */
    kx134_write_reg(KX134_REG_BUF_CNTL1, 0x00);

    /* Enable data ready interrupt on INT1 (optional, we poll) */
    kx134_write_reg(KX134_REG_INC1, 0x10);  /* DRDYI1_EN */

    ESP_LOGI(TAG, "Init OK: range=±%dg, odr=%d, res=%s, avg=%dx",
             g_range == KX134_RANGE_8G  ? 8  :
             g_range == KX134_RANGE_16G ? 16 :
             g_range == KX134_RANGE_32G ? 32 : 64,
             (cfg->odr & 0x0F),
             cfg->resolution == KX134_RES_HIGH ? "high" : "low",
             1 << (cfg->averaging & 0x07));
    return true;
}

bool kx134_probe(void) {
    uint8_t whoami = 0;
    kx134_read_reg(KX134_REG_WHO_AM_I, &whoami);
    ESP_LOGI(TAG, "WHO_AM_I: 0x%02X (expected 0x46)", whoami);
    return whoami == KX134_PART_ID_VAL;
}

bool kx134_calibrate(int16_t *off_x, int16_t *off_y, int16_t *off_z) {
    kx134_data_t d;
    int64_t sx = 0, sy = 0, sz = 0;
    const int N = 500;
    ESP_LOGI(TAG, "Calibrating accel (%d samples)...", N);
    for (int i = 0; i < N; i++) {
        if (!kx134_read_data(&d)) return false;
        sx += d.accel_x; sy += d.accel_y; sz += d.accel_z;
        esp_rom_delay_us(1000);
    }
    /* Z axis should read +1g → +512 LSB @ ±64g range */
    *off_x = (int16_t)(sx / N);
    *off_y = (int16_t)(sy / N);
    *off_z = (int16_t)((sz / N) - 512);  /* subtract 1g */
    ESP_LOGI(TAG, "Accel offset: x=%d y=%d z=%d", *off_x, *off_y, *off_z);
    return true;
}

void kx134_standby(void) {
    kx134_write_reg(KX134_REG_CNTL1, KX134_MODE_STANDBY);
}

void kx134_operate(void) {
    uint8_t cntl1;
    kx134_read_reg(KX134_REG_CNTL1, &cntl1);
    cntl1 |= KX134_MODE_OPERATE;
    kx134_write_reg(KX134_REG_CNTL1, cntl1);
}
