#include <stdio.h>
#include "esp_err.h"
#include "esp_log.h"
#include "driver/i2c_types.h"
#include "driver/i2c_master.h"
#include "friends/i2c_helper.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"

static const char *TAG = "i2c_helper";

// Global handles for I2C master bus
static i2c_master_bus_handle_t i2c_bus_handle = NULL;
static SemaphoreHandle_t i2c_mutex = NULL;

/**
 * @brief Initialize the I2C master interface.
 * 
 * @param sda_pin The GPIO pin for SDA.
 * @param scl_pin The GPIO pin for SCL.
 * @return esp_err_t Returns ESP_OK if successful, otherwise an error code.
 */
esp_err_t i2c_master_init(gpio_num_t sda_pin, gpio_num_t scl_pin)
{

    // Clean up any existing resources
    if (i2c_bus_handle != NULL) {
        i2c_del_master_bus(i2c_bus_handle);
        i2c_bus_handle = NULL;
    }
    
    // Create mutex if it doesn't exist
    if (i2c_mutex == NULL) {
        i2c_mutex = xSemaphoreCreateMutex();
        if (i2c_mutex == NULL) {
            ESP_LOGE(TAG, "Failed to create I2C mutex");
            return ESP_FAIL;
        }
        ESP_LOGI(TAG, "I2C mutex created successfully");
    }

    // Configure the I2C master bus
    i2c_master_bus_config_t bus_config = {
        .i2c_port = I2C_MASTER_NUM,
        .sda_io_num = sda_pin,
        .scl_io_num = scl_pin,
        .clk_source = I2C_CLK_SRC_DEFAULT,
        .glitch_ignore_cnt = 7,
        .intr_priority = 0,
        .trans_queue_depth = 0,  // Synchronous mode only
        .flags.enable_internal_pullup = true
    };

    // Create new I2C master bus
    esp_err_t ret = i2c_new_master_bus(&bus_config, &i2c_bus_handle);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Error: Failed to create I2C master bus: %s", esp_err_to_name(ret));
        return ret;
    }

    ESP_LOGI(TAG, "I2C master bus initialized successfully");


    // demoting log level
    esp_log_level_set("i2c_helper", ESP_LOG_ERROR);

    return ESP_OK;
}

/**
 * @brief Create a device handle for a specific I2C device.
 * 
 * @param device_address The 7-bit I2C slave address of the device.
 * @param dev_handle Pointer to store the created device handle.
 * @return esp_err_t Returns ESP_OK if successful, otherwise an error code.
 */
esp_err_t i2c_create_device(uint8_t device_address, i2c_master_dev_handle_t *dev_handle)
{
    // Check if bus handle exists
    if (i2c_bus_handle == NULL) {
        ESP_LOGE(TAG, "I2C bus not initialized");
        return ESP_FAIL;
    }
    
    // Create device configuration
    i2c_device_config_t dev_config = {
        .dev_addr_length = I2C_ADDR_BIT_LEN_7,
        .device_address = device_address,
        .scl_speed_hz = I2C_MASTER_FREQ_HZ,
        .scl_wait_us = 0,
        .flags.disable_ack_check = false
    };
    
    // Create the device handle
    esp_err_t ret = i2c_master_bus_add_device(i2c_bus_handle, &dev_config, dev_handle);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to add device to I2C bus: %s", esp_err_to_name(ret));
        return ret;
    }
    
    ESP_LOGI(TAG, "Created device handle for address 0x%02X", device_address);
    return ESP_OK;
}

/**
 * @brief Remove a device handle.
 * 
 * @param dev_handle The device handle to remove.
 * @return esp_err_t Returns ESP_OK if successful, otherwise an error code.
 */
esp_err_t i2c_remove_device(i2c_master_dev_handle_t dev_handle)
{
    if (dev_handle == NULL) {
        ESP_LOGE(TAG, "Device handle is NULL");
        return ESP_ERR_INVALID_ARG;
    }
    
    esp_err_t ret = i2c_master_bus_rm_device(dev_handle);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to remove device: %s", esp_err_to_name(ret));
        return ret;
    }
    
    ESP_LOGI(TAG, "Removed device handle");
    return ESP_OK;
}

/**
 * @brief Take the I2C mutex.
 * 
 * @return esp_err_t Returns ESP_OK if successful, otherwise an error code.
 */
esp_err_t i2c_take_mutex(void)
{
    // Check if mutex exists
    if (i2c_mutex == NULL) {
        ESP_LOGE(TAG, "I2C mutex not initialized");
        return ESP_FAIL;
    }
    
    // ESP_LOGI(TAG, "Taking I2C mutex");
    
    // Take mutex with timeout
    if (xSemaphoreTake(i2c_mutex, pdMS_TO_TICKS(100)) != pdTRUE) {
        ESP_LOGE(TAG, "Failed to take I2C mutex, timeout occurred");
        return ESP_ERR_TIMEOUT;
    }
    
    return ESP_OK;
}

/**
 * @brief Give the I2C mutex.
 */
void i2c_give_mutex(void)
{
    if (i2c_mutex != NULL) {
        xSemaphoreGive(i2c_mutex);
        // ESP_LOGI(TAG, "Released I2C mutex");
    }
}

/**
 * @brief Read a byte from an I2C device using a persistent device handle.
 * 
 * @param dev_handle The device handle to use.
 * @param command_code The register address/command code to read from.
 * @param data Pointer to a variable where the read byte will be stored.
 * @return esp_err_t Returns ESP_OK if successful, otherwise an error code.
 */
esp_err_t i2c_device_read_byte(i2c_master_dev_handle_t dev_handle, uint8_t command_code, uint8_t *data)
{
    if (dev_handle == NULL) {
        ESP_LOGE(TAG, "Device handle is NULL");
        return ESP_ERR_INVALID_ARG;
    }
    
    esp_err_t ret = i2c_take_mutex();
    if (ret != ESP_OK) {
        return ret;
    }
    
    // Write command code then read data
    uint8_t write_buffer = command_code;
    
    ret = i2c_master_transmit_receive(dev_handle, &write_buffer, 1, data, 1, I2C_MASTER_TIMEOUT_MS);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to transmit/receive: %s", esp_err_to_name(ret));
    } else {
        ESP_LOGI(TAG, "Successfully read byte: %d", *data);
    }
    
    i2c_give_mutex();
    
    return ret;
}

/**
 * @brief Write a byte to an I2C device using a persistent device handle.
 * 
 * @param dev_handle The device handle to use.
 * @param command_code The register address/command code to write to.
 * @param data The byte to write.
 * @return esp_err_t Returns ESP_OK if successful, otherwise an error code.
 */
esp_err_t i2c_device_write_byte(i2c_master_dev_handle_t dev_handle, uint8_t command_code, uint8_t data)
{
    if (dev_handle == NULL) {
        ESP_LOGE(TAG, "Device handle is NULL");
        return ESP_ERR_INVALID_ARG;
    }
    
    esp_err_t ret = i2c_take_mutex();
    if (ret != ESP_OK) {
        return ret;
    }
    
    // Prepare write buffer with command code and data
    uint8_t write_buffer[2] = {command_code, data};
    
    ret = i2c_master_transmit(dev_handle, write_buffer, 2, I2C_MASTER_TIMEOUT_MS);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to transmit: %s", esp_err_to_name(ret));
    } else {
        ESP_LOGI(TAG, "Successfully wrote byte");
    }
    
    i2c_give_mutex();
    
    return ret;
}

/**
 * @brief Send a single byte to an I2C device using a persistent device handle.
 * 
 * @param dev_handle The device handle to use.
 * @param data The byte to write.
 * @return esp_err_t Returns ESP_OK if successful, otherwise an error code.
 */
esp_err_t i2c_device_send_byte(i2c_master_dev_handle_t dev_handle, uint8_t data)
{
    if (dev_handle == NULL) {
        ESP_LOGE(TAG, "Device handle is NULL");
        return ESP_ERR_INVALID_ARG;
    }
    
    esp_err_t ret = i2c_take_mutex();
    if (ret != ESP_OK) {
        return ret;
    }
    
    ret = i2c_master_transmit(dev_handle, &data, 1, I2C_MASTER_TIMEOUT_MS);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to transmit: %s", esp_err_to_name(ret));
    }
    // else {
    //     ESP_LOGI(TAG, "Successfully sent byte");
    // }
    
    i2c_give_mutex();
    
    return ret;
}