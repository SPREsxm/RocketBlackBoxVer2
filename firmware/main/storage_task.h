/**
 * @file storage_task.h
 * @brief TF card storage task (Core 1)
 */

#ifndef STORAGE_TASK_H
#define STORAGE_TASK_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Initialize TF card and mount FAT32
 * @return true on success
 */
bool storage_task_init(void);

/**
 * @brief Open a new flight file for writing
 * @param filename_out  Buffer for generated filename (TASK_FILENAME_MAX bytes)
 * @return true on success
 */
bool storage_task_open_flight(char *filename_out);

/**
 * @brief Close current flight file and finalize header
 */
void storage_task_close_flight(void);

/**
 * @brief Get bytes written to current file
 */
uint32_t storage_task_bytes_written(void);

/**
 * @brief Get TF card free space in bytes
 */
uint64_t storage_task_free_space(void);

/** Return true if free space < 5 MB (warning threshold). */
bool storage_task_is_low_space(void);

/**
 * @brief Get list of flight files
 * @param filelist  Output buffer for file names, newline separated
 * @param maxlen    Buffer size
 * @return Number of files found
 */
int storage_task_list_files(char *filelist, size_t maxlen);

/**
 * @brief Get size of a specific file by index
 * @return File size in bytes, or 0
 */
uint32_t storage_task_file_size(int index);

/**
 * @brief Delete a file by index
 */
bool storage_task_delete_file(int index);

/**
 * @brief Read a file's data for WiFi download
 * @param index   File index
 * @param buf     Output buffer
 * @param offset  Byte offset in file
 * @param len     Bytes to read
 * @return Bytes actually read
 */
size_t storage_task_read_file(int index, uint8_t *buf, size_t offset,
                               size_t len);

#ifdef __cplusplus
}
#endif

#endif /* STORAGE_TASK_H */
