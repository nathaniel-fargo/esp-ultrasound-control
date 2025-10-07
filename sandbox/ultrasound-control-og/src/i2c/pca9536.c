#include "i2c/i2c_helper.h"
#include <stdint.h>
#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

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

/**
 * @brief Configure PCA9536 I/O pins for control and set default states.
 * Default state: HV power off (high), LV power off (low), LEDs off (low).
 *
 * @return esp_err_t ESP_OK if successful, otherwise an error code.
 */
esp_err_t pca9536_init() {

    esp_err_t ret;

    // // Set default output states: HV high (off), LEDs high (on), LV low (off)
    // uint8_t default_output = HV_POWER_BIT | LED_LV_BIT | LED_HV_BIT;
    // ret = i2c_write_byte(PCA9536_I2C_ADDRESS, OUTPUT_PORT_REGISTER, default_output);
    // if (ret != ESP_OK) {
    //     printf("[PCA9536] Error: Failed to set default output states. Error: %s\n", esp_err_to_name(ret));
    //     return ret;
    // }

    // Configure all pins as outputs
    uint8_t config_value = ~(HV_POWER_BIT | LV_POWER_BIT | LED_HV_BIT | LED_LV_BIT);
    ret = i2c_write_byte(PCA9536_I2C_ADDRESS, CONFIGURATION_REGISTER, config_value);
    if (ret != ESP_OK) {
        printf("[PCA9536] Error: Failed to configure I/O pins. Error: %s\n", esp_err_to_name(ret));
        return ret;
    }

    printf("[PCA9536] Initialized with default states successfully.\n");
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

    if (hv_on && !lv_on) {
        // hv can only be on if lv is also on
        return ESP_ERR_INVALID_ARG;
    }

    uint8_t output_value = 0x00;  // Start with all outputs low

    esp_err_t ret;

    // Read the current output value from the output port register
    uint8_t current_value;
    ret = i2c_read_byte(PCA9536_I2C_ADDRESS, OUTPUT_PORT_REGISTER, &current_value);
    if (ret != ESP_OK) {
        printf("[PCA9536] Error: Failed to read current outputs. Error: %s\n", esp_err_to_name(ret));
        return ret;
    }

    if (lv_on && !(current_value & LV_POWER_BIT)) {
        // if lv is on and the current value is 0, we need to turn it on first and then wait for 750ms
        output_value |= LV_POWER_BIT;
        output_value |= LED_LV_BIT;  // LED for LV on (high)
        output_value |= HV_POWER_BIT; // HV off (high)
        output_value &= ~LED_HV_BIT; // LED for HV off (low)
        ret = i2c_write_byte(PCA9536_I2C_ADDRESS, OUTPUT_PORT_REGISTER, output_value);
        if (ret != ESP_OK) {
            printf("[PCA9536] Error: Failed to turn on LV. Error: %s\n", esp_err_to_name(ret));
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
        ret = i2c_write_byte(PCA9536_I2C_ADDRESS, OUTPUT_PORT_REGISTER, output_value);
        if (ret != ESP_OK) {
            printf("[PCA9536] Error: Failed to set outputs. Error: %s\n", esp_err_to_name(ret));
            return ret;
        }
        // additional delay if either is turned on
        if (lv_on || hv_on) {
            vTaskDelay(pdMS_TO_TICKS(300));
        }
        printf("[PCA9536] Outputs updated: HV: %s, LV: %s\n", hv_on ? "ON" : "OFF", lv_on ? "ON" : "OFF");
    }

    return ESP_OK;
}