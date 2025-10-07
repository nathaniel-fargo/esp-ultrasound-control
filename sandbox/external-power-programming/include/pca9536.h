#ifndef PCA9536_H
#define PCA9536_H

#include "esp_err.h"

/**
 * @brief Initialize the PCA9536 I/O pins for HV power, LV power, and LEDs.
 * Sets default states: HV off, LV off, LEDs off.
 *
 * @return esp_err_t ESP_OK if successful, otherwise an error code.
 */
esp_err_t pca9536_init();

/**
 * @brief Set the output port register to control HV power, LV power, and LEDs.
 *
 * @param hv_on Set to 1 to turn on HV power, 0 to turn it off.
 * @param lv_on Set to 1 to turn on LV power, 0 to turn it off.
 * @return esp_err_t ESP_OK if successful, otherwise an error code.
 */
esp_err_t pca9536_set_outputs(uint8_t hv_on, uint8_t lv_on);

#endif // PCA9536_H