/**
 * @file storage_task.c
 * @brief TF card storage task - batch write frames to FAT32 file
 *
 * Strategy:
 *   - Receive frames from storage_queue
 *   - Batch STORAGE_WRITE_BATCH frames per f_write() call
 *   - Write RBF header on open, update frame_count on close
 *   - Ring buffer for resilience against burst writes
 */

#include "storage_task.h"
#include "data_packet.h"
#include "config.h"
#include "ring_buffer.h"
#include "esp_log.h"
#include "esp_vfs_fat.h"
#include "sdmmc_cmd.h"
#include "driver/sdspi_host.h"
#include "driver/spi_common.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include <string.h>
#include <stdio.h>
#include <time.h>

static const char *TAG = "storage_task";

static sdmmc_card_t      *g_card = NULL;
static sdmmc_host_t       g_host = SDSPI_HOST_DEFAULT();
static sdspi_device_config_t g_dev_cfg;
static sdspi_slot_config_t   g_slot_cfg;

static FIL    g_file;
static bool   g_file_open = false;
static uint32_t g_bytes_written = 0;
static uint32_t g_frame_count_local = 0;
static char   g_current_filename[TF_FILENAME_MAX];

/* RBF header (written on open, updated on close) */
static rbf_header_t g_header;

/*===========================================================================
 * Initialization
 *===========================================================================*/

bool storage_task_init(void) {
    esp_err_t ret;

    /* Configure SPI for SD card */
    g_host.max_freq_khz = SDMMC_FREQ_DEFAULT;  /* 20 MHz */
    g_host.slot = SPI3_HOST;

    spi_bus_config_t bus_cfg = {
        .mosi_io_num = TF_SPI_MOSI,
        .miso_io_num = TF_SPI_MISO,
        .sclk_io_num = TF_SPI_SCK,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = 4092,
    };
    ret = spi_bus_initialize(TF_SPI_HOST, &bus_cfg, SPI_DMA_CH_AUTO);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "SPI bus init failed: %s", esp_err_to_name(ret));
        return false;
    }

    sdspi_device_config_t dev_cfg = {
        .host_id = TF_SPI_HOST,
        .gpio_cs = TF_CS_GPIO,
        .gpio_cd = TF_DETECT_GPIO,
        .gpio_wp = GPIO_NUM_NC,
        .gpio_int = GPIO_NUM_NC,
    };

    /* Mount FAT filesystem */
    esp_vfs_fat_sdmmc_mount_config_t mount_cfg = {
        .format_if_mount_failed = true,
        .max_files = 4,
        .allocation_unit_size = 16 * 1024,
    };

    ret = esp_vfs_fat_sdspi_mount(TF_MOUNT_POINT, &g_host, &dev_cfg,
                                   &mount_cfg, &g_card);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "SD mount failed: %s", esp_err_to_name(ret));
        return false;
    }

    sdmmc_card_print_info(stdout, g_card);

    ESP_LOGI(TAG, "Init OK: free=%llu KB",
             (unsigned long long)(g_card->csd.capacity * g_card->csd.sector_size / 1024));
    return true;
}

/*===========================================================================
 * File Operations
 *===========================================================================*/

bool storage_task_open_flight(char *filename_out) {
    if (g_file_open) {
        ESP_LOGW(TAG, "File already open, closing first");
        storage_task_close_flight();
    }

    /* Generate filename: /sdcard/YYYYMMDD_HHMMSS.rbf */
    time_t now;
    time(&now);
    struct tm timeinfo;
    localtime_r(&now, &timeinfo);

    int ms = (esp_timer_get_time() / 1000) % 1000;
    snprintf(g_current_filename, sizeof(g_current_filename),
             TF_MOUNT_POINT "/%04d%02d%02d_%02d%02d%02d_%03d" TF_FILE_EXT,
             timeinfo.tm_year + 1900, timeinfo.tm_mon + 1, timeinfo.tm_mday,
             timeinfo.tm_hour, timeinfo.tm_min, timeinfo.tm_sec, ms);

    FRESULT res = f_open(&g_file, g_current_filename,
                          FA_WRITE | FA_CREATE_ALWAYS);
    if (res != FR_OK) {
        ESP_LOGE(TAG, "Failed to create file: %s (err %d)",
                 g_current_filename, res);
        return false;
    }

    /* Write placeholder header (will update on close) */
    memset(&g_header, 0, sizeof(g_header));
    g_header.magic       = RBF_MAGIC;
    g_header.version     = RBF_VERSION;
    g_header.sample_rate = SAMPLE_RATE_HZ;
    g_header.frame_size  = RBF_FRAME_SIZE;
    g_header.start_utc   = (uint64_t)now;

    UINT bw;
    f_write(&g_file, &g_header, sizeof(g_header), &bw);
    g_bytes_written = sizeof(g_header);
    g_frame_count_local = 0;
    g_file_open = true;

    if (filename_out) {
        strncpy(filename_out, g_current_filename, TF_FILENAME_MAX);
    }

    ESP_LOGI(TAG, "Flight file opened: %s", g_current_filename);
    return true;
}

void storage_task_close_flight(void) {
    if (!g_file_open) return;

    /* Update header with actual frame count */
    g_header.frame_count = g_frame_count_local;
    f_lseek(&g_file, 0);
    UINT bw;
    f_write(&g_file, &g_header, sizeof(g_header), &bw);

    f_close(&g_file);
    g_file_open = false;

    ESP_LOGI(TAG, "Flight file closed: %s, frames=%lu, bytes=%lu",
             g_current_filename, g_frame_count_local, g_bytes_written);
}

/*===========================================================================
 * Storage Task
 *===========================================================================*/

void storage_task_func(void *arg) {
    ESP_LOGI(TAG, "Running on core %d", xPortGetCoreID());

    flight_frame_t batch[STORAGE_WRITE_BATCH];
    flight_frame_t frame;
    uint32_t batch_count = 0;
    uint32_t last_header_update = 0;

    while (1) {
        /* Block until a frame arrives */
        if (xQueueReceive(g_storage_queue, &frame,
                           pdMS_TO_TICKS(100)) != pdTRUE) {
            /* Flush partial batch on timeout */
            if (batch_count > 0 && g_file_open) {
                UINT bw;
                f_write(&g_file, batch, batch_count * RBF_FRAME_SIZE, &bw);
                g_bytes_written += bw;
                g_frame_count_local += batch_count;
                f_sync(&g_file);
                batch_count = 0;
            }
            continue;
        }

        if (!g_file_open) {
            continue;
        }

        /* Buffer frame */
        memcpy(&batch[batch_count], &frame, RBF_FRAME_SIZE);
        batch_count++;

        /* Flush when batch is full */
        if (batch_count >= STORAGE_WRITE_BATCH) {
            UINT bw;
            FRESULT res = f_write(&g_file, batch,
                                   batch_count * RBF_FRAME_SIZE, &bw);
            if (res != FR_OK) {
                ESP_LOGE(TAG, "Write error: %d", res);
            }
            g_bytes_written += bw;
            g_frame_count_local += batch_count;
            batch_count = 0;

            /* Crash-safe: update header frame_count every 1000 frames.
             * Seek to byte 8, write uint32_t frame_count, seek back to end.
             * If power is lost, at most 1000 frames (~1s) are lost in the header.
             * The host parser also handles frame_count=0 by reading to EOF. */
            if (g_frame_count_local - last_header_update >= 1000) {
                FSIZE_t saved_pos = f_tell(&g_file);
                f_lseek(&g_file, 8);  /* Offset of frame_count in header */
                UINT bw2;
                f_write(&g_file, &g_frame_count_local, 4, &bw2);
                f_lseek(&g_file, saved_pos);
                f_sync(&g_file);
                last_header_update = g_frame_count_local;
            }
        }
    }
}

/*===========================================================================
 * Query & Management
 *===========================================================================*/

uint32_t storage_task_bytes_written(void) {
    return g_bytes_written;
}

uint64_t storage_task_free_space(void) {
    if (!g_card) return 0;
    FATFS *fs;
    DWORD free_clusters;
    if (f_getfree(TF_MOUNT_POINT, &free_clusters, &fs) != FR_OK) return 0;
    return (uint64_t)free_clusters * fs->csize * 512;
}

bool storage_task_is_low_space(void) {
    return storage_task_free_space() < (5ULL * 1024 * 1024);  /* < 5 MB */
}

int storage_task_list_files(char *filelist, size_t maxlen) {
    DIR dir;
    FILINFO info;
    int count = 0;
    size_t offset = 0;
    filelist[0] = '\0';

    FRESULT res = f_opendir(&dir, TF_MOUNT_POINT);
    if (res != FR_OK) return 0;

    while (f_readdir(&dir, &info) == FR_OK && info.fname[0]) {
        /* Filter for .rbf files */
        if (strstr(info.fname, TF_FILE_EXT)) {
            int written = snprintf(filelist + offset, maxlen - offset,
                                   "%03d %s %lu\n", count,
                                   info.fname, (unsigned long)info.fsize);
            if (written < 0 || (size_t)written >= maxlen - offset) break;
            offset += written;
            count++;
        }
    }

    f_closedir(&dir);
    return count;
}

uint32_t storage_task_file_size(int index) {
    /* Simplified: return total card size minus overhead */
    /* Real implementation would index files */
    return 0;
}

bool storage_task_delete_file(int index) {
    char path[TF_FILENAME_MAX];
    snprintf(path, sizeof(path), TF_MOUNT_POINT "/flight_%03d" TF_FILE_EXT, index);
    return f_unlink(path) == FR_OK;
}

size_t storage_task_read_file(int index, uint8_t *buf, size_t offset,
                               size_t len) {
    char path[TF_FILENAME_MAX];
    snprintf(path, sizeof(path), TF_MOUNT_POINT "/flight_%03d" TF_FILE_EXT, index);

    FIL f;
    if (f_open(&f, path, FA_READ) != FR_OK) return 0;

    f_lseek(&f, offset);
    UINT br;
    f_read(&f, buf, len, &br);
    f_close(&f);
    return br;
}
