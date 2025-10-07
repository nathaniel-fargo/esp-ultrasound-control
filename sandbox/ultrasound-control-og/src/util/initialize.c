#include <stdio.h>
#include "esp_err.h"
#include "esp_log.h"

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"

#include "util/file_system.h"
#include "util/gpio_config.h"

#include "i2c/mcp4019.h"
#include "i2c/tps65400.h"
#include "i2c/pca9536.h"
#include "i2c/pcf8574.h"
#include "i2c/i2c_helper.h"

#include "fpga/program_fpga.h"
#include "fpga/fpga_uart.h"

#include "wifi/wifi_config.h"
#include "ultrasound/ultrasound_cmd.h"


esp_err_t init_gpio(void) {
    gpio_config_t io_conf = {
        .intr_type = GPIO_INTR_DISABLE,
        .mode = GPIO_MODE_INPUT,
        .pin_bit_mask = GPIO_INPUT_PIN_SEL,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE
    };
    return gpio_config(&io_conf);
}

esp_err_t initialize_system () {

    // error checking
    esp_err_t ret;

    // get UART ready
    fpga_uart_init();
    // Reset FPGA
    write_fpga_uart_16((CMD_RESET_CORE << 8) | 0x00);
    
    // Initialize I2C
    ret = i2c_master_init(5, 4); // Set SDA to GPIO 5, SCL to GPIO 4
    if (ret != ESP_OK) {
        printf("[INIT] I2C initialization failed: %s\n", esp_err_to_name(ret));
        printf("[INIT] Quitting...\n");
        return ret;
    }

    // Setup the PCA9536, write default values
    pca9536_init();

    // configure the TPS65400
    // ret = configure_tps65400();
    // if (ret != ESP_OK) {
    //     printf("[INIT] TPS65400 configuration failed: %s\n", esp_err_to_name(ret));
    //     return ret;
    // }

    // Initialize GPIO
    ret = init_gpio();
    if (ret != ESP_OK) {
        printf("[INIT] GPIO initialization failed: %s\n", esp_err_to_name(ret));
        return ret;
    }

    // do some file system testing
    ret = init_filesystem();
    if (ret != ESP_OK) {
        printf("[INIT] File system initialization failed: %s\n", esp_err_to_name(ret));
        return ret;
    } else {
        printf("[INIT] File system initialized\n");
    }

    // Wait for switch to go on
    if (gpio_get_level(GPIO_SWITCH_PIN) == 0) {
        printf("[INIT] Waiting for switch to go on...\n");
        pcf8574_write_LEDs(0x18); // turn on 2 leds
        pca9536_set_outputs(0, 0); // LV off
        while (gpio_get_level(GPIO_SWITCH_PIN) == 0) {
            vTaskDelay(pdMS_TO_TICKS(100));
        }
    }
    

    // Initialize WiFi in station mode
    printf("[INIT] Initializing WiFi...\n");
    ret = wifi_init_ap_with_socket();
    if (ret != ESP_OK) {
        printf("[INIT] WiFi initialization failed: %s\n", esp_err_to_name(ret));
        return ret;
    }

    ret = pcf8574_write_LEDs(0xA0); // Pattern LEDs

    // Configure WiFi for maximum performance
    configure_wifi_performance();

    // Set the output voltage to 31V
    lm3488_set_output_voltage(31.0f);

    // pattern LEDs
    ret = pcf8574_write_LEDs(0x33); // Pattern LEDs

    // Turn on the HV power
    pca9536_set_outputs(1, 1); // HV on, LV on

    // read out power supply stuff
    print_tps65400_status();

    // Program FPGA
    char* fpga_bin = "Top.bin";
    ret = program_fpga(fpga_bin);
    if (ret != ESP_OK) {
        printf("[FPGA] Programming failed: %s\n", esp_err_to_name(ret));
        printf("[uC] Quitting...\n");
        return ret;
    }

    printf("[INIT] Finished initialization\n");
    return ESP_OK;

}

esp_err_t initialize_minimal() {

    // time delay
    vTaskDelay(pdMS_TO_TICKS(1000));

    // error checking
    esp_err_t ret;

    // get UART ready
    fpga_uart_init();
    // Reset FPGA
    write_fpga_uart_16((CMD_RESET_CORE << 8) | 0x00);

    // Initialize I2C
    ret = i2c_master_init(5, 4); // Set SDA to GPIO 5, SCL to GPIO 4
    if (ret != ESP_OK) {
        printf("[INIT] I2C initialization failed: %s\n", esp_err_to_name(ret));
        return ret;
    }

    // Setup the PCA9536
    pca9536_init();
    
    // Turn off both HV and LV power
    pca9536_set_outputs(0, 0);

    // Set LED pattern to 0xBB
    ret = pcf8574_write_LEDs(0xBB);
    if (ret != ESP_OK) {
        printf("[INIT] LED initialization failed: %s\n", esp_err_to_name(ret));
        return ret;
    }

    printf("[INIT] Minimal initialization complete\n");
    return ESP_OK;
}
