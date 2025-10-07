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
#include "esp_log.h"

#include "wifi/wifi_test.h"
#include "util/hv_test.h"
#include "ultrasound/ultrasound_main.h"
#include "util/initialize.h"
#include "fpga/bus/bus_test.h"
#include "wifi/wifi_config.h"
#include "fpga/bus/bus_read_echo.h"

static const char *TAG = "MAIN";

void app_main() {
    // Wait a bit for system to stabilize
    vTaskDelay(pdMS_TO_TICKS(100));

    esp_err_t ret;

    // Uncomment ONE of these sections to select the operation mode:

    // 1. WiFi Test Mode
    /*
    ESP_LOGI(TAG, "Starting WiFi test mode...");
    ret = start_wifi_test();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "WiFi test initialization failed: %s", esp_err_to_name(ret));
        return;
    }
    // */

    // 2. HV Power Supply Test Mode
    /*
    ESP_LOGI(TAG, "Starting HV test mode...");
    ret = start_hv_test();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "HV test initialization failed: %s", esp_err_to_name(ret));
        return;
    }
    // */

    // 3. Normal Ultrasound Operation Mode with WiFi AP
    // /*
    ret = start_ultrasound_main();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Ultrasound main initialization failed: %s", esp_err_to_name(ret));
        return;
    }
    
    // */

    // 4. Minimal Initialization Mode
    /*
    ret = initialize_minimal();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Initialization failed: %s", esp_err_to_name(ret));
        return;
    }
    // */

    // 5. Bus Test Mode
    /*
    vTaskDelay(pdMS_TO_TICKS(1000));
    ESP_LOGI(TAG, "Starting bus test mode...");
    bus_test();
    // */

    // 6. WiFi AP Test Mode with Echo Data
    /*

    initialize_minimal();
    
    ESP_LOGI(TAG, "Starting WiFi AP test mode with echo data...");
    ret = wifi_init_ap_with_socket();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "WiFi AP initialization failed: %s", esp_err_to_name(ret));
        return;
    }
    
    // Start echo data task
    xTaskCreate(bus_read_echo_data_task, "echo_data_task", 4096, NULL, 5, NULL);
    // */
}