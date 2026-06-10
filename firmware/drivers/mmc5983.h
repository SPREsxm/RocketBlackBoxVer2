/**
 * @file mmc5983.h
 * @brief MMC5983MA 3-axis magnetometer driver (SPI)
 *
 * Features:
 *  - ±8 Gauss range, 18-bit resolution
 *  - 1000 Hz max ODR
 *  - SET/RESET degaussing
 *  - Low noise: 0.4 mGauss RMS
 *
 * Datasheet: MEMSIC MMC5983MA
 */

#ifndef MMC5983_H
#define MMC5983_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * Register Map
 *===========================================================================*/

#define MMC_REG_XOUT_0          0x00    /* X[17:10] */
#define MMC_REG_XOUT_1          0x01    /* X[9:2] */
#define MMC_REG_XOUT_2          0x06    /* X[1:0] (bits 7:6) */
#define MMC_REG_YOUT_0          0x02
#define MMC_REG_YOUT_1          0x03
#define MMC_REG_YOUT_2          0x07
#define MMC_REG_ZOUT_0          0x04
#define MMC_REG_ZOUT_1          0x05
#define MMC_REG_ZOUT_2          0x08
#define MMC_REG_STATUS          0x09
#define MMC_REG_INT_CTRL0       0x0A
#define MMC_REG_INT_CTRL1       0x0B
#define MMC_REG_INT_CTRL2       0x0C
#define MMC_REG_INT_CTRL3       0x0D
#define MMC_REG_TEMP_OUT        0x0F
#define MMC_REG_PRODUCT_ID      0x2F

#define MMC_PRODUCT_ID_VAL      0x30

/*===========================================================================
 * Configuration
 *===========================================================================*/

typedef enum {
    MMC_BW_100HZ  = 0,   /* 100 Hz measurement bandwidth */
    MMC_BW_200HZ  = 1,
    MMC_BW_400HZ  = 2,
    MMC_BW_800HZ  = 3,
} mmc_bandwidth_t;

typedef struct {
    int spi_host;
    int cs_gpio;
    mmc_bandwidth_t bandwidth;
} mmc_config_t;

/*===========================================================================
 * Data Types
 *===========================================================================*/

typedef struct {
    int32_t mag_x;    /* 18-bit raw, ±131072 = ±8 Gauss */
    int32_t mag_y;
    int32_t mag_z;
    float   temp_c;
} mmc_data_t;

/*===========================================================================
 * API
 *===========================================================================*/

/**
 * @brief Initialize MMC5983MA
 * @param cfg  SPI bus & sensor configuration
 * @return true on success
 */
bool mmc_init(const mmc_config_t *cfg);

/**
 * @brief Read magnetic field data
 * @param data Output structure (18-bit raw)
 * @return true on success
 */
bool mmc_read_data(mmc_data_t *data);

/**
 * @brief Read measurement complete flag
 */
bool mmc_measurement_ready(void);

/**
 * @brief Perform SET/RESET degaussing cycle (call periodically)
 */
void mmc_set_reset(void);

/**
 * @brief Probe device ID
 */
bool mmc_probe(void);

/**
 * @brief Enter low-power mode
 */
void mmc_sleep(void);

#ifdef __cplusplus
}
#endif

#endif /* MMC5983_H */
