#include <stdio.h>
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "esp_log.h"

#include "util/initialize.h"
#include "util/gpio_config.h"
#include "fpga/program_fpga.h"
#include "fpga/bus/bus_cmd.h"
#include "fpga/bus/bus_queue.h"
#include "fpga/bus/bus_status.h"

static const char *TAG = "ULTRASOUND_MAIN";

// Define task stack sizes and priorities
#define CONTROL_TASK_STACK 4096
#define BUS_TASK_STACK     4096
#define CONTROL_TASK_PRIO  1
#define BUS_TASK_PRIO      2

// Define CPU cores (ESP32 has two: 0 and 1)
#define CONTROL_TASK_CORE  0
#define BUS_TASK_CORE      1

// Define the queue handles
QueueHandle_t bus_cmd_queue = NULL;
QueueHandle_t bus_status_queue = NULL;

// Forward declarations of tasks
void control_task(void *pvParams);
void bus_task(void *pvParams);

esp_err_t start_ultrasound_main(void) {
    esp_err_t ret;

    // Initialize everything
    ret = initialize_system();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Initialization failed: %s", esp_err_to_name(ret));
        return ret;
    }

    // Create the queues before creating tasks
    bus_cmd_queue = xQueueCreate(BUS_QUEUE_LENGTH, BUS_QUEUE_ITEM_SIZE);
    if (bus_cmd_queue == NULL) {
        ESP_LOGE(TAG, "Failed to create bus command queue");
        return ESP_FAIL;
    }

    bus_status_queue = xQueueCreate(BUS_STATUS_QUEUE_LENGTH, BUS_STATUS_QUEUE_ITEM_SIZE);
    if (bus_status_queue == NULL) {
        ESP_LOGE(TAG, "Failed to create bus status queue");
        return ESP_FAIL;
    }

    // Create control_task pinned to CPU 0
    xTaskCreatePinnedToCore(
        control_task, 
        "control_task", 
        CONTROL_TASK_STACK, 
        NULL, 
        CONTROL_TASK_PRIO, 
        NULL, 
        CONTROL_TASK_CORE
    );

    // Create bus_task pinned to CPU 1
    xTaskCreatePinnedToCore(
        bus_task, 
        "bus_task", 
        BUS_TASK_STACK, 
        NULL, 
        BUS_TASK_PRIO, 
        NULL, 
        BUS_TASK_CORE
    );

    ESP_LOGI(TAG, "Ultrasound main operation started successfully");
    return ESP_OK;
} 