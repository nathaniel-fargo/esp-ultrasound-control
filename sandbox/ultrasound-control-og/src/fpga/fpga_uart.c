#include <stdio.h>
#include <stdint.h>
#include "esp_err.h"
#include "esp_log.h"
#include "driver/uart.h"

#define UART_NUM UART_NUM_0

const char* TAG = "FPGA UART";

// Function to initialize the UART peripheral
esp_err_t fpga_uart_init() {
    uart_config_t uart_config = {
        .baud_rate = 921600,           // Set baud rate to 921600
        .data_bits = UART_DATA_8_BITS, // 8 data bits
        .parity = UART_PARITY_DISABLE, // No parity bit
        .stop_bits = UART_STOP_BITS_1, // 1 stop bit
        .flow_ctrl = UART_HW_FLOWCTRL_DISABLE // No hardware flow control
    };

    // Configure UART parameters
    esp_err_t ret = uart_param_config(UART_NUM, &uart_config);
    if (ret != ESP_OK) {
        return ret;
    }        

    // Install UART driver with RX/TX buffer sizes of 2048 bytes
    return uart_driver_install(UART_NUM, 2048, 2048, 0, NULL, 0);
}

// Function to write a 16-bit word to the FPGA UART (non-blocking)
void write_fpga_uart_16(uint16_t data) {
    uint8_t buffer[3];

    // ESP_LOGI(TAG, "Writing 0x%04X to FPGA UART", data);

    // Split the 16-bit data into high and low bytes
    buffer[0] = 0xFF;
    buffer[1] = (data >> 8) & 0xFF; // High byte
    buffer[2] = data & 0xFF;        // Low byte

    // Write both bytes to UART in one operation
    uart_write_bytes(UART_NUM, (const char *)buffer, 3);
}

// Function to read a 16-bit word from the FPGA UART (non-blocking)
uint16_t read_fpga_uart_16() {
 
    // Check if we have 3 bytes
    size_t available_bytes = 0;
    uart_get_buffered_data_len(UART_NUM, &available_bytes);

    if (available_bytes < 3) {
        return 0xFFFF;
    }

    while (1) {
        // read byte
        uint8_t header_byte;
        if (uart_read_bytes(UART_NUM, &header_byte, 1, 0) != 1) {
            ESP_LOGE(TAG, "Failed to read first byte");
            return 0xFFFF;
        }
        // check for header
        if (header_byte == 0xFF) {
            break;
        }
        // if not, check if we have enough bytes to run again
        else {
            uart_get_buffered_data_len(UART_NUM, &available_bytes);
            if (available_bytes < 3) {
                ESP_LOGE(TAG, "Not enough bytes available");
                return 0xFFFF;
            }
        }
    }
    
    // read first byte
    uint8_t first_byte;
    if (uart_read_bytes(UART_NUM, &first_byte, 1, 0) != 1) {
        ESP_LOGE(TAG, "Failed to read first byte");
        return 0xFFFF;
    }

    // read second byte
    uint8_t second_byte;
    if (uart_read_bytes(UART_NUM, &second_byte, 1, 0) != 1) {
        ESP_LOGE(TAG, "Failed to read second byte");
        return 0xFFFF;
    }

    // Combine bytes and return
    return (first_byte << 8) | second_byte;
}

// Test functions for UART communication
void test_fpga_uart() {
    // Initialize UART
    if (fpga_uart_init() != ESP_OK) {
        printf("UART initialization failed\n");
        return;
    }

    // Test writing a 16-bit word
    uint16_t test_data = 0xABCD;
    printf("Sending: 0x%04X\n", test_data);
    write_fpga_uart_16(test_data);

    // Test reading a 16-bit word
    uint16_t received_data = read_fpga_uart_16();
    if (received_data != 0xFFFF) {
        printf("Received: 0x%04X\n", received_data);
    } else {
        printf("No data received or error occurred.\n");
    }
}
