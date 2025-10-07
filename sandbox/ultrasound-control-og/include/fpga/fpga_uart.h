#ifndef FPGA_UART_H
#define FPGA_UART_H

#include <stdint.h>
#include "esp_err.h"

// UART configuration
#define UART_NUM UART_NUM_0 // Change this if using a different UART port

// Function Prototypes

/**
 * @brief Initialize the UART peripheral for communication with the FPGA.
 *
 * @return
 *      - ESP_OK: Initialization succeeded.
 *      - ESP_FAIL: Initialization failed.
 */
esp_err_t fpga_uart_init();

/**
 * @brief Write a 16-bit word to the FPGA UART (non-blocking).
 *
 * @param data The 16-bit word to send (high byte sent first).
 */
void write_fpga_uart_16(uint16_t data);

/**
 * @brief Read a 16-bit word from the FPGA UART (non-blocking).
 *
 * This function checks if two bytes are available in the UART buffer and reads
 * them as a 16-bit word. If less than two bytes are available, it returns 0xFFFF.
 *
 * @return
 *      - The 16-bit word read from UART.
 *      - 0xFFFF if no data is available or an error occurred.
 */
uint16_t read_fpga_uart_16();

/**
 * @brief Test functions for UART communication with the FPGA.
 */
void test_fpga_uart();

#endif // FPGA_UART_H