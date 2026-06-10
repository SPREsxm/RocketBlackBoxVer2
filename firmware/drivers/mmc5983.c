/**
 * @file mmc5983.c
 * @brief MMC5983MA magnetometer driver implementation
 *
 * SPI communication. 18-bit resolution.
 * SET/RESET degaussing to maintain accuracy.
 */

#include "mmc5983.h"
#include "driver/spi_master.h"
#include "esp_log.h"
#include <string.h>

static const char *TAG = "mmc5983";

static spi_device_handle_t spi_dev = NULL;

/*===========================================================================
 * SPI Helpers
 *===========================================================================*/

static esp_err_t mmc_write_reg(uint8_t reg, uint8_t val) {
    uint8_t tx[2] = { reg & 0x7F, val };
    spi_transaction_t t = {
        .length    = 16,
        .tx_buffer = tx,
    };
    return spi_device_transmit(spi_dev, &t);
}

static esp_err_t mmc_read_reg(uint8_t reg, uint8_t *val) {
    uint8_t tx = reg | 0x80;
    uint8_t rx[2] = {0};
    spi_transaction_t t = {
        .length    = 16,
        .tx_buffer = &tx,
        .rx_buffer = rx,
    };
    esp_err_t ret = spi_device_transmit(spi_dev, &t);
    *val = rx[1];
    return ret;
}

static esp_err_t mmc_read_burst(uint8_t reg, uint8_t *data, size_t len) {
    uint8_t tx = reg | 0x80;
    spi_transaction_t t = {
        .length    = len * 8,
        .tx_buffer = &tx,
        .rx_buffer = data,
    };
    return spi_device_transmit(spi_dev, &t);
}

/*===========================================================================
 * SET/RESET
 *===========================================================================*/

static void mmc_set(void) {
    mmc_write_reg(MMC_REG_INT_CTRL0, 0x08);  /* SET bit */
    esp_rom_delay_us(10);
}

static void mmc_reset(void) {
    mmc_write_reg(MMC_REG_INT_CTRL0, 0x10);  /* RESET bit */
    esp_rom_delay_us(10);
}

/*===========================================================================
 * Initialization
 *===========================================================================*/

bool mmc_init(const mmc_config_t *cfg) {
    spi_device_interface_config_t dev_cfg = {
        .clock_speed_hz = 40000000,
        .mode           = 0,
        .spics_io_num   = cfg->cs_gpio,
        .queue_size     = 4,
        .flags          = SPI_DEVICE_HALFDUPLEX,
    };
    if (spi_bus_add_device(cfg->spi_host, &dev_cfg, &spi_dev) != ESP_OK) {
        ESP_LOGE(TAG, "SPI device add failed");
        return false;
    }

    if (!mmc_probe()) {
        ESP_LOGE(TAG, "Product ID mismatch");
        return false;
    }

    /* Internal control 0: 100Hz BW, continuous measurement */
    uint8_t ctrl0 = 0x00;
    ctrl0 |= (cfg->bandwidth & 0x03) << 4;  /* BW[1:0] */
    ctrl0 |= 0x01;  /* TM_M: take measurement */
    mmc_write_reg(MMC_REG_INT_CTRL0, ctrl0);

    /* Initial SET for degaussing */
    mmc_set();

    ESP_LOGI(TAG, "Init OK: bw=%d", cfg->bandwidth);
    return true;
}

/*===========================================================================
 * Data Read (18-bit)
 *===========================================================================*/

static int32_t assemble_18bit(const uint8_t msb, const uint8_t lsb,
                               const uint8_t xl2) {
    int32_t val = ((int32_t)msb << 10) | ((int32_t)lsb << 2) | xl2;
    /* Sign-extend from 18 bits */
    if (val & 0x20000) val |= 0xFFFC0000;
    return val;
}

bool IRAM_ATTR mmc_read_data(mmc_data_t *data) {
    uint8_t buf[9];  /* X0,X1, Y0,Y1, Z0,Z1, X2,Y2,Z2 */
    if (mmc_read_burst(MMC_REG_XOUT_0, buf, 9) != ESP_OK) {
        return false;
    }

    uint8_t xl2 = (buf[6] >> 6) & 0x03;
    uint8_t yl2 = (buf[7] >> 6) & 0x03;
    uint8_t zl2 = (buf[8] >> 6) & 0x03;

    data->mag_x = assemble_18bit(buf[0], buf[1], xl2);
    data->mag_y = assemble_18bit(buf[2], buf[3], yl2);
    data->mag_z = assemble_18bit(buf[4], buf[5], zl2);

    /* Temperature (rough, for compensation) */
    uint8_t temp_raw;
    mmc_read_reg(MMC_REG_TEMP_OUT, &temp_raw);
    data->temp_c = (float)temp_raw * 0.8f - 75.0f;

    return true;
}

bool IRAM_ATTR mmc_measurement_ready(void) {
    uint8_t status = 0;
    mmc_read_reg(MMC_REG_STATUS, &status);
    return (status & 0x01);  /* MEAS_M_DONE */
}

void mmc_set_reset(void) {
    mmc_set();
    esp_rom_delay_us(100);
    mmc_reset();
    esp_rom_delay_us(100);
}

bool mmc_probe(void) {
    uint8_t pid = 0;
    mmc_read_reg(MMC_REG_PRODUCT_ID, &pid);
    return pid == MMC_PRODUCT_ID_VAL;
}

void mmc_sleep(void) {
    mmc_write_reg(MMC_REG_INT_CTRL0, 0x00);  /* Disable measurements */
}
