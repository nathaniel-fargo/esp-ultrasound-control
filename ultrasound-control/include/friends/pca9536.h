#ifndef PCA9536_H
#define PCA9536_H

#include "esp_err.h"

#define PCA9536_I2C_ADDRESS 0x20

/**
 * @brief Remove the device handle for the PCA9536 I/O expander.
 * 
 * @return esp_err_t ESP_OK if successful, otherwise an error code.
 */
esp_err_t pca9536_deinit(void);

/**
 * @brief Initialize the PCA9536 I/O expander.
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

/** 
 * @brief Get the current outputs of the PCA9536.
 * 
 * @param hv_on Pointer to store the HV power state.
 * @param lv_on Pointer to store the LV power state.
 * @return esp_err_t ESP_OK if successful, otherwise an error code.
 */
esp_err_t pca9536_get_outputs(uint8_t *hv_on, uint8_t *lv_on);

#endif // PCA9536_H