/**
 * @file crc16.h
 * @brief CRC-16/CCITT lookup-table implementation (fast path)
 *
 * Polynomial: x^16 + x^12 + x^5 + 1 (0x1021)
 */

#ifndef CRC16_H
#define CRC16_H

#include <stdint.h>
#include <stddef.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Compute CRC-16/CCITT (table-driven)
 * @param data  Input bytes
 * @param len   Byte count
 * @return 16-bit CRC
 */
uint16_t crc16_compute(const uint8_t *data, size_t len);

/**
 * @brief Verify data against appended CRC
 * @param data  Input bytes (including 2-byte CRC at end)
 * @param len   Total byte count including CRC
 * @return true if CRC matches
 */
bool crc16_verify(const uint8_t *data, size_t len);

#ifdef __cplusplus
}
#endif

#endif /* CRC16_H */
