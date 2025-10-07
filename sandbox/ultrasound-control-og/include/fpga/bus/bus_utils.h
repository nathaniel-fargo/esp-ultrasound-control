#ifndef BUS_UTILS_H
#define BUS_UTILS_H

#include <stdbool.h>
#include "driver/gpio.h"
#include "esp_attr.h"  // For ESP32 attributes

/**
 * @brief Toggle clock signal high or low using regular GPIO
 *
 * @param high True to set clock high, false for low
 */
void IRAM_ATTR bus_toggle_clock(bool high);

/**
 * @brief Precise delay using CPU cycles
 *
 * @param cycles Number of cycles to delay
 */
void IRAM_ATTR bus_precise_delay_cycles(int cycles);

#endif // BUS_UTILS_H 