/**
 * @file icm42688.h
 * @brief ICM-42688-P 6-axis IMU driver (SPI)
 *
 * Features used:
 *  - ±16g accelerometer, ±2000dps gyroscope
 *  - 1000 Hz ODR
 *  - 2KB FIFO with interrupt
 *  - Hardware timestamping
 *
 * Datasheet: TDK ICM-42688-P
 */

#ifndef ICM42688_H
#define ICM42688_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * Register Map (partial)
 *===========================================================================*/

#define ICM_REG_DEVICE_CONFIG       0x11
#define ICM_REG_DRIVE_CONFIG        0x13
#define ICM_REG_INT_CONFIG          0x14
#define ICM_REG_FIFO_CONFIG         0x16
#define ICM_REG_TEMP_DATA1          0x1D
#define ICM_REG_ACCEL_DATA_X1       0x1F
#define ICM_REG_GYRO_DATA_X1        0x25
#define ICM_REG_PWR_MGMT0           0x4E
#define ICM_REG_GYRO_CONFIG0        0x4F
#define ICM_REG_ACCEL_CONFIG0       0x50
#define ICM_REG_FIFO_CONFIG1        0x5F
#define ICM_REG_FIFO_CONFIG2        0x60
#define ICM_REG_FIFO_CONFIG3        0x61
#define ICM_REG_INT_SOURCE0         0x65
#define ICM_REG_FIFO_COUNTH         0x70
#define ICM_REG_FIFO_COUNTL         0x71
#define ICM_REG_FIFO_DATA           0x72
#define ICM_REG_WHO_AM_I            0x75
#define ICM_REG_BANK_SEL            0x76

#define ICM_WHO_AM_I_VAL            0x47

/*===========================================================================
 * Configuration Constants
 *===========================================================================*/

typedef enum {
    ICM_ACCEL_FS_16G  = 0,   /* ±16g, 2048 LSB/g */
    ICM_ACCEL_FS_8G   = 1,   /* ±8g,  4096 LSB/g */
    ICM_ACCEL_FS_4G   = 2,   /* ±4g,  8192 LSB/g */
    ICM_ACCEL_FS_2G   = 3,   /* ±2g, 16384 LSB/g */
} icm_accel_fs_t;

typedef enum {
    ICM_GYRO_FS_2000  = 0,   /* ±2000 dps, 16.4 LSB/dps */
    ICM_GYRO_FS_1000  = 1,   /* ±1000 dps, 32.8 LSB/dps */
    ICM_GYRO_FS_500   = 2,   /* ±500 dps,  65.5 LSB/dps */
    ICM_GYRO_FS_250   = 3,   /* ±250 dps, 131.0 LSB/dps */
} icm_gyro_fs_t;

typedef enum {
    ICM_ODR_1000HZ = 6,      /* 1000 Hz */
    ICM_ODR_500HZ  = 5,
    ICM_ODR_200HZ  = 4,
    ICM_ODR_100HZ  = 3,
} icm_odr_t;

/*===========================================================================
 * Data Types
 *===========================================================================*/

typedef struct {
    int16_t accel_x;
    int16_t accel_y;
    int16_t accel_z;
    int16_t gyro_x;
    int16_t gyro_y;
    int16_t gyro_z;
    int16_t temp;
} icm_data_t;

typedef struct {
    int spi_host;
    int cs_gpio;
    icm_accel_fs_t accel_fs;
    icm_gyro_fs_t  gyro_fs;
    icm_odr_t      odr;
} icm_config_t;

/*===========================================================================
 * API
 *===========================================================================*/

/**
 * @brief Initialize ICM-42688-P
 * @param cfg  SPI bus & sensor configuration
 * @return true on success
 */
bool icm_init(const icm_config_t *cfg);

/**
 * @brief Read accelerometer + gyroscope data
 * @param data Output structure
 * @return true on success
 */
bool icm_read_data(icm_data_t *data);

/**
 * @brief Read temperature in degrees Celsius
 * @return Temperature in °C
 */
float icm_read_temp_c(void);

/**
 * @brief Check WHO_AM_I register
 * @return true if chip detected
 */
bool icm_probe(void);

/**
 * @brief Calibrate gyroscope bias. Device must be stationary.
 *        Samples 500 readings over ~0.5s, averages to compute offset.
 * @param bias_x Output: gyro X bias (LSB)
 * @param bias_y Output: gyro Y bias
 * @param bias_z Output: gyro Z bias
 * @return true on success
 */
bool icm_calibrate_gyro(int16_t *bias_x, int16_t *bias_y, int16_t *bias_z);

/**
 * @brief Put device into low-power sleep mode
 */
void icm_sleep(void);

/**
 * @brief Wake device from sleep
 */
void icm_wake(void);

/**
 * @brief Get accelerometer scale (LSB/g)
 */
uint16_t icm_get_accel_scale(void);

/**
 * @brief Get gyroscope scale (LSB/dps)
 */
float icm_get_gyro_scale(void);

#ifdef __cplusplus
}
#endif

#endif /* ICM42688_H */
