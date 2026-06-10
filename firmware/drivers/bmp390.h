/**
 * @file bmp390.h
 * @brief BMP390 barometric pressure sensor driver (I2C)
 *
 * Features:
 *  - 300-1250 hPa range
 *  - ±0.5 hPa relative accuracy
 *  - 200 Hz max ODR (sufficient for altitude)
 *  - Temperature compensation built-in
 *
 * Datasheet: Bosch BMP390
 */

#ifndef BMP390_H
#define BMP390_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * Register Map
 *===========================================================================*/

#define BMP_REG_CHIP_ID         0x00
#define BMP_REG_ERR_REG         0x02
#define BMP_REG_STATUS          0x03
#define BMP_REG_DATA_0          0x04    /* Pressure MSB */
#define BMP_REG_DATA_1          0x05
#define BMP_REG_DATA_2          0x06
#define BMP_REG_DATA_3          0x07    /* Temp MSB */
#define BMP_REG_DATA_4          0x08
#define BMP_REG_DATA_5          0x09
#define BMP_REG_EVENT           0x10
#define BMP_REG_INT_STATUS      0x11
#define BMP_REG_FIFO_LENGTH     0x13
#define BMP_REG_FIFO_DATA       0x14
#define BMP_REG_FIFO_WTM        0x15
#define BMP_REG_FIFO_CONFIG1    0x17
#define BMP_REG_FIFO_CONFIG2    0x18
#define BMP_REG_INT_CTRL        0x19
#define BMP_REG_IF_CONF         0x1A
#define BMP_REG_PWR_CTRL        0x1B
#define BMP_REG_OSR             0x1C
#define BMP_REG_ODR             0x1D
#define BMP_REG_CONFIG          0x1F
#define BMP_REG_CALIB_DATA      0x31    /* 21 bytes calibration */
#define BMP_REG_CMD             0x7E

#define BMP_CHIP_ID_VAL         0x60

/*===========================================================================
 * Configuration
 *===========================================================================*/

typedef enum {
    BMP_ODR_200HZ = 0x00,
    BMP_ODR_100HZ = 0x01,
    BMP_ODR_50HZ  = 0x02,
    BMP_ODR_25HZ  = 0x03,
    BMP_ODR_12_5HZ = 0x04,
} bmp_odr_t;

typedef enum {
    BMP_OSR_1X  = 0,     /* Ultra-low power */
    BMP_OSR_2X  = 1,
    BMP_OSR_4X  = 2,     /* Standard resolution */
    BMP_OSR_8X  = 3,
    BMP_OSR_16X = 4,
    BMP_OSR_32X = 5,     /* High resolution */
} bmp_osr_t;

typedef enum {
    BMP_IIR_OFF = 0,
    BMP_IIR_2   = 1,
    BMP_IIR_4   = 2,
    BMP_IIR_8   = 3,
    BMP_IIR_16  = 4,
    BMP_IIR_32  = 5,
} bmp_iir_t;

typedef struct {
    int i2c_port;
    uint8_t i2c_addr;
    int sda_gpio;
    int scl_gpio;
    bmp_odr_t odr;
    bmp_osr_t pressure_osr;
    bmp_osr_t temp_osr;
    bmp_iir_t iir_filter;
} bmp_config_t;

/*===========================================================================
 * Data Types
 *===========================================================================*/

typedef struct {
    float pressure_hpa;     /* hPa */
    float temperature_c;    /* °C */
    float altitude_m;       /* Meters (sea-level reference) */
} bmp_data_t;

/*===========================================================================
 * API
 *===========================================================================*/

/**
 * @brief Initialize BMP390
 * @param cfg  I2C & sensor configuration
 * @return true on success
 */
bool bmp_init(const bmp_config_t *cfg);

/**
 * @brief Read pressure + temperature + altitude
 * @param data  Output structure
 * @return true on success
 */
bool bmp_read_data(bmp_data_t *data);

/**
 * @brief Read just temperature
 */
float bmp_read_temp_c(void);

/**
 * @brief Set sea-level reference pressure for altitude calculation
 * @param hpa  Sea-level pressure (default 1013.25)
 */
void bmp_set_sea_level_hpa(float hpa);

/**
 * @brief Probe chip ID
 */
bool bmp_probe(void);

/**
 * @brief Enter sleep mode
 */
void bmp_sleep(void);

/**
 * @brief Software reset
 */
void bmp_reset(void);

#ifdef __cplusplus
}
#endif

#endif /* BMP390_H */
