#include <stdio.h>
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "esp_log.h"
#include "i2c/mcp4019.h"
#include "i2c/tps65400.h"
#include "i2c/pca9536.h"
#include "i2c/pcf8574.h"
#include "i2c/i2c_helper.h"
#include "ultrasound/ultrasound_cmd.h"
#include "util/command_interface.h"
#include "util/control_task.h"
#include "fpga/bus/bus_status.h"
#include "fpga/fpga_uart.h"
#include "wifi/wifi_config.h"

static const char *TAG = "ULTRASOUND_START";


esp_err_t prep_ultrasound_scan(QueueHandle_t bus_cmd_queue, QueueHandle_t bus_status_queue) {

    // Set voltage to 50V
    lm3488_set_output_voltage(31.0f);
    
    // Turn on HV power
    pca9536_set_outputs(1, 1); // HV on, LV on

    // Clear status
    bus_status_t bus_status;
    while (xQueueReceive(bus_status_queue, &bus_status, 0) == pdTRUE) {
        // Clear all pending status messages
    }

    // Start reading echo data
    ESP_LOGI(TAG, "Starting echo data reading...");
    bus_cmd_t cmd = BUS_CMD_READ_DATA;
    if (xQueueSend(bus_cmd_queue, &cmd, portMAX_DELAY) != pdTRUE) {
        ESP_LOGE(TAG, "Failed to send READ_DATA command");
        return ESP_FAIL;
    }

    // Wait for reading to start
    if (xQueueReceive(bus_status_queue, &bus_status, pdMS_TO_TICKS(500)) != pdTRUE ||
        bus_status != BUS_STATUS_READING) {
        ESP_LOGE(TAG, "Failed to start reading echo data");
        return ESP_FAIL;
    }

    return ESP_OK;

}

esp_err_t start_ultrasound_single_scan(QueueHandle_t bus_cmd_queue, QueueHandle_t bus_status_queue) {

    // Prep the ultrasound scan
    esp_err_t ret = prep_ultrasound_scan(bus_cmd_queue, bus_status_queue);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to prep ultrasound scan: %s", esp_err_to_name(ret));
        return ret;
    }

    // Send single scan command
    ESP_LOGI(TAG, "Sending START SCAN command");
    send_command(CMD_SINGLE_SCAN << 8);

    return ESP_OK;
    
} 

esp_err_t start_ultrasound_scanning(QueueHandle_t bus_cmd_queue, QueueHandle_t bus_status_queue) {

    // Prep the ultrasound scan
    esp_err_t ret = prep_ultrasound_scan(bus_cmd_queue, bus_status_queue);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to prep ultrasound scan: %s", esp_err_to_name(ret));
        return ret;
    }

    // Send continuous scan command
    ESP_LOGI(TAG, "Sending START SCAN command");
    send_command(CMD_START_SCAN << 8);

    return ESP_OK;
}
