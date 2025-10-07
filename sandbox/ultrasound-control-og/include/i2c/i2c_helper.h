#ifndef I2C_HELPER_H
#define I2C_HELPER_H

#include "esp_err.h"

/**
 * @brief Initialize the I2C master interface.
 * 
 * @param sda_pin The GPIO pin for SDA.
 * @param scl_pin The GPIO pin for SCL.
 * @return esp_err_t Returns ESP_OK if successful, otherwise an error code.
 */
esp_err_t i2c_master_init(int sda_pin, int scl_pin);

/**
 * @brief Read a byte from an I2C device using the Read Byte Protocol.
 * 
 * @param device_address The 7-bit I2C slave address of the device.
 * @param command_code The register address/command code to read from.
 * @param data Pointer to a variable where the read byte will be stored.
 * @return esp_err_t Returns ESP_OK if successful, otherwise an error code.
 */
esp_err_t i2c_read_byte(uint8_t device_address, uint8_t command_code, uint8_t *data);

/**
 * @brief Write a byte to an I2C device using the Write Byte Protocol.
 * 
 * @param device_address The 7-bit I2C slave address of the device.
 * @param command_code The register address/command code to write to.
 * @param data The byte to write.
 * @return esp_err_t Returns ESP_OK if successful, otherwise an error code.
 */
esp_err_t i2c_write_byte(uint8_t device_address, uint8_t command_code, uint8_t data);


/**
 * @brief Send a single byte to a device without specifying a register.
 * 
 * This function sends a single byte to a device without specifying a register.
 * The typical sequence is:
 * 1) Send start condition, write device address + write bit.
 * 2) Write the data byte.
 * 3) Send stop condition.
 * 
 * @param device_address The 7-bit I2C slave address of the device (e.g., 0x48).
 * @param data The byte to write.
 * @return esp_err_t Returns ESP_OK if successful, otherwise an error code.
 */
esp_err_t i2c_send_byte(uint8_t device_address, uint8_t data);

#endif // I2C_HELPER_H