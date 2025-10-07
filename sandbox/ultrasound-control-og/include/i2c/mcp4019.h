#ifndef MCP4019_H
#define MCP4019_H

#include "i2c_helper.h"
#include <stdio.h>
#include <stdint.h>
#include <esp_err.h>

/**
 * @brief Set the output voltage of the LM3488 buck regulator.
 * 
 * @param voltage The output voltage to set in volts.
 * @return esp_err_t ESP_OK if successful, otherwise an error code.
 */
esp_err_t lm3488_set_output_voltage(float voltage);

/**
 * @brief Get the output voltage of the LM3488 buck regulator.
 * 
 * @return float The output voltage in volts.
 */
float lm3488_get_output_voltage();

#endif // MCP4019_H