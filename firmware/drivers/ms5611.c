/**
 * @file ms5611.c
 * @brief MS5611 barometric pressure sensor driver — I2C mode.
 *
 * Protocol (I2C):
 *   1. Send conversion command byte (D1=pressure, D2=temperature)
 *   2. Wait for ADC conversion (OSR-dependent, 0.6-9.1ms)
 *   3. Read 3 bytes via I2C (24-bit ADC result)
 *   4. Apply temperature compensation using factory PROM coefficients
 */

#include "ms5611.h"
#include "driver/i2c.h"
#include "esp_log.h"
#include <math.h>
#include <string.h>

static const char *TAG = "ms5611";

static int      g_i2c_port;
static uint8_t  g_i2c_addr;
static float    g_sea_level_hpa = 1013.25f;

/* Factory calibration from PROM */
static uint16_t prom_c1, prom_c2, prom_c3, prom_c4, prom_c5, prom_c6;

/* OSR → conversion delay in microseconds */
static const uint32_t osr_delay_us[] = {
    600, 1200, 2300, 4600, 9100
};

static ms5611_osr_t g_p_osr = MS5611_OSR_1024;
static ms5611_osr_t g_t_osr = MS5611_OSR_1024;

/*===========================================================================
 * I2C Helpers
 *===========================================================================*/

static esp_err_t i2c_write_cmd(uint8_t cmd) {
    return i2c_master_write_to_device(g_i2c_port, g_i2c_addr,
                                       &cmd, 1, pdMS_TO_TICKS(10));
}

static esp_err_t i2c_read_bytes(uint8_t *buf, size_t len) {
    return i2c_master_read_from_device(g_i2c_port, g_i2c_addr,
                                        buf, len, pdMS_TO_TICKS(10));
}

/*===========================================================================
 * Conversion + ADC Read
 *===========================================================================*/

static uint32_t convert_and_read(uint8_t conv_cmd, ms5611_osr_t osr) {
    i2c_write_cmd(conv_cmd);
    esp_rom_delay_us(osr_delay_us[osr]);

    uint8_t buf[3] = {0};
    i2c_write_cmd(MS5611_CMD_READ_ADC);
    i2c_read_bytes(buf, 3);

    return ((uint32_t)buf[0] << 16) | ((uint32_t)buf[1] << 8) | buf[2];
}

/*===========================================================================
 * Temperature Compensation (MS5611 datasheet §PRESSURE AND TEMPERATURE)
 *===========================================================================*/

static void compensate(uint32_t D1, uint32_t D2,
                        float *pressure, float *temperature) {
    /* Step 1: temperature */
    int32_t dT   = (int32_t)D2 - ((int32_t)prom_c5 << 8);
    int32_t TEMP = 2000 + (int64_t)dT * prom_c6 / 8388608;

    /* Step 2: temperature-compensated pressure */
    int64_t OFF  = (int64_t)prom_c2 * 65536 + (int64_t)prom_c4 * dT / 128;
    int64_t SENS = (int64_t)prom_c1 * 32768 + (int64_t)prom_c3 * dT / 256;

    /* Step 3: second-order compensation (< 20°C) */
    int64_t T2 = 0, OFF2 = 0, SENS2 = 0;
    if (TEMP < 2000) {
        T2 = (int64_t)dT * dT / 2147483648LL;
        int64_t sq = (int64_t)(TEMP - 2000) * (TEMP - 2000);
        OFF2  = 5 * sq / 2;
        SENS2 = 5 * sq / 4;
        if (TEMP < -1500) {
            sq = (int64_t)(TEMP + 1500) * (TEMP + 1500);
            OFF2  += 7 * sq;
            SENS2 += 11 * sq / 2;
        }
    } else {
        T2 = (int64_t)dT * dT / 274877906944LL;
        int64_t sq = (int64_t)(TEMP - 2000) * (TEMP - 2000);
        OFF2  = sq / 16;
    }

    TEMP -= (int32_t)T2;
    OFF  -= OFF2;
    SENS -= SENS2;

    int32_t P = (int32_t)(((int64_t)D1 * SENS / 2097152 - OFF) / 32768);

    *temperature = TEMP / 100.0f;
    *pressure    = P / 100.0f;
}

/*===========================================================================
 * API
 *===========================================================================*/

bool ms5611_read_data(ms5611_data_t *data) {
    /* D2 (temperature) must be read before D1 for compensation */
    uint32_t D2 = convert_and_read(
        MS5611_CMD_CONV_D2_256 + (g_t_osr * 2), g_t_osr);
    uint32_t D1 = convert_and_read(
        MS5611_CMD_CONV_D1_256 + (g_p_osr * 2), g_p_osr);

    float p, t;
    compensate(D1, D2, &p, &t);
    data->pressure_hpa  = p;
    data->temperature_c = t;

    if (p > 0.01f)
        data->altitude_m = 44330.0f * (1.0f - powf(p / g_sea_level_hpa, 0.1903f));
    else
        data->altitude_m = 99999.0f;  /* near-vacuum */

    return true;
}

float ms5611_read_temp_c(void) {
    uint32_t D2 = convert_and_read(
        MS5611_CMD_CONV_D2_256 + (g_t_osr * 2), g_t_osr);
    int32_t dT = (int32_t)D2 - ((int32_t)prom_c5 << 8);
    return (2000 + (int64_t)dT * prom_c6 / 8388608) / 100.0f;
}

void ms5611_set_sea_level_hpa(float hpa) { g_sea_level_hpa = hpa; }

/*===========================================================================
 * PROM Read & CRC Check
 *===========================================================================*/

static uint16_t read_prom_word(uint8_t addr) {
    uint8_t cmd = MS5611_CMD_READ_PROM | (addr << 1);
    i2c_write_cmd(cmd);
    uint8_t buf[2] = {0};
    i2c_read_bytes(buf, 2);
    return ((uint16_t)buf[0] << 8) | buf[1];
}

static bool prom_crc_check(void) {
    uint16_t words[8] = { prom_c1, prom_c2, prom_c3, prom_c4,
                           prom_c5, prom_c6, 0, 0 };
    /* Read CRC word */
    uint16_t crc_word = read_prom_word(7);
    uint8_t  crc_exp  = (crc_word >> 12) & 0x0F;

    words[6] = crc_word & 0x0FFF; /* serial code */
    words[7] = 0;

    uint16_t rem = 0;
    for (int w = 0; w < 8; w++) {
        rem ^= words[w];
        for (int b = 0; b < 16; b++)
            rem = (rem & 0x8000) ? (rem << 1) ^ 0x3000 : (rem << 1);
    }
    uint8_t crc_calc = (rem >> 12) & 0x0F;
    if (crc_calc != crc_exp)
        ESP_LOGW(TAG, "PROM CRC fail: calc=0x%X exp=0x%X", crc_calc, crc_exp);
    return crc_calc == crc_exp;
}

/*===========================================================================
 * Init
 *===========================================================================*/

bool ms5611_init(const ms5611_config_t *cfg) {
    g_i2c_port  = cfg->i2c_port;
    g_i2c_addr  = cfg->i2c_addr;
    g_p_osr     = cfg->pressure_osr;
    g_t_osr     = cfg->temp_osr;

    /* Configure I2C master */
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

    /* Reset */
    i2c_write_cmd(MS5611_CMD_RESET);
    esp_rom_delay_us(3000);

    /* Read PROM */
    prom_c1 = read_prom_word(1);
    prom_c2 = read_prom_word(2);
    prom_c3 = read_prom_word(3);
    prom_c4 = read_prom_word(4);
    prom_c5 = read_prom_word(5);
    prom_c6 = read_prom_word(6);

    if (!prom_crc_check()) {
        ESP_LOGE(TAG, "PROM CRC check failed");
        return false;
    }

    ESP_LOGI(TAG, "Init OK: I2C addr=0x%02X, 10-1200hPa, ~31km ceiling",
             g_i2c_addr);
    return true;
}

bool ms5611_probe(void) {
    uint16_t c1 = read_prom_word(1);
    return c1 != 0x0000 && c1 != 0xFFFF;
}

void ms5611_reset(void) {
    i2c_write_cmd(MS5611_CMD_RESET);
    esp_rom_delay_us(3000);
}
