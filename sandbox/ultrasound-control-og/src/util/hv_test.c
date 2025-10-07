#include <stdio.h>
#include "esp_err.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "i2c/mcp4019.h"
#include "i2c/tps65400.h"
#include "i2c/pca9536.h"
#include "i2c/pcf8574.h"
#include "i2c/i2c_helper.h"
#include "util/initialize.h"

static const char *TAG = "HV_TEST";

esp_err_t start_hv_test(void) {
    esp_err_t ret;

    // Do minimal initialization
    ret = initialize_minimal();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Minimal initialization failed: %s", esp_err_to_name(ret));
        return ret;
    }

    // Turn on LV power first
    ESP_LOGI(TAG, "Turning on LV power...");
    pca9536_set_outputs(0, 1); // HV off, LV on

    // Wait for LV power to stabilize
    vTaskDelay(pdMS_TO_TICKS(700));

    // Read power supply status
    print_tps65400_status();

    // Set voltage to 50V
    lm3488_set_output_voltage(50.0f);
    
    // Turn on HV power
    ESP_LOGI(TAG, "Turning on HV power...");
    pca9536_set_outputs(1, 1); // HV on, LV on

    // Wait for HV power to stabilize
    vTaskDelay(pdMS_TO_TICKS(500));

    ESP_LOGI(TAG, "HV test complete - both supplies are on");
    return ESP_OK;
} 