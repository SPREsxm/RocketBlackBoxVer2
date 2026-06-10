/**
 * @file icm42688.c
 * @brief ICM-42688-P driver implementation
 *
 * SPI communication at 40 MHz.
 * Uses polling read for simplicity; FIFO interrupt mode can be added later.
 */

#include "icm42688.h"
#include "driver/spi_master.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "esp_timer.h"
#include <string.h>

static const char *TAG = "icm42688";

static spi_device_handle_t spi_dev = NULL;
static icm_accel_fs_t g_accel_fs = ICM_ACCEL_FS_16G;
static icm_gyro_fs_t  g_gyro_fs  = ICM_GYRO_FS_2000;

/*===========================================================================
 * SPI Helpers
 *===========================================================================*/

static esp_err_t icm_write_reg(uint8_t reg, uint8_t val) {
    uint8_t tx[2] = { reg & 0x7F, val };  /* MSB=0 for write */
    spi_transaction_t t = {
        .length    = 16,
        .tx_buffer = tx,
        .rx_buffer = NULL,
    };
    return spi_device_transmit(spi_dev, &t);
}

static esp_err_t icm_read_reg(uint8_t reg, uint8_t *val) {
    uint8_t tx = reg | 0x80;  /* MSB=1 for read */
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

static esp_err_t icm_read_burst(uint8_t reg, uint8_t *data, size_t len) {
    uint8_t tx = reg | 0x80;
    spi_transaction_t t = {
        .length    = len * 8,
        .tx_buffer = &tx,
        .rx_buffer = data,
    };
    return spi_device_transmit(spi_dev, &t);
}

/*===========================================================================
 * Bank Selection (ICM-42688 has 4 register banks)
 *===========================================================================*/

static void icm_select_bank(uint8_t bank) {
    icm_write_reg(ICM_REG_BANK_SEL, bank & 0x03);
}

/*===========================================================================
 * Initialization
 *===========================================================================*/

bool icm_init(const icm_config_t *cfg) {
    g_accel_fs = cfg->accel_fs;
    g_gyro_fs  = cfg->gyro_fs;

    /* Configure SPI bus (caller should have initialized it) */
    spi_device_interface_config_t dev_cfg = {
        .clock_speed_hz = 40000000,
        .mode           = 0,          /* CPOL=0, CPHA=0 */
        .spics_io_num   = cfg->cs_gpio,
        .queue_size     = 4,
        .flags          = SPI_DEVICE_HALFDUPLEX,
    };
    if (spi_bus_add_device(cfg->spi_host, &dev_cfg, &spi_dev) != ESP_OK) {
        ESP_LOGE(TAG, "SPI device add failed");
        return false;
    }

    /* Software reset */
    icm_select_bank(0);
    icm_write_reg(0x11, 0x01);  /* DEVICE_CONFIG: soft reset */
    esp_rom_delay_us(1000);

    /* Verify WHO_AM_I */
    if (!icm_probe()) {
        ESP_LOGE(TAG, "WHO_AM_I mismatch");
        return false;
    }

    /* Wake up */
    icm_write_reg(ICM_REG_PWR_MGMT0, 0x0F);  /* Gyro+Accel in LN mode */

    /* Accel config: ±16g, 1000Hz ODR, LN mode */
    icm_write_reg(ICM_REG_ACCEL_CONFIG0,
                  (cfg->accel_fs << 5) | (cfg->odr & 0x0F));

    /* Gyro config: ±2000dps, 1000Hz ODR */
    icm_write_reg(ICM_REG_GYRO_CONFIG0,
                  (cfg->gyro_fs << 5) | (cfg->odr & 0x0F));

    /* FIFO: disable for now (polling mode) */
    icm_select_bank(1);
    icm_write_reg(0x09, 0x00);  /* FIFO_CONFIG5: disable */

    icm_select_bank(0);

    ESP_LOGI(TAG, "Init OK: accel_fs=%d gyro_fs=%d odr=%d",
             cfg->accel_fs, cfg->gyro_fs, cfg->odr);
    return true;
}

/*===========================================================================
 * Data Read
 *===========================================================================*/

bool IRAM_ATTR icm_read_data(icm_data_t *data) {
    uint8_t buf[14];  /* temp(2) + accel(6) + gyro(6) */
    if (icm_read_burst(ICM_REG_TEMP_DATA1, buf, 14) != ESP_OK) {
        return false;
    }

    /* Temperature */
    data->temp = (int16_t)((buf[0] << 8) | buf[1]);

    /* Accelerometer: big-endian, MSB first */
    data->accel_x = (int16_t)((buf[2] << 8) | buf[3]);
    data->accel_y = (int16_t)((buf[4] << 8) | buf[5]);
    data->accel_z = (int16_t)((buf[6] << 8) | buf[7]);

    /* Gyroscope: big-endian */
    data->gyro_x = (int16_t)((buf[8] << 8) | buf[9]);
    data->gyro_y = (int16_t)((buf[10] << 8) | buf[11]);
    data->gyro_z = (int16_t)((buf[12] << 8) | buf[13]);

    return true;
}

float icm_read_temp_c(void) {
    uint8_t buf[2];
    icm_read_burst(ICM_REG_TEMP_DATA1, buf, 2);
    int16_t raw = (int16_t)((buf[0] << 8) | buf[1]);
    return (raw / 132.48f) + 25.0f;
}

bool icm_probe(void) {
    uint8_t whoami = 0;
    icm_read_reg(ICM_REG_WHO_AM_I, &whoami);
    return whoami == ICM_WHO_AM_I_VAL;
}

bool icm_calibrate_gyro(int16_t *bias_x, int16_t *bias_y, int16_t *bias_z) {
    int64_t sum_x = 0, sum_y = 0, sum_z = 0;
    icm_data_t data;
    const int N = 500;

    ESP_LOGI(TAG, "Calibrating gyro (%d samples)...", N);
    for (int i = 0; i < N; i++) {
        if (!icm_read_data(&data)) return false;
        sum_x += data.gyro_x;
        sum_y += data.gyro_y;
        sum_z += data.gyro_z;
        esp_rom_delay_us(1000);  /* ~1kHz sampling */
    }

    *bias_x = (int16_t)(sum_x / N);
    *bias_y = (int16_t)(sum_y / N);
    *bias_z = (int16_t)(sum_z / N);

    ESP_LOGI(TAG, "Gyro bias: x=%d y=%d z=%d", *bias_x, *bias_y, *bias_z);
    return true;
}

void icm_sleep(void) {
    icm_write_reg(ICM_REG_PWR_MGMT0, 0x00);  /* Gyro+Accel OFF */
}

void icm_wake(void) {
    icm_write_reg(ICM_REG_PWR_MGMT0, 0x0F);
    esp_rom_delay_us(200);  /* Startup time ~30 us, be safe */
}

uint16_t icm_get_accel_scale(void) {
    switch (g_accel_fs) {
        case ICM_ACCEL_FS_16G: return 2048;
        case ICM_ACCEL_FS_8G:  return 4096;
        case ICM_ACCEL_FS_4G:  return 8192;
        case ICM_ACCEL_FS_2G:  return 16384;
        default: return 2048;
    }
}

float icm_get_gyro_scale(void) {
    switch (g_gyro_fs) {
        case ICM_GYRO_FS_2000: return 16.4f;
        case ICM_GYRO_FS_1000: return 32.8f;
        case ICM_GYRO_FS_500:  return 65.5f;
        case ICM_GYRO_FS_250:  return 131.0f;
        default: return 16.4f;
    }
}
