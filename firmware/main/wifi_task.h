/**
 * @file wifi_task.h
 * @brief WiFi AP mode + TCP command server
 */

#ifndef WIFI_TASK_H
#define WIFI_TASK_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/**
 * @brief Start WiFi AP mode
 * @return true on success
 */
bool wifi_task_init(void);

/**
 * @brief Stop WiFi and clean up
 */
void wifi_task_stop(void);

/**
 * @brief Check if any client is connected
 */
bool wifi_task_has_client(void);

/**
 * @brief Get number of connected clients
 */
int wifi_task_client_count(void);

#ifdef __cplusplus
}
#endif

#endif /* WIFI_TASK_H */
