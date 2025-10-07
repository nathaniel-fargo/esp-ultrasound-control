#ifndef TPS65400_H
#define TPS65400_H

#include "esp_err.h"

/**
 * @brief Configure the TPS65400 chip with required settings.
 * 
 * @return esp_err_t ESP_OK if successful, otherwise an error code.
 */
esp_err_t configure_tps65400();

/**
 * @brief Check and print the status of the output.
 * 
 * @return esp_err_t ESP_OK if successful, otherwise an error code.
 */
esp_err_t print_tps65400_status();

#endif // CONFIGURE_TPS65400_H