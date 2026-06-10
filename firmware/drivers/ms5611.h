/**
 * @file ms5611.h
 * @brief MS5611 barometric pressure sensor driver (I2C mode).
 *
 * Key features:
 *  - Range: 10-1200 hPa (altitude 0-31 km)
 *  - Resolution: 0.012 hPa
 *  - 24-bit pressure + 24-bit temperature ADC
 *  - Internal temperature compensation (6 factory coefficients in PROM)
 *  - I2C address: 0x76 (CSB=high) or 0x77 (CSB=low)
 *
 * Datasheet: TE Connectivity MS5611-01BA03
 */

#ifndef MS5611_H
#define MS5611_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * I2C Commands
 *===========================================================================*/

#define MS5611_CMD_RESET        0x1E
#define MS5611_CMD_READ_ADC     0x00
#define MS5611_CMD_READ_PROM    0xA0    /* + (addr << 1) */
#define MS5611_CMD_CONV_D1_256  0x40    /* Pressure  OSR=256  → 0.6ms  */
#define MS5611_CMD_CONV_D1_512  0x42    /* Pressure  OSR=512  → 1.2ms  */
#define MS5611_CMD_CONV_D1_1024 0x44    /* Pressure  OSR=1024 → 2.3ms  */
#define MS5611_CMD_CONV_D1_2048 0x46    /* Pressure  OSR=2048 → 4.6ms  */
#define MS5611_CMD_CONV_D1_4096 0x48    /* Pressure  OSR=4096 → 9.1ms  */
#define MS5611_CMD_CONV_D2_256  0x50    /* Temperature OSR=256  → 0.6ms */
#define MS5611_CMD_CONV_D2_512  0x52    /* Temperature OSR=512  → 1.2ms */
#define MS5611_CMD_CONV_D2_1024 0x54    /* Temperature OSR=1024 → 2.3ms ← recommend */
#define MS5611_CMD_CONV_D2_2048 0x56
#define MS5611_CMD_CONV_D2_4096 0x58

/*===========================================================================
 * Configuration
 *===========================================================================*/

typedef enum {
    MS5611_OSR_256  = 0,
    MS5611_OSR_512  = 1,
    MS5611_OSR_1024 = 2,
    MS5611_OSR_2048 = 3,
    MS5611_OSR_4096 = 4,
} ms5611_osr_t;

typedef struct {
    int          i2c_port;
    uint8_t      i2c_addr;
    int          sda_gpio;
    int          scl_gpio;
    ms5611_osr_t pressure_osr;
    ms5611_osr_t temp_osr;
} ms5611_config_t;

/*===========================================================================
 * Data
 *===========================================================================*/

typedef struct {
    float pressure_hpa;
    float temperature_c;
    float altitude_m;
} ms5611_data_t;

/*===========================================================================
 * API
 *===========================================================================*/

bool ms5611_init(const ms5611_config_t *cfg);
bool ms5611_read_data(ms5611_data_t *data);
float ms5611_read_temp_c(void);
void ms5611_set_sea_level_hpa(float hpa);
bool ms5611_probe(void);
void ms5611_reset(void);

#ifdef __cplusplus
}
#endif

#endif
