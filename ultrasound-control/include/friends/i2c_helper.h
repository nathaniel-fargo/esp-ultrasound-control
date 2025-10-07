#ifndef I2C_HELPER_H
#define I2C_HELPER_H

#include "esp_err.h"
#include "driver/gpio.h"
#include "driver/i2c_types.h"
#include "driver/i2c_master.h"

/**
 * @brief I2C master port and configurations
 */
#define I2C_MASTER_NUM              I2C_NUM_0        /*!< I2C port number for master dev */
#define I2C_MASTER_FREQ_HZ          100000           /*!< I2C master clock frequency */
#define I2C_MASTER_TX_BUF_DISABLE   0                /*!< I2C master doesn't need TX buffer */
#define I2C_MASTER_RX_BUF_DISABLE   0                /*!< I2C master doesn't need RX buffer */
#define I2C_MASTER_TIMEOUT_MS       100              /*!< I2C timeout in ms */


/**
 * @brief Initialize the I2C master interface.
 * 
 * @param sda_pin The GPIO pin for SDA.
 * @param scl_pin The GPIO pin for SCL.
 * @return esp_err_t Returns ESP_OK if successful, otherwise an error code.
 */
esp_err_t i2c_master_init(gpio_num_t sda_pin, gpio_num_t scl_pin);

/**
 * @brief Create a device handle for a specific I2C device.
 * 
 * @param device_address The 7-bit I2C slave address of the device.
 * @param dev_handle Pointer to store the created device handle.
 * @return esp_err_t Returns ESP_OK if successful, otherwise an error code.
 */
esp_err_t i2c_create_device(uint8_t device_address, i2c_master_dev_handle_t *dev_handle);

/**
 * @brief Remove a device handle.
 * 
 * @param dev_handle The device handle to remove.
 * @return esp_err_t Returns ESP_OK if successful, otherwise an error code.
 */
esp_err_t i2c_remove_device(i2c_master_dev_handle_t dev_handle);

/**
 * @brief Take the I2C mutex.
 * 
 * @return esp_err_t Returns ESP_OK if successful, otherwise an error code.
 */
esp_err_t i2c_take_mutex(void);

/**
 * @brief Give the I2C mutex.
 */
void i2c_give_mutex(void);

/**
 * @brief Read a byte from an I2C device using a persistent device handle.
 * 
 * @param dev_handle The device handle to use.
 * @param command_code The register address/command code to read from.
 * @param data Pointer to a variable where the read byte will be stored.
 * @return esp_err_t Returns ESP_OK if successful, otherwise an error code.
 */
esp_err_t i2c_device_read_byte(i2c_master_dev_handle_t dev_handle, uint8_t command_code, uint8_t *data);

/**
 * @brief Write a byte to an I2C device using a persistent device handle.
 * 
 * @param dev_handle The device handle to use.
 * @param command_code The register address/command code to write to.
 * @param data The byte to write.
 * @return esp_err_t Returns ESP_OK if successful, otherwise an error code.
 */
esp_err_t i2c_device_write_byte(i2c_master_dev_handle_t dev_handle, uint8_t command_code, uint8_t data);

/**
 * @brief Send a single byte to an I2C device using a persistent device handle.
 * 
 * @param dev_handle The device handle to use.
 * @param data The byte to write.
 * @return esp_err_t Returns ESP_OK if successful, otherwise an error code.
 */
esp_err_t i2c_device_send_byte(i2c_master_dev_handle_t dev_handle, uint8_t data);

#endif // I2C_HELPER_H