/**
 * @file kx134.h
 * @brief KX134-1211 ±64g 3-axis accelerometer driver (SPI)
 *
 * Key features:
 *  - ±8/±16/±32/±64g programmable range
 *  - Up to 25600 Hz ODR
 *  - 860-byte internal FIFO
 *  - Low noise: 130 μg/√Hz
 *  - Shock survival: 5000g
 *
 * We use ±64g for rocket flight, ±8g for ground orientation (AHRS).
 * Switching range mid-flight is possible via SPI command.
 *
 * Datasheet: Kionix KX134-1211
 */

#ifndef KX134_H
#define KX134_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/*===========================================================================
 * Register Map
 *===========================================================================*/

#define KX134_REG_MAN_ID        0x00    /* Manufacturer ID (0x46 for Kionix) */
#define KX134_REG_PART_ID       0x01    /* Part ID (0x46 for KX134-1211) */
#define KX134_REG_XADP_L        0x02    /* X acceleration low byte */
#define KX134_REG_XADP_H        0x03    /* X acceleration high byte */
#define KX134_REG_YADP_L        0x04
#define KX134_REG_YADP_H        0x05
#define KX134_REG_ZADP_L        0x06
#define KX134_REG_ZADP_H        0x07
#define KX134_REG_XOUT_L        0x08    /* X output low (after filtering) */
#define KX134_REG_XOUT_H        0x09
#define KX134_REG_YOUT_L        0x0A
#define KX134_REG_YOUT_H        0x0B
#define KX134_REG_ZOUT_L        0x0C
#define KX134_REG_ZOUT_H        0x0D
#define KX134_REG_COTR          0x12    /* Command/Output Control */
#define KX134_REG_WHO_AM_I      0x13
#define KX134_REG_TSCP          0x14    /* Time stamp counter */
#define KX134_REG_TSPP          0x15
#define KX134_REG_INS1          0x16    /* Interrupt source 1 */
#define KX134_REG_INS2          0x17
#define KX134_REG_STATUS_REG    0x18
#define KX134_REG_INT_REL       0x1A
#define KX134_REG_CNTL1         0x1B    /* Control 1: operating mode, ODR */
#define KX134_REG_CNTL2         0x1C    /* Control 2: range, resolution */
#define KX134_REG_CNTL3         0x1D    /* Control 3: ODR fine, averaging */
#define KX134_REG_CNTL4         0x1E    /* Control 4: interrupt config */
#define KX134_REG_CNTL5         0x1F    /* Control 5: interrupt polarity */
#define KX134_REG_CNTL6         0x20    /* Control 6: interrupt pin select */
#define KX134_REG_ODCNTL        0x21    /* Output data control */
#define KX134_REG_INC1          0x22    /* Interrupt control 1 */
#define KX134_REG_INC2          0x23
#define KX134_REG_INC3          0x24
#define KX134_REG_INC4          0x25
#define KX134_REG_INC5          0x26
#define KX134_REG_INC6          0x27
#define KX134_REG_BUF_CNTL1     0x3A    /* Buffer control */
#define KX134_REG_BUF_CNTL2     0x3B
#define KX134_REG_BUF_STATUS_1  0x3C
#define KX134_REG_BUF_STATUS_2  0x3D
#define KX134_REG_BUF_CLEAR     0x3E
#define KX134_REG_BUF_READ      0x3F    /* Buffer output read */

#define KX134_MAN_ID_VAL        0x46
#define KX134_PART_ID_VAL       0x46

/*===========================================================================
 * Configuration Constants
 *===========================================================================*/

typedef enum {
    KX134_RANGE_8G  = 0x00,   /* ±8g,  4096 counts/g */
    KX134_RANGE_16G = 0x01,   /* ±16g, 2048 counts/g */
    KX134_RANGE_32G = 0x02,   /* ±32g, 1024 counts/g */
    KX134_RANGE_64G = 0x03,   /* ±64g,  512 counts/g */
} kx134_range_t;

typedef enum {
    KX134_ODR_0_78HZ   = 0x00,
    KX134_ODR_1_56HZ   = 0x01,
    KX134_ODR_3_12HZ   = 0x02,
    KX134_ODR_6_25HZ   = 0x03,
    KX134_ODR_12_5HZ   = 0x04,
    KX134_ODR_25HZ     = 0x05,
    KX134_ODR_50HZ     = 0x06,
    KX134_ODR_100HZ    = 0x07,
    KX134_ODR_200HZ    = 0x08,
    KX134_ODR_400HZ    = 0x09,
    KX134_ODR_800HZ    = 0x0A,
    KX134_ODR_1600HZ   = 0x0B,
    KX134_ODR_3200HZ   = 0x0C,
    KX134_ODR_6400HZ   = 0x0D,
    KX134_ODR_12800HZ  = 0x0E,
    KX134_ODR_25600HZ  = 0x0F,
} kx134_odr_t;

typedef enum {
    KX134_MODE_STANDBY = 0x00,
    KX134_MODE_OPERATE = 0x80,
} kx134_mode_t;

typedef enum {
    KX134_RES_HIGH = 0x00,     /* High resolution mode (16-bit) */
    KX134_RES_LOW  = 0x40,    /* Low power mode (8-bit) */
} kx134_res_t;

typedef enum {
    KX134_AVG_NO   = 0x00,    /* No averaging (highest ODR) */
    KX134_AVG_2X   = 0x01,    /* 2-sample average */
    KX134_AVG_4X   = 0x02,
    KX134_AVG_8X   = 0x03,
    KX134_AVG_16X  = 0x04,
    KX134_AVG_32X  = 0x05,
    KX134_AVG_64X  = 0x06,
    KX134_AVG_128X = 0x07,
} kx134_avg_t;

/*===========================================================================
 * Data Types
 *===========================================================================*/

typedef struct {
    int16_t accel_x;
    int16_t accel_y;
    int16_t accel_z;
} kx134_data_t;

typedef struct {
    int          spi_host;
    int          cs_gpio;
    kx134_range_t range;
    kx134_odr_t   odr;
    kx134_res_t   resolution;
    kx134_avg_t   averaging;
} kx134_config_t;

/*===========================================================================
 * API
 *===========================================================================*/

/**
 * @brief Initialize KX134-1211
 * @param cfg  SPI bus & sensor config
 * @return true on success
 */
bool kx134_init(const kx134_config_t *cfg);

/**
 * @brief Read 3-axis acceleration data (SPI burst read, ~50 μs @ 40 MHz)
 * @param data  Output: raw acceleration (int16, ±32768 = ±range)
 * @return true on success
 */
bool kx134_read_data(kx134_data_t *data);

/**
 * @brief Switch measurement range mid-flight
 * @param range  New range setting
 *
 * Use case: ±8g for ground orientation (0.24 mg/LSB),
 *          ±64g for rocket flight (2 mg/LSB).
 */
bool kx134_set_range(kx134_range_t range);

/**
 * @brief Probe WHO_AM_I register
 * @return true if KX134 detected
 */
bool kx134_probe(void);

/** @brief Calibrate accelerometer offset (device must be flat, Z=1g). */
bool kx134_calibrate(int16_t *off_x, int16_t *off_y, int16_t *off_z);

/**
 * @brief Put device into standby mode
 */
void kx134_standby(void);

/**
 * @brief Wake device into operating mode
 */
void kx134_operate(void);

/**
 * @brief Get current LSB-to-g scale factor
 * @return counts per g (e.g., 512 for ±64g range)
 */
uint16_t kx134_get_scale(void);

#ifdef __cplusplus
}
#endif

#endif /* KX134_H */
