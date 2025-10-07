#ifndef INITIALIZE_H
#define INITIALIZE_H

#include "esp_err.h"

esp_err_t init_gpio(void);
esp_err_t initialize_system (void);

/**
 * @brief Initialize minimal system components (I2C, power off, LED pattern)
 * 
 * This function performs a minimal initialization for testing:
 * - Initializes I2C
 * - Turns off both HV and LV power
 * - Sets LED pattern to 0xBB
 * 
 * @return ESP_OK on success, error code on failure
 */
esp_err_t initialize_minimal(void);

#endif // INITIALIZE_H