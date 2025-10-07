// this file is direct interface to uart, as well as initialization of uart

#include "esp_err.h"
#include "esp_log.h"
#include "driver/uart.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "cmd/uart.h"
#include "cmd/interface.h"
#include <stdio.h>

#define UART_NUM UART_NUM_0
#define BUF_SIZE        2048  // Adjust buffer size as needed
#define QUEUE_SIZE      40   // Queue size for UART events
#define UART_TASK_PRIO  12    // Priority of the UART task

static QueueHandle_t uart_queue;  // Queue for UART events

// TAG for logging
static const char *TAG = "uart_config";

static bool fpga_uart_status = false;
static bool uart_status = false;

bool get_uart_status() {
    return fpga_uart_status;
}

void clear_uart_status() {
    fpga_uart_status = false;
}

esp_err_t send_uart_cmd (const uint16_t cmd) {

    if (!uart_status) {
        ESP_LOGE(TAG, "UART not initialized");
        return ESP_FAIL;
    }

    uint8_t buffer[3];

    // Split the 16-bit data into high and low bytes
    buffer[0] = 0xFF;
    buffer[1] = (cmd >> 8) & 0xFF; // High byte
    buffer[2] = cmd & 0xFF;        // Low byte

    // ESP_LOGI(TAG, "Sending UART command: 0x%04X", cmd);

    // Write both bytes to UART in one operation
    int ret = uart_write_bytes(UART_NUM, (const char *)buffer, 3);
    if (ret != 3) {
        ESP_LOGE(TAG, "Failed to write to UART: %s", esp_err_to_name(ret));
        return ESP_FAIL;
    }

    // ESP_LOGI(TAG, "Wrote 0x%04X to FPGA UART", cmd);

    return ESP_OK;
}

esp_err_t read_uart_cmd (uint16_t *cmd) {

    if (!uart_status) {
        ESP_LOGE(TAG, "UART not initialized");
        return ESP_FAIL;
    }

    // Check if we have 3 bytes
    size_t available_bytes = 0;
    uart_get_buffered_data_len(UART_NUM, &available_bytes);

    if (available_bytes < 3) {
        // ESP_LOGE(TAG, "Not enough bytes available, bytes: %d", available_bytes);
        return ESP_FAIL;
    }

    while (1) {
        // read byte
        uint8_t header_byte;
        if (uart_read_bytes(UART_NUM, &header_byte, 1, 0) != 1) {
            ESP_LOGE(TAG, "Failed to read first byte");
            return ESP_FAIL;
        }
        // check for header
        if (header_byte == 0xFF) {
            break;
        }
        // if not, check if we have enough bytes to run again
        else {
            uart_get_buffered_data_len(UART_NUM, &available_bytes);
            if (available_bytes < 3) {
                // ESP_LOGE(TAG, "Not enough bytes available");
                return ESP_FAIL;
            }
        }
    }
    
    // read first byte
    uint8_t first_byte;
    if (uart_read_bytes(UART_NUM, &first_byte, 1, 0) != 1) {
        ESP_LOGE(TAG, "Failed to read first byte");
        return ESP_FAIL;
    }

    // read second byte
    uint8_t second_byte;
    if (uart_read_bytes(UART_NUM, &second_byte, 1, 0) != 1) {
        ESP_LOGE(TAG, "Failed to read second byte");
        return ESP_FAIL;
    }

    // Combine bytes and return
    *cmd = (first_byte << 8) | second_byte;
    return ESP_OK;
}

esp_err_t read_uart_cmds () {
    esp_err_t read = ESP_OK;
    esp_err_t ret = ESP_FAIL;
    while (read == ESP_OK) {
        // ESP_LOGI(TAG, "UART RX Task received data event");
        uint16_t cmd;
        read = read_uart_cmd(&cmd);
        if (read == ESP_OK) {
            // commands should not have bit 16 high
            if (!(cmd & 0x8000)) {
                fpga_uart_status = true;
                handle_cmd(cmd >> 8, cmd & 0xFF);
            } else {
                ESP_LOGE(TAG, "UART command error: 0x%04X", cmd);
            }
            ret = ESP_OK;
        }
    }
    return ret;
}

// UART RX Task
static void uart_rx_task(void *arg) {
    uart_event_t event;

    ESP_LOGI(TAG, "UART RX Task started");

    if (uart_queue == NULL) {
        ESP_LOGE(TAG, "UART queue was not created properly");
        return;
    }

    while (1) {
        // Wait for UART event with timeout to prevent blocking indefinitely
        if (xQueueReceive(uart_queue, (void*)&event, portMAX_DELAY) == pdTRUE) {
            switch (event.type) {
                case UART_DATA:  // Data received
                    // ESP_LOGI(TAG, "UART RX Task received data event");
                    read_uart_cmds();
                    break;
                case UART_FIFO_OVF:  // Overflow occurred
                    ESP_LOGE(TAG, "UART Overflow!\n");
                    uart_flush_input(UART_NUM);
                    if (uart_queue != NULL) {
                        xQueueReset(uart_queue);
                    }
                    break;
                case UART_BUFFER_FULL:
                    ESP_LOGE(TAG, "UART Buffer Full!\n");
                    uart_flush_input(UART_NUM);
                    if (uart_queue != NULL) {
                        xQueueReset(uart_queue);
                    }
                    break;
                case UART_BREAK:
                    ESP_LOGE(TAG, "UART Break!\n");
                    break;
                default:
                    ESP_LOGE(TAG, "Unknown event: %d", event.type);
                    break;
            }
        }
    }
}

esp_err_t init_uart () {

    fpga_uart_status = false;

    uart_config_t uart_config = {
        .baud_rate = 921600,           // Set baud rate to 921600
        .data_bits = UART_DATA_8_BITS, // 8 data bits
        .parity = UART_PARITY_DISABLE, // No parity bit
        .stop_bits = UART_STOP_BITS_1, // 1 stop bit
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE // No hardware flow control
    };

    esp_err_t ret;
    ret = uart_param_config(UART_NUM, &uart_config);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Error configuring UART parameters: %s", esp_err_to_name(ret));
        return ret;
    }
    
    // Make sure uart_queue is NULL before installing driver
    uart_queue = NULL;
    
    ret = uart_driver_install(UART_NUM, BUF_SIZE, BUF_SIZE, QUEUE_SIZE, &uart_queue, 0);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Error installing UART driver: %s", esp_err_to_name(ret));
        return ret;
    }
    
    // Verify queue was created
    if (uart_queue == NULL) {
        ESP_LOGE(TAG, "UART queue was not created properly");
        return ESP_FAIL;
    }

    // Create a task for handling UART data
    BaseType_t task_created = xTaskCreate(uart_rx_task, "uart_rx_task", 4096, NULL, UART_TASK_PRIO, NULL);
    
    if (task_created != pdPASS) {
        ESP_LOGE(TAG, "Failed to create UART RX task");
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "UART initialized");
    uart_status = true;
    return ESP_OK;
}
