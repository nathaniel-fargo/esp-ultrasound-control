#include "esp_err.h"
#include "esp_log.h"
#include "esp_system.h"
#include "cmd/uart.h"
#include "cmd/cmds.h"
#include "cmd/config.h"
#include "bus/write_bf_task.h"
// #include "bus/read_echo_task.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/task.h"
#include "control/task.h"
#include "control/scan.h"
#include "util/tx_temp.h"
#include <inttypes.h>

static const char *TAG = "cmds";

static uint16_t echo_error_counter = 0;

static uint8_t tx_custom_reg_addr = 0;
static int8_t tx_custom_reg_data_idx = -1;
static uint32_t tx_custom_reg_data = 0;
static uint8_t tx_custom_reg_recursion_attempts = 0;

esp_err_t send_cmd(const uint8_t header, const uint8_t data) {

    if (header == CMD_GET_TX_CUSTOM_STATUS) {
        if (tx_custom_reg_data_idx == -1) {
            tx_custom_reg_addr = data;
            tx_custom_reg_data = 0;
            tx_custom_reg_recursion_attempts = 0;
            tx_custom_reg_data_idx = 0;
        } else {
            vTaskDelay(pdMS_TO_TICKS(50));
            tx_custom_reg_recursion_attempts++;
            if (tx_custom_reg_recursion_attempts >= 3) {
                // ESP_LOGE(TAG, "TX Custom Status recursion limit reached");
                tx_custom_reg_data_idx = -1;
                return ESP_FAIL;
            }
            return send_cmd(header, data);
        }
    }

    // Send command to FPGA
    return send_uart_cmd(header << 8 | data);
}

esp_err_t handle_cmd (const uint8_t header, const uint8_t data) {
    // print command in hex
    // ESP_LOGI(TAG, "Received command: 0x%04X", header << 8 | data);
    uint16_t cmd = header << 8 | data;
    switch (header) {
        case 0x00:
            ESP_LOGI(TAG, "Empty command received");
            break;
        case CMD_RESET_SYSTEM:
            ESP_LOGI(TAG, "Resetting system...");
            vTaskDelay(pdMS_TO_TICKS(250));
            esp_restart();
            break;
        case CMD_START_SCAN:
            ESP_LOGI(TAG, "FPGA scanning started");
            fpga_scan_on();
            break;
        case CMD_IMAGE_SCAN_START:
            ESP_LOGI(TAG, "FPGA image started");
            control_instruction_t ctrl_start_inst = CTRL_INST_FPGA_SCAN_STARTED;
            xQueueSend(control_instruction_queue, &ctrl_start_inst, 0);
            break;
        case CMD_STOP_SCAN:
            ESP_LOGI(TAG, "FPGA scanning stopped");
            fpga_scan_off();
            break;
        case CMD_IMAGE_SCAN_END:
            ESP_LOGI(TAG, "FPGA image completed");
            control_instruction_t end_inst = CTRL_INST_FPGA_SCAN_COMPLETED;
            xQueueSend(control_instruction_queue, &end_inst, 0);
            break;
        case CMD_GET_SCAN_DEPTH:
            cmd_get_scan_depth();
            break;
        case CMD_GET_SCAN_FOV:
            cmd_get_scan_fov();
            break;
        case CMD_GET_SCAN_RESOLUTION:
            cmd_get_scan_resolution();
            break;
        case CMD_GET_SAMPLE_RATE:
            cmd_get_sample_rate();
            break;
        case CMD_GET_IMAGE_PROCESSING:
            cmd_get_image_processing();
            break;
        case CMD_GET_ADC_SPI_STATUS:
            ESP_LOGI(TAG, "ADC SPI Status: 0x%02X", data);
            break;
        case CMD_REQUEST_BF_DATA:
            if (data & 0x01) {
                ESP_LOGI(TAG, "Requesting tx beamform data");
                bf_inst_type_t bf_inst = BF_INST_REQUEST;
                xQueueSend(bf_queue, &bf_inst, 0);
            } else {
                ESP_LOGI(TAG, "Stopping tx beamform data");
                bf_inst_type_t bf_inst = BF_INST_STOP;
                xQueueSend(bf_queue, &bf_inst, 0);
            }
            break;
        case CMD_GET_TX_CONFIG:
            cmd_get_tx_config();
            break;
        case CMD_GET_TX_BF_CONFIG:
            cmd_get_tx_bf_config();
            break;
        case CMD_SET_TX_RESET:
            cmd_set_tx_reset(data);
            break;
        case CMD_GET_TX_RESET:
            cmd_get_tx_reset();
            break;
        case CMD_GET_TX_SPI_STATUS:
            if (data) {
                if (data == 0x20) {
                    ESP_LOGI(TAG, "TX SPI Status: 0x%02X", data);
                } else {
                    send_cmd(CMD_RESET_ERRORS, 0x00);
                    ESP_LOGI(TAG, "TX SPI Status (resetting): 0x%02X", data);
                } 
            } else {
                // ESP_LOGI(TAG, "empty tx spi status");
            }
            break;
        case CMD_GET_TX_CUSTOM_STATUS:
            if (tx_custom_reg_data_idx == -1) {
                tx_custom_reg_data_idx = 0;
                tx_custom_reg_addr = 0xFF;
            }

            // least significant byte first
            tx_custom_reg_data = (data << (8 * tx_custom_reg_data_idx)) | tx_custom_reg_data;
            tx_custom_reg_data_idx++;
            if (tx_custom_reg_data_idx == 4) {
                if (tx_custom_reg_addr == 0x64) {
                    tx_temp_save(tx_custom_reg_data);
                } else if (tx_custom_reg_addr == 0x6C) {
                    if (!(tx_custom_reg_data & 0x0010000)) {
                        ESP_LOGI(TAG, "TX No Clock Error");
                    }
                } else if (tx_custom_reg_addr == 0x78) {
                    if (tx_custom_reg_data & 0x4) {
                        ESP_LOGI(TAG, "TX BF SYNC Error: Lowering voltage and calling reset");
                        esp_err_t ret = config_set_voltage(config_get_voltage() - 5);
                        if (ret != ESP_OK) {
                            ESP_LOGE(TAG, "Failed to lower voltage: %s", esp_err_to_name(ret));
                        }
                        ret = send_cmd(CMD_GET_TX_RESET, 0x81);
                        if (ret != ESP_OK) {
                            ESP_LOGE(TAG, "Failed to send reset command: %s", esp_err_to_name(ret));
                        }
                    }
                } else {
                    ESP_LOGI(TAG, "TX Custom Status: 0x%08" PRIx32 ", addr: 0x%02X", tx_custom_reg_data, tx_custom_reg_addr);
                }
                tx_custom_reg_data_idx = -1;
                tx_custom_reg_data = 0;
                tx_custom_reg_addr = 0x00;
            }
            break;
        case CMD_SET_BUS_CONFIG:
            ESP_LOGE(TAG, "Bus Config Instruction [ignored]: 0x%02X", data);
            break;
        case CMD_GET_USB_STATUS:
            ESP_LOGI(TAG, "USB Status: 0x%02X", data);
            break;
        case CMD_GET_WIRELESS_STATUS:
            ESP_LOGI(TAG, "Wireless Status: 0x%02X", data);
            break;
        case CMD_SET_VOLTAGE:
            ESP_LOGE(TAG, "Voltage Instruction [ignored]: 0x%02X", data);
            break;
        case CMD_GET_VOLTAGE:
            cmd_get_voltage(NULL);
            break;
        case CMD_POWER_DOWN_CORE:
            ESP_LOGE(TAG, "Power Down Core Instruction [ignored]: 0x%02X", data);
            break;
        case CMD_POWER_UP_CORE:
            ESP_LOGE(TAG, "Power Up Core Instruction [ignored]: 0x%02X", data);
            break;
        case CMD_GET_CORE_STATUS:
            if (data == 0x00) {
                ESP_LOGI(TAG, "Core sleeping...");
            } else {
                // pull temp if not in pdn state
                tx_temp_get(); 
                ESP_LOGI(TAG, "Core Status: 0x%02X", data);
            }
            break;
        case CMD_CORE_DEBUG:
            if (data != 0x99 && data != 0x89) {
                ESP_LOGI(TAG, "Core Debug: 0x%02X", data);
            }
            break;
        default:
            if (header == 0x76) {
                echo_error_counter++;
                if (echo_error_counter >= 100) {
                    ESP_LOGE(TAG, "Echo error counter: %d", echo_error_counter);
                    echo_error_counter = 0;
                }
            } else if (header >= 0x70 && header <= 0x7F) {
                ESP_LOGE(TAG, "Error command: 0x%04X", cmd);
            } else {
                ESP_LOGE(TAG, "Unknown command: 0x%04X", cmd);
                return ESP_FAIL;
            }
            break;
    }
    return ESP_OK;
}
