#include "friends/i2c_helper.h"
#include "esp_err.h"
#include <stdint.h>
#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"

#define PCF8574_ADDRESS 0x20 // 7-bit address for PCF8574 (0100000)

static const char *TAG = "PCF8574";
static i2c_master_dev_handle_t pcf8574_dev_handle = NULL;

/**
 * @brief Initialize the PCF8574 device.
 * 
 * @return esp_err_t ESP_OK if successful, otherwise an error code.
 */
esp_err_t pcf8574_init(void) {
    if (pcf8574_dev_handle != NULL) {
        // Already initialized
        return ESP_OK;
    }
    
    esp_err_t ret = i2c_create_device(PCF8574_ADDRESS, &pcf8574_dev_handle);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to create PCF8574 device handle: %s", esp_err_to_name(ret));
        return ret;
    }
    
    ESP_LOGI(TAG, "PCF8574 device initialized successfully");
    return ESP_OK;
}

/**
 * @brief Deinitialize the PCF8574 device.
 * 
 * @return esp_err_t ESP_OK if successful, otherwise an error code.
 */
esp_err_t pcf8574_deinit(void) {
    if (pcf8574_dev_handle == NULL) {
        // Already deinitialized
        return ESP_OK;
    }
    
    esp_err_t ret = i2c_remove_device(pcf8574_dev_handle);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to remove PCF8574 device handle: %s", esp_err_to_name(ret));
        return ret;
    }
    
    pcf8574_dev_handle = NULL;
    ESP_LOGI(TAG, "PCF8574 device deinitialized successfully");
    return ESP_OK;
}

/**
 * @brief Write data to the PCF8574 to control LEDs.
 * 
 * @param data The data to write to the PCF8574.
 * @return esp_err_t ESP_OK if successful, otherwise an error code.
 */
esp_err_t pcf8574_write_LEDs(uint8_t data) {
    // Ensure device handle exists
    if (pcf8574_dev_handle == NULL) {
        esp_err_t ret = pcf8574_init();
        if (ret != ESP_OK) {
            return ret;
        }
    }
    
    // Send the byte to the PCF8574
    esp_err_t ret = i2c_device_send_byte(pcf8574_dev_handle, data);
    return ret;
}
