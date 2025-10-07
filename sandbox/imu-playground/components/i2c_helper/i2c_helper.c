#include <stdio.h>
#include "esp_err.h"
#include "driver/i2c.h"

/**
 * @brief I2C master port and configurations
 */
#define I2C_MASTER_NUM              I2C_NUM_0        /*!< I2C port number for master dev */
#define I2C_MASTER_FREQ_HZ          100000           /*!< I2C master clock frequency */
#define I2C_MASTER_TX_BUF_DISABLE   0                /*!< I2C master doesn't need TX buffer */
#define I2C_MASTER_RX_BUF_DISABLE   0                /*!< I2C master doesn't need RX buffer */
#define I2C_MASTER_TIMEOUT_MS       1000             /*!< I2C timeout in ms */


/**
 * @brief Initialize the I2C master interface.
 * 
 * @param sda_pin The GPIO pin for SDA.
 * @param scl_pin The GPIO pin for SCL.
 * @return esp_err_t Returns ESP_OK if successful, otherwise an error code.
 */
esp_err_t i2c_master_init(gpio_num_t sda_pin, gpio_num_t scl_pin)
{
    esp_err_t ret;

    i2c_config_t conf = {
        .mode = I2C_MODE_MASTER,
        .sda_io_num = sda_pin,
        .scl_io_num = scl_pin,
        .sda_pullup_en = GPIO_PULLUP_ENABLE,
        .scl_pullup_en = GPIO_PULLUP_ENABLE,
        .master.clk_speed = I2C_MASTER_FREQ_HZ
    };

    ret = i2c_param_config(I2C_MASTER_NUM, &conf);
    if (ret != ESP_OK) {
        return ret;
    }

    ret = i2c_driver_install(I2C_MASTER_NUM, I2C_MODE_MASTER,
                             I2C_MASTER_RX_BUF_DISABLE, I2C_MASTER_TX_BUF_DISABLE, 0);
    return ret;
}


/**
 * @brief Read a byte from an address using the Read Byte Protocol.
 * 
 * Reads a single byte from a given register (command_code) on the I2C slave device.
 * The typical sequence is:
 * 1) Send start condition, write device address + write bit.
 * 2) Write the command_code (register address).
 * 3) Send repeated start condition, write device address + read bit.
 * 4) Read one byte.
 * 5) Send stop condition.
 * 
 * @param device_address The 7-bit I2C slave address of the device (e.g., 0x48).
 * @param command_code The register address/command code to read from.
 * @param data Pointer to a variable where the read byte will be stored.
 * @return esp_err_t Returns ESP_OK if successful, otherwise an error code.
 */
esp_err_t i2c_read_byte(uint8_t device_address, uint8_t command_code, uint8_t *data)
{
    esp_err_t ret;
    i2c_cmd_handle_t cmd = i2c_cmd_link_create();
    if (cmd == NULL) {
        return ESP_FAIL;
    }

    // Write phase
    ret = i2c_master_start(cmd);
    if (ret != ESP_OK) goto clean;

    ret = i2c_master_write_byte(cmd, (device_address << 1) | I2C_MASTER_WRITE, true);
    if (ret != ESP_OK) goto clean;

    ret = i2c_master_write_byte(cmd, command_code, true);
    if (ret != ESP_OK) goto clean;

    // Read phase
    ret = i2c_master_start(cmd);
    if (ret != ESP_OK) goto clean;

    ret = i2c_master_write_byte(cmd, (device_address << 1) | I2C_MASTER_READ, true);
    if (ret != ESP_OK) goto clean;

    ret = i2c_master_read_byte(cmd, data, I2C_MASTER_NACK);
    if (ret != ESP_OK) goto clean;

    ret = i2c_master_stop(cmd);
    if (ret != ESP_OK) goto clean;

    ret = i2c_master_cmd_begin(I2C_MASTER_NUM, cmd, pdMS_TO_TICKS(I2C_MASTER_TIMEOUT_MS));

clean:
    i2c_cmd_link_delete(cmd);
    return ret;
}


/**
 * @brief Write a byte using the Write Byte Protocol.
 * 
 * Writes a single byte to a given register (command_code) on the I2C slave device.
 * The typical sequence is:
 * 1) Send start condition, write device address + write bit.
 * 2) Write the command_code (register address).
 * 3) Write the data byte.
 * 4) Send stop condition.
 * 
 * @param device_address The 7-bit I2C slave address of the device (e.g., 0x48).
 * @param command_code The register address/command code to write to.
 * @param data The byte to write.
 * @return esp_err_t Returns ESP_OK if successful, otherwise an error code.
 */
esp_err_t i2c_write_byte(uint8_t device_address, uint8_t command_code, uint8_t data)
{
    esp_err_t ret;
    i2c_cmd_handle_t cmd = i2c_cmd_link_create();
    if (cmd == NULL) {
        return ESP_FAIL;
    }

    ret = i2c_master_start(cmd);
    if (ret != ESP_OK) goto clean;

    ret = i2c_master_write_byte(cmd, (device_address << 1) | I2C_MASTER_WRITE, true);
    if (ret != ESP_OK) goto clean;

    ret = i2c_master_write_byte(cmd, command_code, true);
    if (ret != ESP_OK) goto clean;

    ret = i2c_master_write_byte(cmd, data, true);
    if (ret != ESP_OK) goto clean;

    ret = i2c_master_stop(cmd);
    if (ret != ESP_OK) goto clean;

    ret = i2c_master_cmd_begin(I2C_MASTER_NUM, cmd, pdMS_TO_TICKS(I2C_MASTER_TIMEOUT_MS));

clean:
    i2c_cmd_link_delete(cmd);
    return ret;
}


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
esp_err_t i2c_send_byte(uint8_t device_address, uint8_t data)
{
    esp_err_t ret;
    i2c_cmd_handle_t cmd = i2c_cmd_link_create();
    if (cmd == NULL) {
        return ESP_FAIL;
    }

    ret = i2c_master_start(cmd);
    if (ret != ESP_OK) goto clean;

    ret = i2c_master_write_byte(cmd, (device_address << 1) | I2C_MASTER_WRITE, true);
    if (ret != ESP_OK) goto clean;

    ret = i2c_master_write_byte(cmd, data, true);
    if (ret != ESP_OK) goto clean;

    ret = i2c_master_stop(cmd);
    if (ret != ESP_OK) goto clean;

    ret = i2c_master_cmd_begin(I2C_MASTER_NUM, cmd, pdMS_TO_TICKS(I2C_MASTER_TIMEOUT_MS));

clean:
    i2c_cmd_link_delete(cmd);
    return ret;
}