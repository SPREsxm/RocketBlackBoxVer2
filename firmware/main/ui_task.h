/**
 * @file ui_task.h
 * @brief User interface task - OLED display + 4 buttons
 */

#ifndef UI_TASK_H
#define UI_TASK_H

#include <stdint.h>
#include <stdbool.h>

#ifdef __cplusplus
extern "C" {
#endif

/** Initialize OLED, buttons, LED */
bool ui_task_init(void);

/** Get battery voltage estimate */
float ui_battery_voltage(void);

#ifdef __cplusplus
}
#endif

#endif /* UI_TASK_H */
