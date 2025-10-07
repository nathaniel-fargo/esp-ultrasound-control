#ifndef LM3488_H
#define LM3488_H

#include <stdint.h>
#include <esp_err.h>
#include "math.h"

/**
 * @brief Initialize the MCP4019 device.
 * 
 * @return esp_err_t ESP_OK if successful, otherwise an error code.
 */
esp_err_t lm3488_init(void);

/**
 * @brief Deinitialize the MCP4019 device.
 * 
 * @return esp_err_t ESP_OK if successful, otherwise an error code.
 */
esp_err_t lm3488_deinit(void);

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

#endif // LM3488_H