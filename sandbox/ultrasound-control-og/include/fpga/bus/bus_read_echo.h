#ifndef BUS_READ_ECHO_H
#define BUS_READ_ECHO_H

#include <stdint.h>
#include <stddef.h>
#include "esp_err.h"
#include "driver/dedic_gpio.h"

/**
 * @brief Read echo data from the FPGA bus
 *
 * @param data_bundle GPIO bundle for data pins
 * @param data_in_mask Mask for data input pins
 * @param buffer Buffer to store read data
 * @param max_length Maximum number of bytes to read
 * @param bytes_read Actual number of bytes read
 * @return esp_err_t ESP_OK on success (including partial reads), error code otherwise
 */
esp_err_t bus_read_echo_data(
    /*dedic_gpio_bundle_handle_t data_bundle,
    uint8_t data_in_mask,*/
    uint8_t *buffer,
    size_t max_length,
    size_t *bytes_read);

void bus_read_echo_data_task(void *pvParameters);

#endif // BUS_READ_ECHO_H