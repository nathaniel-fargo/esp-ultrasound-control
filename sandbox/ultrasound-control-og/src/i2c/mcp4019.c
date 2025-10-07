#include "i2c/i2c_helper.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include <stdio.h>
#include <stdint.h>

#define MCP4019_I2C_ADDRESS 0b0101111
#define MCP4019_RESISTANCE 10000

#define LM3488_VREF 1.26

#define R_FB1 298000 // 298k, upper resistance
#define R_FB2 3300 // 3.3k, additional lower resistance

static const char *TAG = "MCP4019";

/**
 * @brief Write data to a MCP4019 register with error checking.
 * 
 * @param data Data to write to the register.
 * @return esp_err_t ESP_OK if successful, otherwise an error code.
 */
esp_err_t mcp4019_write_register(uint8_t data) {
    esp_err_t ret = i2c_send_byte(MCP4019_I2C_ADDRESS, data);
    vTaskDelay(pdMS_TO_TICKS(100));
    if (ret != ESP_OK) {
        printf("[MCP4019] Error: Failed to write to register, error: %s\n", esp_err_to_name(ret));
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

    // valid range of voltage is 30V to 90V [CAN BE MODIFIED]
    if (voltage < 30.0f || voltage > 90.0f) {
        ESP_LOGE(TAG, "Voltage out of range (30V to 90V)");
        return ESP_ERR_INVALID_ARG;
    } else {
        ESP_LOGI(TAG, "Setting output voltage to %fV", voltage);
    }

    // Calculate the feedback resistance
    float r_fb = (LM3488_VREF * R_FB1) / (voltage - LM3488_VREF) - R_FB2;

    // Set the resistance of the MCP4019
    return mcp4019_set_resistance((uint32_t)r_fb);
}

/**
 * @brief Get the output voltage of the LM3488 buck regulator.
 * 
 * @return float The output voltage in volts. (UNTESTED)
 */
float lm3488_get_output_voltage() {
    // Read the resistance of the MCP4019
    uint8_t wiper_position;
    esp_err_t ret = i2c_read_byte(MCP4019_I2C_ADDRESS, 0x00, &wiper_position);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to read wiper position, error: %s", esp_err_to_name(ret));
        return -1.0f;
    }

    // Calculate the feedback resistance
    float r_fb = (float)wiper_position / 127.0f * (R_FB1 + R_FB2);

    // Calculate the output voltage
    return (LM3488_VREF * R_FB1) / (r_fb + R_FB2) + LM3488_VREF;
}