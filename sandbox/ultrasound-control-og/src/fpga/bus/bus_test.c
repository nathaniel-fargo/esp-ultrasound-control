#include "fpga/bus/bus_gpio.h"
#include "driver/gpio.h"

#include "fpga/bus/bus_status.h"
#include "util/initialize.h"
#include "esp_log.h"

static const char *TAG = "BUS_TEST";

void bus_test() {

    esp_err_t ret;

    ret = initialize_system();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Bus test initialization failed: %s", esp_err_to_name(ret));
        return;
    }

    // Create bundle for data pins only
    dedic_gpio_bundle_config_t gpio_bundle_config = {
        .gpio_array = data_pins,
        .array_size = sizeof(data_pins) / sizeof(data_pins[0]),  // 8 data pins
        .flags = {
            .in_en = 1,    // Enable input for data pins
            .out_en = 1,   // Enable output for all pins
            .in_invert = 0,
            .out_invert = 0
        },
    };

    ret = dedic_gpio_new_bundle(&gpio_bundle_config, &data_bundle);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to create GPIO bundle: %s", esp_err_to_name(ret));
        return;
    }

    // Configure OE pin
    gpio_config_t io_conf = {
        .pin_bit_mask = (1ULL << FPGA_OE_B),
        .mode = GPIO_MODE_OUTPUT,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .intr_type = GPIO_INTR_DISABLE
    };
    gpio_config(&io_conf);
    gpio_set_level(FPGA_OE_B, 1); // Initially output mode

    // Configure clock pin as regular GPIO
    io_conf.pin_bit_mask = (1ULL << FPGA_CLK);
    gpio_config(&io_conf);
    gpio_set_level(FPGA_CLK, 0);  // Initialize clock low

    // Configure SEN pin first
    io_conf.pin_bit_mask = (1ULL << FPGA_SEN);
    io_conf.mode = GPIO_MODE_INPUT;
    gpio_config(&io_conf);

}