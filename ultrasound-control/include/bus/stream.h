#ifndef BUS_STREAM_H
#define BUS_STREAM_H

#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/semphr.h"
#include "driver/dedic_gpio.h"
#include <stdbool.h>
#include <stdint.h>

esp_err_t init_bus_stream();
esp_err_t set_bus_direction(bool direction);
esp_err_t write_bus_data(uint8_t *data, size_t length);

// Function to get the bus mutex handle - to be used by tasks to manage bus access
SemaphoreHandle_t get_bus_mutex();

// Function to get the data bundle handle
dedic_gpio_bundle_handle_t get_data_bundle();

#endif
