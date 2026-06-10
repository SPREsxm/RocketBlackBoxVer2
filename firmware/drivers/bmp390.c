/**
 * @file bmp390.c
 * @brief BMP390 barometric pressure sensor driver implementation
 *
 * I2C communication. Includes temperature compensation.
 * Altitude calculated using barometric formula.
 */

#include "bmp390.h"
#include "driver/i2c.h"
#include "esp_log.h"
#include <math.h>
#include <string.h>

static const char *TAG = "bmp390";

static int g_i2c_port;
static uint8_t g_i2c_addr;
static float g_sea_level_hpa = 1013.25f;

/* Calibration coefficients */
static struct {
    float par_t1, par_t2, par_t3;
    float par_p1, par_p2, par_p3, par_p4, par_p5, par_p6, par_p7,
          par_p8, par_p9, par_p10, par_p11;
    float t_lin;
} calib;

/*===========================================================================
 * I2C Helpers
 *===========================================================================*/

static esp_err_t bmp_read_reg(uint8_t reg, uint8_t *val) {
    return i2c_master_write_read_device(g_i2c_port, g_i2c_addr,
                                         &reg, 1, val, 1,
                                         pdMS_TO_TICKS(10));
}

static esp_err_t bmp_read_burst(uint8_t reg, uint8_t *data, size_t len) {
    return i2c_master_write_read_device(g_i2c_port, g_i2c_addr,
                                         &reg, 1, data, len,
                                         pdMS_TO_TICKS(10));
}

static esp_err_t bmp_write_reg(uint8_t reg, uint8_t val) {
    uint8_t buf[2] = { reg, val };
    return i2c_master_write_to_device(g_i2c_port, g_i2c_addr,
                                       buf, 2, pdMS_TO_TICKS(10));
}

/*===========================================================================
 * Initialization
 *===========================================================================*/

bool bmp_init(const bmp_config_t *cfg) {
    g_i2c_port  = cfg->i2c_port;
    g_i2c_addr  = cfg->i2c_addr;

    /* Configure I2C */
    i2c_config_t i2c_cfg = {
        .mode = I2C_MODE_MASTER,
        .sda_io_num = cfg->sda_gpio,
        .scl_io_num = cfg->scl_gpio,
        .sda_pullup_en = GPIO_PULLUP_ENABLE,
        .scl_pullup_en = GPIO_PULLUP_ENABLE,
        .master.clk_speed = 400000,
    };
    i2c_param_config(cfg->i2c_port, &i2c_cfg);
    i2c_driver_install(cfg->i2c_port, I2C_MODE_MASTER, 0, 0, 0);

    /* Soft reset */
    bmp_write_reg(BMP_REG_CMD, 0xB6);
    esp_rom_delay_us(2000);

    if (!bmp_probe()) {
        ESP_LOGE(TAG, "Chip ID mismatch");
        return false;
    }

    /* Load calibration coefficients */
    uint8_t calib_raw[21];
    bmp_read_burst(BMP_REG_CALIB_DATA, calib_raw, 21);

    uint16_t nvm_par_t1 = ((uint16_t)calib_raw[1] << 8) | calib_raw[0];
    uint16_t nvm_par_t2 = ((uint16_t)calib_raw[3] << 8) | calib_raw[2];
    int8_t   nvm_par_t3 = (int8_t)calib_raw[4];
    int16_t  nvm_par_p1 = ((int16_t)calib_raw[6] << 8) | calib_raw[5];
    int16_t  nvm_par_p2 = ((int16_t)calib_raw[8] << 8) | calib_raw[7];
    int8_t   nvm_par_p3 = (int8_t)calib_raw[9];
    int8_t   nvm_par_p4 = (int8_t)calib_raw[10];
    uint16_t nvm_par_p5 = ((uint16_t)calib_raw[12] << 8) | calib_raw[11];
    uint16_t nvm_par_p6 = ((uint16_t)calib_raw[14] << 8) | calib_raw[13];
    int8_t   nvm_par_p7 = (int8_t)calib_raw[15];
    int8_t   nvm_par_p8 = (int8_t)calib_raw[16];
    int16_t  nvm_par_p9 = ((int16_t)calib_raw[18] << 8) | calib_raw[17];
    int8_t   nvm_par_p10 = (int8_t)calib_raw[19];
    int8_t   nvm_par_p11 = (int8_t)calib_raw[20];

    /* Convert to float */
    calib.par_t1 = (float)nvm_par_t1 / powf(2, -8);
    calib.par_t2 = (float)nvm_par_t2 / powf(2, 30);
    calib.par_t3 = (float)nvm_par_t3 / powf(2, 48);
    calib.par_p1 = ((float)nvm_par_p1 - powf(2, 14)) / powf(2, 20);
    calib.par_p2 = ((float)nvm_par_p2 - powf(2, 14)) / powf(2, 29);
    calib.par_p3 = (float)nvm_par_p3 / powf(2, 32);
    calib.par_p4 = (float)nvm_par_p4 / powf(2, 37);
    calib.par_p5 = (float)nvm_par_p5 / powf(2, -3);
    calib.par_p6 = (float)nvm_par_p6 / powf(2, 6);
    calib.par_p7 = (float)nvm_par_p7 / powf(2, 8);
    calib.par_p8 = (float)nvm_par_p8 / powf(2, 15);
    calib.par_p9 = (float)nvm_par_p9 / powf(2, 48);
    calib.par_p10 = (float)nvm_par_p10 / powf(2, 48);
    calib.par_p11 = (float)nvm_par_p11 / powf(2, 65);

    /* Configure: forced mode, pressure×4 oversampling, temp×1, IIR off */
    uint8_t osr = (cfg->pressure_osr & 0x07) | ((cfg->temp_osr & 0x07) << 3);
    bmp_write_reg(BMP_REG_OSR, osr);
    bmp_write_reg(BMP_REG_ODR, cfg->odr & 0x1F);
    bmp_write_reg(BMP_REG_CONFIG, cfg->iir_filter & 0x07);
    bmp_write_reg(BMP_REG_PWR_CTRL, 0x13);  /* Pressure+Temp enable, forced */

    ESP_LOGI(TAG, "Init OK: odr=%d osr=0x%02X", cfg->odr, osr);
    return true;
}

/*===========================================================================
 * Compensation Algorithm (Bosch Bsec-lite)
 *===========================================================================*/

static float compensate_temp(uint32_t raw_temp) {
    float partial1 = (float)(raw_temp - calib.par_t1);
    float partial2 = partial1 * calib.par_t2;
    calib.t_lin = partial2 + partial1 * partial1 * calib.par_t3;
    return calib.t_lin;
}

static float compensate_pressure(uint32_t raw_press) {
    float partial1 = calib.par_p6 * calib.t_lin;
    float partial2 = calib.par_p7 * calib.t_lin * calib.t_lin;
    float partial3 = calib.par_p8 * calib.t_lin * calib.t_lin * calib.t_lin;
    float partial_out1 = calib.par_p5 + partial1 + partial2 + partial3;

    partial1 = calib.par_p2 * calib.t_lin;
    partial2 = calib.par_p3 * calib.t_lin * calib.t_lin;
    partial3 = calib.par_p4 * calib.t_lin * calib.t_lin * calib.t_lin;
    float partial_out2 = (float)raw_press * (calib.par_p1 + partial1 +
                                              partial2 + partial3);

    partial1 = (float)raw_press * (float)raw_press;
    partial2 = calib.par_p9 + calib.par_p10 * calib.t_lin;
    partial3 = partial1 * partial2;
    float partial4 = partial3 + (float)((uint32_t)raw_press *
                         (uint32_t)raw_press * (uint32_t)raw_press) *
                                  calib.par_p11;
    return partial_out1 + partial_out2 + partial4;
}

/*===========================================================================
 * Data Read
 *===========================================================================*/

bool bmp_read_data(bmp_data_t *data) {
    /* Trigger forced measurement */
    bmp_write_reg(BMP_REG_PWR_CTRL, 0x13);

    /* Wait for conversion (OSR 4×4 = ~3.2 ms) */
    vTaskDelay(pdMS_TO_TICKS(5));

    uint8_t buf[6];
    if (bmp_read_burst(BMP_REG_DATA_0, buf, 6) != ESP_OK) {
        return false;
    }

    uint32_t raw_press = ((uint32_t)buf[0] << 16) |
                          ((uint32_t)buf[1] << 8) | buf[2];
    uint32_t raw_temp  = ((uint32_t)buf[3] << 16) |
                          ((uint32_t)buf[4] << 8) | buf[5];

    data->temperature_c = compensate_temp(raw_temp);
    data->pressure_hpa  = compensate_pressure(raw_press) / 100.0f;

    /* Barometric altitude formula */
    data->altitude_m = 44330.0f * (1.0f - powf(data->pressure_hpa /
                                                g_sea_level_hpa, 0.1903f));

    return true;
}

float bmp_read_temp_c(void) {
    bmp_data_t d;
    bmp_read_data(&d);
    return d.temperature_c;
}

void bmp_set_sea_level_hpa(float hpa) {
    g_sea_level_hpa = hpa;
}

bool bmp_probe(void) {
    uint8_t chip_id = 0;
    bmp_read_reg(BMP_REG_CHIP_ID, &chip_id);
    return chip_id == BMP_CHIP_ID_VAL;
}

void bmp_sleep(void) {
    bmp_write_reg(BMP_REG_PWR_CTRL, 0x00);
}

void bmp_reset(void) {
    bmp_write_reg(BMP_REG_CMD, 0xB6);
}
