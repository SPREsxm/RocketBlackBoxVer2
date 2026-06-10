# Rocket Black Box v2 — ESP32-S3 Firmware
cmake_minimum_required(VERSION 3.16)

# Include ESP-IDF build system
include($ENV{IDF_PATH}/tools/cmake/project.cmake)

project(rocket-black-box)

# Main application sources
set(MAIN_SOURCES
    main/main.c
    main/config_store.c
    main/sensor_task.c
    main/storage_task.c
    main/wifi_task.c
    main/ui_task.c
    main/state_machine.c
)

# Driver sources
set(DRIVER_SOURCES
    drivers/icm42688.c
    drivers/kx134.c
    drivers/mmc5983.c
    drivers/ms5611.c
    drivers/ssd1306.c
    drivers/ws2812b.c
)

# Utility sources
set(UTIL_SOURCES
    utils/crc16.c
    utils/timer.c
)

# Register the main component
idf_component_register(
    SRCS ${MAIN_SOURCES} ${DRIVER_SOURCES} ${UTIL_SOURCES}
    INCLUDE_DIRS "."
                "main"
                "drivers"
                "utils"
    REQUIRES
        driver
        esp_timer
        esp_wifi
        esp_netif
        esp_event
        nvs_flash
        fatfs
        sdmmc
        lwip
)

# Component-specific settings
target_compile_options(${COMPONENT_LIB} PRIVATE
    -Wall
    -Wextra
    -Wno-unused-parameter
    -Os
)
