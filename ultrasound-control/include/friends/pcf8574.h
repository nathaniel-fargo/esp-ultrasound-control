#ifndef PCF8574_H
#define PCF8574_H

#include <stdint.h>
#include "esp_err.h"

/**
 * @brief Initialize the PCF8574 device.
 * 
 * @return esp_err_t ESP_OK if successful, otherwise an error code.
 */
esp_err_t pcf8574_init(void);

/**
 * @brief Deinitialize the PCF8574 device.
 * 
 * @return esp_err_t ESP_OK if successful, otherwise an error code.
 */
esp_err_t pcf8574_deinit(void);

/**
 * @brief Write data to the PCF8574 to control LEDs.
 * 
 * @param data The data to write to the PCF8574.
 * @return esp_err_t ESP_OK if successful, otherwise an error code.
 */
esp_err_t pcf8574_write_LEDs(uint8_t data);


#endif // PCF8574_H