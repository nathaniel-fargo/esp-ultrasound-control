#ifndef TPS65400_H
#define TPS65400_H

#include "esp_err.h"

/**
 * @brief Initialize the TPS65400 device.
 * 
 * @return esp_err_t ESP_OK if successful, otherwise an error code.
 */
esp_err_t tps65400_init(void);

/**
 * @brief Deinitialize the TPS65400 device.
 * 
 * @return esp_err_t ESP_OK if successful, otherwise an error code.
 */
esp_err_t tps65400_deinit(void);

/**
 * @brief Write data to a TPS65400 register with error checking.
 * 
 * @param reg Register address to write to.
 * @param data Data to write to the register.
 * @return esp_err_t ESP_OK if successful, otherwise an error code.
 */
esp_err_t tps65400_write_register(uint8_t reg, uint8_t data);

/**
 * @brief Send a single byte to a TPS65400 register with error checking.
 * 
 * @param data Data to write to the register.
 * @return esp_err_t ESP_OK if successful, otherwise an error code.
 */
esp_err_t tps65400_send_byte(uint8_t data);

/**
 * @brief Read data from a TPS65400 register with error checking.
 * 
 * @param reg Register address to read from.
 * @param data Data read from the register.
 * @return esp_err_t ESP_OK if successful, otherwise an error code.
 */
esp_err_t tps65400_read_register(uint8_t reg, uint8_t *data);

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

#endif // TPS65400_H