#include "friends/i2c_helper.h"
#include "friends/lm3488.h"
#include "math.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include <stdio.h>
#include <stdint.h>

#define MCP4019_I2C_ADDRESS 0b0101111
#define MCP4019_RESISTANCE 10000

#define LM3488_VREF 1.26f

#define R_FB1 298000 // 298k, upper resistance
#define R_FB2 3300 // 3.3k, additional lower resistance

#define R_DEFAULT 5000 // 5k, default resistance

static const char *TAG = "LM3488";
static i2c_master_dev_handle_t mcp4019_dev_handle = NULL;

static uint32_t mcp4019_current_resistance = R_DEFAULT;

/**
 * @brief Initialize the MCP4019 device.
 * 
 * @return esp_err_t ESP_OK if successful, otherwise an error code.
 */
esp_err_t lm3488_init(void) {
    if (mcp4019_dev_handle != NULL) {
        // Already initialized
        return ESP_OK;
    }
    
    esp_err_t ret = i2c_create_device(MCP4019_I2C_ADDRESS, &mcp4019_dev_handle);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to create MCP4019 device handle: %s", esp_err_to_name(ret));
        return ret;
    }
    
    ESP_LOGI(TAG, "MCP4019 device initialized successfully");
    return ESP_OK;
}

/**
 * @brief Deinitialize the MCP4019 device.
 * 
 * @return esp_err_t ESP_OK if successful, otherwise an error code.
 */
esp_err_t lm3488_deinit(void) {
    if (mcp4019_dev_handle == NULL) {
        // Already deinitialized
        return ESP_OK;
    }
    
    esp_err_t ret = i2c_remove_device(mcp4019_dev_handle);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to remove MCP4019 device handle: %s", esp_err_to_name(ret));
        return ret;
    }
    
    mcp4019_dev_handle = NULL;
    ESP_LOGI(TAG, "MCP4019 device deinitialized successfully");
    return ESP_OK;
}

/**
 * @brief Write data to a MCP4019 register with error checking.
 * 
 * @param data Data to write to the register.
 * @return esp_err_t ESP_OK if successful, otherwise an error code.
 */
esp_err_t mcp4019_write_register(uint8_t data) {
    if (mcp4019_dev_handle == NULL) {
        esp_err_t ret = lm3488_init();
        if (ret != ESP_OK) {
            return ret;
        }
    }
    
    esp_err_t ret = i2c_device_send_byte(mcp4019_dev_handle, data);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Error: Failed to write to register, error: %s\n", esp_err_to_name(ret));
    } 
    return ret;
}

/**
 * @brief Set the resistance of the MCP4019 digital potentiometer.
 * 
 * @param resistance The resistance value to set in ohms.
 * @return esp_err_t ESP_OK if successful, otherwise an error code.
 */
esp_err_t mcp4019_set_resistance(uint32_t resistance) {
    // valid range of resistance is 1k to 10k ohms (90V - 30V) [CAN BE MODIFIED]
    if (resistance < 1000 || resistance > 10000) {
        ESP_LOGE(TAG, "Resistance out of range (1k to 10k ohms)");
        return ESP_ERR_INVALID_ARG;
    }

    // Calculate the wiper position
    uint8_t wiper_position = (uint8_t)((float)resistance / (float)(MCP4019_RESISTANCE) * 127.0f);

    mcp4019_current_resistance = resistance;

    // Write the wiper position to the MCP4019
    return mcp4019_write_register(wiper_position);
}

/**
 * @brief Set the output voltage of the LM3488 buck regulator.
 * 
 * @param voltage The output voltage to set in volts.
 * @return esp_err_t ESP_OK if successful, otherwise an error code.
 */
esp_err_t lm3488_set_output_voltage(float voltage) {
    // valid range of voltage is 30V to 80V [CAN BE MODIFIED]
    if (voltage < 30.0f || voltage > 80.0f) {
        ESP_LOGE(TAG, "Voltage out of range (30V to 90V)");
        if (voltage < 30.0f) {
            voltage = 30.0f;
            ESP_LOGI(TAG, "Setting output voltage to 30V");
        } else {
            voltage = 70.0f;
            ESP_LOGI(TAG, "Setting output voltage to 70V");
        }
    } else {
        ESP_LOGI(TAG, "Setting output voltage to %fV", voltage);
    }

    // Calculate the feedback resistance
    float r_fb = (LM3488_VREF * R_FB1) / (voltage - LM3488_VREF) - R_FB2;

    // Get current voltage
    float current_voltage = lm3488_get_output_voltage();
    // ESP_LOGI(TAG, "Current voltage: %fV", current_voltage);

    // Set the resistance of the MCP4019
    esp_err_t ret = mcp4019_set_resistance((uint32_t)r_fb);

    // set delay time to be voltage difference * 10ms
    vTaskDelay(pdMS_TO_TICKS((uint32_t)(fabs(voltage - current_voltage) * 5)));

    // Set the resistance of the MCP4019
    return ret;
}

/**
 * @brief Get the output voltage of the LM3488 buck regulator.
 * 
 * @return float The output voltage in volts. (UNTESTED)
 */
float lm3488_get_output_voltage () {

    // Calculate the output voltage
    return (LM3488_VREF * R_FB1) / (mcp4019_current_resistance + R_FB2) + LM3488_VREF;

}