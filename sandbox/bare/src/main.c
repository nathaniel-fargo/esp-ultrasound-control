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
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"


static const char *TAG = "main";

void app_main() {

    vTaskDelay(pdMS_TO_TICKS(2000));

    ESP_LOGI(TAG, "Hello, World!"); 

}