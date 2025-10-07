/////////////////////////////////////////////////////////////////////////////////////////
// 
// main.c
//
// Main file for the microcontroller ultrasound control system.
// 
// Copyright (c) 2024 aloe. 
//
// Engineer: Nathaniel Fargo
// Project: Ultrasound Control System v0.3.0
// Date: 2024-12-19
// 
/////////////////////////////////////////////////////////////////////////////////////////

#include <stdio.h>
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "control/init.h"
#include "control/system.h"
#include "cmd/config.h"
#include "esp_log.h"
#include "util/tx_temp.h"
#include "wifi/socket.h"

#define portCONFIGURE_TIMER_FOR_RUN_TIME_STATS() // init timer
#define portGET_RUN_TIME_COUNTER_VALUE()         // read timer value

static const char *TAG = "main";

void app_main() {

    vTaskDelay(pdMS_TO_TICKS(250));

    ultrasound_config_t config = {
        .scan_depth = 31,
        .scan_fov = 90,
        .scan_resolution = 63,
        .sample_rate = 6,
        .max_fps = 10,
        .image_processing = 0,
        .tx_config = 0x80,
        .tx_bf_config = 0x28,
        .tx_reset = 0,
        .bus_config = 0x20,
        .voltage = 30,
    };
    
    // /* normal init
    init_config_t init_config = {
        .init_shutdown = true,
        .init_gpio = true,
        .init_i2c = true,
        .init_hv = false,
        .init_wifi = true,
        .enforce_wifi = false,      // Set to true to enforce device connectivity
        .init_uart = true,
        .init_bus_stream = true, 
        .init_filesystem = true, 
        .init_fpga = false,         // will be done in system start 
        .init_ctrl = true
    };
    // */

    /* HV testing
    init_config_t init_config = {
        .init_shutdown = true,
        .init_gpio = true,
        .init_i2c = true,
        .init_hv = true,
        .init_wifi = false,
        .enforce_wifi = false,  // Not enforcing WiFi connectivity
        .init_uart = false,
        .init_bus_stream = false,
        .init_filesystem = false,
        .init_fpga = false, // will be done in system start
        .init_ctrl = false,
        .voltage = 30,
        .scan_depth = 31,
        .scan_fov = 90,
        .scan_resolution = 63,
        .sample_rate = 6,
    };
    // */

    esp_err_t err = init_system(&init_config);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to initialize system: %s", esp_err_to_name(err));
        return;
    }
    set_config(&config);

    // Print current ultrasound configuration
    ESP_LOGI(TAG, "Current ultrasound configuration:");
    ESP_LOGI(TAG, "Voltage: %.1fV, Scan depth: %lu, FOV: %u°, Resolution: %u, Sample rate: %.1f MSps",
             config_get_voltage(), config_get_scan_depth(), config_get_scan_fov(),
             config_get_scan_resolution(), config_get_sample_rate());

    while (1) {
        vTaskDelay(pdMS_TO_TICKS(7500));
        tx_temp_print_stats(false);
        ESP_LOGI(TAG, "Heap memory: %lu bytes", esp_get_minimum_free_heap_size());
        ESP_LOGI(TAG, "...");
        char buffer[1024];
        vTaskGetRunTimeStats(buffer);
        printf("Task runtime stats:\n%s\n", buffer);
    }

}