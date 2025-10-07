#include "friends/i2c_helper.h"
#include <stdint.h>
#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "cmd/uart.h"
#include "esp_log.h"

#define PCA9536_I2C_ADDRESS 0x41  // Replace with the actual I2C address if different

// Register addresses
#define INPUT_PORT_REGISTER 0x00
#define OUTPUT_PORT_REGISTER 0x01
#define POLARITY_INVERSION_REGISTER 0x02
#define CONFIGURATION_REGISTER 0x03

// Bit masks for control signals
#define HV_POWER_BIT 0x08  // IO3
#define LV_POWER_BIT 0x04  // IO2
#define LED_HV_BIT 0x02    // IO1
#define LED_LV_BIT 0x01    // IO0

// TAG for logging
static const char *TAG = "PCA9536";
static i2c_master_dev_handle_t pca9536_dev_handle = NULL;

/**
 * @brief Initialize the PCA9536 device.
 * 
 * @return esp_err_t ESP_OK if successful, otherwise an error code.
 */
esp_err_t pca9536_create_device(void) {
    if (pca9536_dev_handle != NULL) {
        // Already initialized
        return ESP_OK;
    }
    
    esp_err_t ret = i2c_create_device(PCA9536_I2C_ADDRESS, &pca9536_dev_handle);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to create PCA9536 device handle: %s", esp_err_to_name(ret));
        return ret;
    }
    
    ESP_LOGI(TAG, "PCA9536 device handle created successfully");
    return ESP_OK;
}

/**
 * @brief Remove the PCA9536 device handle.
 * 
 * @return esp_err_t ESP_OK if successful, otherwise an error code.
 */
esp_err_t pca9536_deinit(void) {
    if (pca9536_dev_handle == NULL) {
        // Already removed
        return ESP_OK;
    }
    
    esp_err_t ret = i2c_remove_device(pca9536_dev_handle);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to remove PCA9536 device handle: %s", esp_err_to_name(ret));
        return ret;
    }
    
    pca9536_dev_handle = NULL;
    ESP_LOGI(TAG, "PCA9536 device handle removed successfully");
    return ESP_OK;
}

/**
 * @brief Configure PCA9536 I/O pins for control and set default states.
 * Default state: HV power off (high), LV power off (low), LEDs off (low).
 *
 * @return esp_err_t ESP_OK if successful, otherwise an error code.
 */
esp_err_t pca9536_init() {
    esp_err_t ret;
    
    // Create device handle if it doesn't exist
    ret = pca9536_create_device();
    if (ret != ESP_OK) {
        return ret;
    }

    // Configure all pins as outputs
    uint8_t config_value = ~(HV_POWER_BIT | LV_POWER_BIT | LED_HV_BIT | LED_LV_BIT);
    ret = i2c_device_write_byte(pca9536_dev_handle, CONFIGURATION_REGISTER, config_value);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Error: Failed to configure I/O pins. Error: %s\n", esp_err_to_name(ret));
        return ret;
    }

    ESP_LOGI(TAG, "Initialized with default states successfully.");
    return ESP_OK;
}

/**
 * @brief Update the output port register to control HV power, LV power, and LEDs.
 *
 * @param hv_on Set to 1 to turn on HV power, 0 to turn it off.
 * @param lv_on Set to 1 to turn on LV power, 0 to turn it off.
 * @return esp_err_t ESP_OK if successful, otherwise an error code.
 */
esp_err_t pca9536_set_outputs(uint8_t hv_on, uint8_t lv_on) {
    // ESP_LOGI(TAG, "Setting outputs: HV: %s, LV: %s", hv_on ? "ON" : "OFF", lv_on ? "ON" : "OFF");

    // if (lv_on && !hv_on) {
    //     ESP_LOGW(TAG, "HV on overrrrrride");
    //     hv_on = 1;
    // }

    if (hv_on && !lv_on) {
        // hv can only be on if lv is also on
        ESP_LOGE(TAG, "HV can only be on if LV is also on");
        return ESP_ERR_INVALID_ARG;
    }

    if (!lv_on) {
        clear_uart_status();
    }

    uint8_t output_value = 0x00;  // Start with all outputs low
    esp_err_t ret;

    // Read the current output value from the output port register
    uint8_t current_value;
    ret = i2c_device_read_byte(pca9536_dev_handle, OUTPUT_PORT_REGISTER, &current_value);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Error: Failed to read current outputs. Error: %s", esp_err_to_name(ret));
        return ret;
    }

    if (lv_on && !(current_value & LV_POWER_BIT)) {
        // if lv is on and the current value is 0, we need to turn it on first and then wait for 750ms
        output_value |= LV_POWER_BIT;
        output_value |= LED_LV_BIT;  // LED for LV on (high)
        output_value |= HV_POWER_BIT; // HV off (high)
        output_value &= ~LED_HV_BIT; // LED for HV off (low)
        ret = i2c_device_write_byte(pca9536_dev_handle, OUTPUT_PORT_REGISTER, output_value);
        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "Error: Failed to turn on LV. Error: %s", esp_err_to_name(ret));
            return ret;
        }
        vTaskDelay(pdMS_TO_TICKS(1500));
        current_value = output_value;
    }

    output_value = 0x00;

    // Set HV power (active low)
    if (!hv_on) {
        output_value |= HV_POWER_BIT;  // HV off (high)
    }
    // Set LED for HV (active high)
    else {
        output_value |= LED_HV_BIT;  // LED for HV on (high)
    }
    if (lv_on) {
        output_value |= LV_POWER_BIT;  // LV on (high)
        output_value |= LED_LV_BIT;  // LED for LV on (high)
    }

    if (output_value != current_value) {
        // Write the updated value to the output port register
        ret = i2c_device_write_byte(pca9536_dev_handle, OUTPUT_PORT_REGISTER, output_value);
        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "Error: Failed to set outputs. Error: %s", esp_err_to_name(ret));
            return ret;
        }

        // additional delay if either is turned on
        if (lv_on || hv_on) {
            vTaskDelay(pdMS_TO_TICKS(300));
        }
        ESP_LOGI(TAG, "Outputs updated: HV: %s, LV: %s", hv_on ? "ON" : "OFF", lv_on ? "ON" : "OFF");
    }
    

    return ESP_OK;
}

/**
 * @brief Get the current state of the outputs.
 * 
 * @param hv_on Pointer to store the HV state.
 * @param lv_on Pointer to store the LV state.
 * @return esp_err_t ESP_OK if successful, otherwise an error code.
 */
esp_err_t pca9536_get_outputs(uint8_t *hv_on, uint8_t *lv_on) {
    // Ensure device handle exists
    if (pca9536_dev_handle == NULL) {
        esp_err_t ret = pca9536_init();
        if (ret != ESP_OK) {
            return ret;
        }
    }
    
    uint8_t current_value;
    esp_err_t ret = i2c_device_read_byte(pca9536_dev_handle, OUTPUT_PORT_REGISTER, &current_value);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Error: Failed to read current outputs. Error: %s", esp_err_to_name(ret));
        return ret;
    }

    *hv_on = (current_value & HV_POWER_BIT) ? 0 : 1; // HV is active low
    *lv_on = (current_value & LV_POWER_BIT) ? 1 : 0;

    return ESP_OK;
}