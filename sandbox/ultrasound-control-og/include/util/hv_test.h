#ifndef HV_TEST_H
#define HV_TEST_H

#include "esp_err.h"

/**
 * @brief Start the HV power supply test
 * 
 * This function:
 * 1. Performs minimal initialization
 * 2. Turns on LV power
 * 3. Configures the TPS65400 HV power supply
 * 4. Turns on HV power
 * 5. Reports power supply status
 * 
 * @return ESP_OK on success, error code on failure
 */
esp_err_t start_hv_test(void);

#endif // HV_TEST_H 