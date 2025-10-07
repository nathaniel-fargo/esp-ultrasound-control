#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "stdint.h"

#include "esp_log.h"
#include "esp_system.h"

#include "ultrasound/ultrasound_cmd.h"
#include "ultrasound/ultrasound_config.h"
#include "util/command_interface.h"
#include "util/control_task.h"

#include "fpga/fpga_uart.h"
#include "fpga/bus/bus_cmd.h"
#include "fpga/bus/bus_queue.h"

#include "i2c/mcp4019.h"

static const char *TAG = "CMD_INTERFACE";

void send_command(uint16_t command) {

    // ESP_LOGI(TAG, "Sending command: 0x%04X", command);

    // For now, just send to UART
    write_fpga_uart_16(command);
    // TODO: Add WiFi transmission
}

void receive_command(uint16_t command) {
    uint8_t cmd_header = (command >> 8) & 0xFF;
    uint8_t cmd_data = command & 0xFF;
    
    // if (command == 0x7801) return;

    ESP_LOGI(TAG, "Received command: 0x%02X, data: 0x%02X", cmd_header, cmd_data);

    switch (cmd_header) {
        case CMD_RESET:
            ESP_LOGI(TAG, "Command: Reset");
            if (cmd_data == CMD_RESET) {
                send_command(CMD_RESET_CORE << 8 | 0x01);
                vTaskDelay(pdMS_TO_TICKS(500));
                esp_restart();
            } else {
                ESP_LOGE(TAG, "Reset command received, but not reset");
            }
            break;

        case CMD_STOP_SCAN:
            ESP_LOGI(TAG, "Command: Stop scan");
            control_send_bus_cmd(BUS_CMD_READ_IDLE);
            break;

        // Scan depth handling
        case CMD_SET_SCAN_DEPTH:
            ultrasound_rx_set_scan_depth(cmd_data);
            break;
        case CMD_GET_SCAN_DEPTH:
            ultrasound_rx_get_scan_depth();
            break;

        // FOV handling - restricted
        case CMD_SET_SCAN_FOV:
            ESP_LOGW(TAG, "Attempt to set FOV rejected - using stored value");
            ultrasound_tx_set_scan_fov();
            break;
        case CMD_GET_SCAN_FOV:
            ultrasound_rx_get_scan_fov();
            break;

        // Resolution handling - restricted
        case CMD_SET_SCAN_RESOLUTION:
            ESP_LOGW(TAG, "Attempt to set resolution rejected - using stored value");
            ultrasound_tx_set_scan_resolution();
            break;
        case CMD_GET_SCAN_RESOLUTION:
            ultrasound_rx_get_scan_resolution();
            break;

        // Sample rate handling
        case CMD_SET_SAMPLE_RATE:
            ultrasound_rx_set_scanline_sample_rate(cmd_data);
            break;
        case CMD_GET_SAMPLE_RATE:
            ultrasound_rx_get_scanline_sample_rate();
            break;

        // Image processing handling
        case CMD_SET_IMAGE_PROCESSING:
            ultrasound_rx_set_image_processing_options(cmd_data);
            break;
        case CMD_GET_IMAGE_PROCESSING:
            ultrasound_rx_get_image_processing_options();
            break;

        // TX config handling
        case CMD_SET_TX_CONFIG:
            ultrasound_rx_set_tx_config(cmd_data);
            break;
        case CMD_GET_TX_CONFIG:
            ultrasound_rx_get_tx_config();
            break;

        // TX beamforming handling - restricted
        case CMD_SET_TX_BF_CONFIG:
            ESP_LOGW(TAG, "Attempt to set BF config rejected - using stored value");
            ultrasound_tx_set_tx_bf_config();
            break;
        case CMD_GET_TX_BF_CONFIG:
            ultrasound_rx_get_tx_bf_config();
            break;

        // TX reset handling
        case CMD_SET_TX_RESET:
            ultrasound_rx_set_tx_reset(cmd_data);
            break;
        case CMD_GET_TX_RESET:
            ultrasound_rx_get_tx_reset();
            break;

        // Beamforming data transfer control
        case CMD_REQUEST_BF_DATA:
            if (cmd_data == 0x11) {
                control_send_bus_cmd(BUS_CMD_WRITE_CONFIG);
                ESP_LOGI(TAG, "Started beamform data transfer");
            } else if (cmd_data == 0x10) {
                control_send_bus_cmd(BUS_CMD_WRITE_IDLE);
                ESP_LOGI(TAG, "Paused beamform data transfer");
            }
            break;

        // Wireless status (temporary implementation)
        case CMD_GET_WIRELESS_STATUS:
            write_fpga_uart_16((CMD_GET_WIRELESS_STATUS << 8) | 0x0000);
            break;

        // Voltage control
        case CMD_SET_VOLTAGE:
            lm3488_set_output_voltage((float)cmd_data);
            break;
        case CMD_GET_VOLTAGE:
            uint16_t voltage = (uint16_t)lm3488_get_output_voltage();
            write_fpga_uart_16((CMD_GET_VOLTAGE << 8)| (voltage & 0x00FF));
            break;

        case 0x64:  // Status commands
            if (cmd_data == 0x30) {
                // Command to cancel reading - use READ_IDLE instead of WRITE_IDLE
                // ESP_LOGI(TAG, "Received cancel read command");
                control_send_bus_cmd(BUS_CMD_READ_IDLE);
            }
            break;

        default:
            if ((command & 0xF000) == 0x7000) {
                // ESP_LOGE(TAG, "Error command received: 0x%04X", command);
            } else {
                // ESP_LOGW(TAG, "Unknown command received: 0x%04X", command);
            }
            break;
    }

} 
