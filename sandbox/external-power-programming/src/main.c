#include <stdint.h>
#include <stdio.h>

#include "i2c_helper.h"
#include "tps65400.h"
#include "pca9536.h"
#include "mcp4019.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"


void app_main() {
    esp_err_t ret;

    // Initialize I2C
    ret = i2c_master_init(21, 22); // Set SDA to GPIO 21, SCL to GPIO 22
    if (ret != ESP_OK) {
        printf("I2C initialization failed: %s\n", esp_err_to_name(ret));
        return;
    }

    // Configure the PCA9536
    pca9536_init();

    // Configure the TPS65400
    configure_tps65400();

    // do a delay
    vTaskDelay(pdMS_TO_TICKS(1000)); // Convert milliseconds to FreeRTOS ticks

    // Turn on the LV power
    pca9536_set_outputs(0, 1); // HV off, LV on

    // wait a little bit
    vTaskDelay(pdMS_TO_TICKS(1000)); // Convert milliseconds to FreeRTOS ticks

    lm3488_set_output_voltage(30.0f);


    // turn on the HV power
    pca9536_set_outputs(1, 1); // HV on, LV on

    // wait a little bit
    vTaskDelay(pdMS_TO_TICKS(1000)); // Convert milliseconds to FreeRTOS ticks

    // turn off the power
    // pca9536_set_outputs(0, 0); // HV off, LV off

    printf("Slowly ramping voltage (1V/s)");

    float voltage;
    for (int i = 30; i < 80; i ++) {
        voltage = (float)i;
        printf("Setting voltage to %f\n", voltage);
        ret = lm3488_set_output_voltage(voltage);
        if (ret != ESP_OK) {
            printf("Error setting voltage: %s\n", esp_err_to_name(ret));
            break;
        }
        vTaskDelay(pdMS_TO_TICKS(2000)); // Convert milliseconds to FreeRTOS ticks
    }

    printf("Ramping down to 65");
    for (int i = 80; i >= 65; i --) {
        voltage = (float)i;
        printf("Setting voltage to %f\n", voltage);
        ret = lm3488_set_output_voltage(voltage);
        if (ret != ESP_OK) {
            printf("Error setting voltage: %s\n", esp_err_to_name(ret));
            break;
        }
        vTaskDelay(pdMS_TO_TICKS(1000)); // Convert milliseconds to FreeRTOS ticks
    }


    lm3488_set_output_voltage(65.0f);

    printf("Done\n");

    // */
}


