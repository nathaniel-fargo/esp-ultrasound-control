#include <stdbool.h>
#include "esp_err.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "control/scan.h"
#include "cmd/cmds.h"
#include "cmd/interface.h"
#include "cmd/config.h"
#include "friends/pca9536.h"
#include "bus/read_echo_task.h"
#include "util/leds.h"
#include "wifi/socket.h"

static const char *TAG = "scan";

static bool scan_prepped = false;
static bool scan_fpga_enabled = false;

void fpga_scan_on() {
    scan_fpga_enabled = true;

    // echo_instruction_t echo_stop_inst = ECHO_INST_START;
    // if (xQueueSend(echo_instruction_queue, &echo_stop_inst, pdMS_TO_TICKS(80)) != pdTRUE) {
    //     ESP_LOGE(TAG, "Failed to send STOP instruction to echo");
    // }
}
void fpga_scan_off() {
    scan_fpga_enabled = false;

    // echo_instruction_t echo_stop_inst = ECHO_INST_STOP;
    // if (xQueueSend(echo_instruction_queue, &echo_stop_inst, pdMS_TO_TICKS(80)) != pdTRUE) {
    //     ESP_LOGE(TAG, "Failed to send STOP instruction to echo");
    // }
}
bool get_fpga_scanning() {
    return scan_fpga_enabled;
}

esp_err_t prep_scan() {

    if (scan_prepped) {
        return ESP_OK;
    }

    ESP_LOGI(TAG, "Prepping scan");

    // Turn on the high voltage
    pca9536_set_outputs(0, 1);

    // Start the bus task with the START instruction
    echo_instruction_t inst = ECHO_INST_START;
    xQueueSend(echo_instruction_queue, &inst, portMAX_DELAY);

    // send_cmd(CMD_START_SCAN, 1);

    scan_prepped = true;
    return ESP_OK;
}

esp_err_t takedown_scan() {

    ESP_LOGI(TAG, "Takedown scan");

    if (!scan_prepped) {
        return ESP_OK;
    }

    // Turn off the high voltage
    pca9536_set_outputs(0, 1);

    stop_scan_transfer();

    // wifi_clear_all_data();

    // Stop the bus task with the STOP instruction
    echo_instruction_t inst = ECHO_INST_STOP;
    xQueueSend(echo_instruction_queue, &inst, portMAX_DELAY);

    scan_prepped = false;
    return ESP_OK;
}

esp_err_t start_scan_fpga(bool continuous) {

    send_cmd(CMD_GET_TX_SPI_STATUS, 0);

    // Prepare for scanning if not already prepped
    esp_err_t ret = prep_scan();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to prepare for scanning");
        return ret;
    }
    
    // Tell bus task to start reading data
    if (continuous) {
        send_cmd(CMD_START_SCAN, 1);
    } else {
        send_cmd(CMD_SINGLE_SCAN, 1);
    }

    return ESP_OK;
}

esp_err_t start_scan_transfer() {
    // Initialize WiFi if needed
    if (!get_wifi_stream_status()) {
        esp_err_t ret = wifi_stream_init();
        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "Wifi stream not initialized");
            return ret;
        }
    }

    return wifi_set_transfer_enabled(true);
}

esp_err_t stop_scan_transfer() {
    // return wifi_set_transfer_enabled(false);
    return ESP_OK;
}

esp_err_t stop_scanning() {
    // Stop FPGA scanning
    send_cmd(CMD_STOP_SCAN, 1);

    // Take down scanning components
    takedown_scan();
    
    return ESP_OK;
}

