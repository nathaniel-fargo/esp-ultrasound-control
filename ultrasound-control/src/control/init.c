#include <sys/stat.h>
#include <string.h>
#include <stdio.h>
#include <stdlib.h>
#include <errno.h>
#include "esp_err.h"
#include "esp_log.h"
#include "esp_littlefs.h"
#include "esp_event.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "driver/uart.h"
#include "gpio/i2c.h"
#include "gpio/afe.h"
#include "gpio/pulser.h"
#include "gpio/fpga.h"
#include "gpio/bus.h"
#include "gpio/tactile.h"
#include "util/shutdown.h"
#include "util/leds.h"
#include "control/init.h"
#include "control/task.h"
#include "friends/i2c_helper.h"
#include "friends/lm3488.h"
#include "friends/pca9536.h"
#include "friends/pcf8574.h"
#include "friends/tps65400.h"
#include "friends/program_fpga.h"
#include "cmd/uart.h"
#include "cmd/config.h"
#include "cmd/cmds.h"
#include "cmd/interface.h"
#include "bus/stream.h"
#include "wifi/init.h"
#include "wifi/socket.h"

// TAG for logging
static const char *TAG = "init";

static bool system_initialized = false;

esp_err_t init_gpio () {

    // Demote gpio logs to ERROR
    esp_log_level_set("gpio", ESP_LOG_ERROR);
    
    // init tactile gpio as well as ultrasound control gpio
    gpio_config_t config_outputs = {
        .pin_bit_mask = (1ULL << GPIO_ECHO_PROF) | 
                        (1ULL << GPIO_ECHO_PDN) | 
                        (1ULL << GPIO_PULSE_RESET) | 
                        (1ULL << GPIO_PULSE_PDN) | 
                        (1ULL << GPIO_PULSE_CRC_EN) | 
                        (1ULL << SERIAL_OUT_GPIO_PIN) |
                        (1ULL << CCLK_GPIO_PIN) |
                        (1ULL << FPGA_OE_B) |
                        (1ULL << FPGA_CLK),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE
    };

    gpio_set_level(GPIO_PULSE_RESET, 0);
    gpio_set_level(GPIO_PULSE_PDN, 0);
    gpio_set_level(GPIO_ECHO_PDN, 0);
    gpio_set_level(GPIO_ECHO_PROF, 0);
    gpio_set_level(GPIO_PULSE_CRC_EN, 0);
    gpio_set_level(SERIAL_OUT_GPIO_PIN, 0);
    gpio_set_level(CCLK_GPIO_PIN, 1);
    gpio_set_level(FPGA_OE_B, 0);
    gpio_set_level(FPGA_CLK, 1);

    esp_err_t ret = gpio_config(&config_outputs);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to initialize output GPIO");
        return ret;
    }

    // Configure PROGRAM_B with pull-up enabled (matching original implementation)
    gpio_config_t program_b_config = {
        .pin_bit_mask = (1ULL << PROGRAM_B_GPIO_PIN),
        .mode = GPIO_MODE_OUTPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE
    };

    gpio_set_level(PROGRAM_B_GPIO_PIN, 1);
    
    ret = gpio_config(&program_b_config);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to initialize PROGRAM_B GPIO");
        return ret;
    }

    // Configure TSHUT with pull-down, other inputs with pull-up
    gpio_config_t config_inputs_pulldown = {
        .pin_bit_mask = (1ULL << GPIO_PULSE_CRC_ERR) |
                        (1ULL << GPIO_PULSE_TSHUT),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_ENABLE,
        .intr_type = GPIO_INTR_DISABLE
    };

    gpio_config_t config_inputs_pullup = {
        .pin_bit_mask = (1ULL << GPIO_BUTTON_PIN) |
                        (1ULL << GPIO_SWITCH_PIN),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_ENABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE
    };
    
    // Configure INIT_B and DONE with no pull-up/pull-down (matching original implementation)
    gpio_config_t fpga_status_pins = {
        .pin_bit_mask = (1ULL << INIT_B_GPIO_PIN) |
                        (1ULL << DONE_GPIO_PIN),
        .mode = GPIO_MODE_INPUT,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .intr_type = GPIO_INTR_DISABLE
    };

    ret = gpio_config(&config_inputs_pulldown);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to initialize TSHUT GPIO");
        return ret;
    }
    
    ret = gpio_config(&config_inputs_pullup);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to initialize input GPIO");
        return ret;
    }
    
    ret = gpio_config(&fpga_status_pins);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to initialize FPGA status pins");
        return ret;
    }
    
    return ESP_OK;
}

esp_err_t init_i2c () {
    
    // initialize i2c
    esp_err_t ret = i2c_master_init(I2C_SDA_PIN, I2C_SCL_PIN);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to initialize I2C: %s", esp_err_to_name(ret));
        return ret;
    }

    // Initialize all I2C devices
    ret = lm3488_init();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to initialize LM3488: %s", esp_err_to_name(ret));
        return ret;
    }

    ret = pca9536_init();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to initialize PCA9536: %s", esp_err_to_name(ret));
        return ret;
    }

    ret = pcf8574_init();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to initialize PCF8574: %s", esp_err_to_name(ret));
        return ret;
    }

    ret = tps65400_init();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to initialize TPS65400: %s", esp_err_to_name(ret));
        return ret;
    }

    // // initialize lm3488
    // config_set_voltage(30.0f);

    // // turn off high voltage
    // uint8_t hv_on = 0;
    // uint8_t lv_on = 0;
    // pca9536_get_outputs(&hv_on, &lv_on);
    // pca9536_set_outputs(0, lv_on);

    // write leds to pcf8574
    xTaskCreate(led_task, "led_task", 4096, NULL, 4, NULL);

    led_command_t led_state = {
        .state = LED_STATE_CUSTOM,
        .pattern = 0x01
    };
    xQueueSend(led_queue, &led_state, portMAX_DELAY);

    return ESP_OK;
}

esp_err_t init_filesystem() {
    esp_vfs_littlefs_conf_t conf = {
        .base_path = "/littlefs",           // Mount point
        .partition_label = "storage",       // Must match partition label from CSV
        .format_if_mount_failed = false     // Prevent formatting if can't mount
    };

    esp_err_t ret = esp_vfs_littlefs_register(&conf);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Error mounting LittleFS (%s)\n", esp_err_to_name(ret));
        return ret;
    }

    ESP_LOGI(TAG, "LittleFS mounted at /littlefs");
    
    // Check if Top.bin exists in LittleFS
    struct stat st;
    if (stat("/littlefs/Top.bin", &st) != 0) {
        ESP_LOGE(TAG, "Top.bin not found in LittleFS!");
        return ESP_FAIL;
    } else {
        ESP_LOGI(TAG, "Top.bin exists in LittleFS (size: %ld bytes)", st.st_size);
    }

    return ESP_OK;
}

esp_err_t init_fpga () {
    esp_err_t ret;
    
    ESP_LOGI(TAG, "Initializing FPGA");

    // turn on low voltage
    ret = pca9536_set_outputs(0, 1);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to set PCA9536 outputs: %s", esp_err_to_name(ret));
        return ret;
    }
    
    // Add a longer delay after I2C operations to ensure they complete
    vTaskDelay(pdMS_TO_TICKS(200));

    ESP_LOGI(TAG, "Sending reset commands");

    // reset via uart, and send ping
    send_cmd(CMD_RESET_CORE, 0x01);
    esp_rom_delay_us(5);
    send_cmd(CMD_GET_CORE_STATUS, 0x01);

    vTaskDelay(pdMS_TO_TICKS(50));

    ESP_LOGI(TAG, "Waiting for FPGA to respond");

    // check and see if fpga is responding
    uint8_t timeout = 5;
    while (timeout > 0) {
        if (get_uart_status()) {
            ESP_LOGI(TAG, "FPGA is found");
            config_fpga();
            return ESP_OK; // uart is alive, fpga is alive
        }
        esp_rom_delay_us(10);
        timeout--;
    }

    ESP_LOGI(TAG, "FPGA is not responding, programming FPGA");
    
    // Double-check that the bitstream file exists before attempting to program
    struct stat st;
    if (stat("/littlefs/Top.bin", &st) != 0) {
        ESP_LOGE(TAG, "Top.bin not found in LittleFS before programming! (errno=%d: %s)", 
                 errno, strerror(errno));
        // Don't try to remount - this could cause deadlocks with LittleFS
        return ESP_FAIL;
    } else {
        ESP_LOGI(TAG, "Top.bin verified before programming (size: %ld bytes)", st.st_size);
    }
    
    timeout = 2;
    ret = program_fpga("Top.bin");
    while (ret != ESP_OK && timeout > 0) {
        vTaskDelay(pdMS_TO_TICKS(1000));
        ESP_LOGE(TAG, "Failed to program FPGA, retrying...");
        ret = program_fpga("Top.bin");
        timeout--;
    }

    esp_rom_delay_us(5);

    config_fpga();
    
    return ret;
}

esp_err_t init_system (init_config_t *config) {
    esp_err_t err = ESP_OK;
    
    // Create the default event loop first
    err = esp_event_loop_create_default();
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to create event loop: %s", esp_err_to_name(err));
        return err;
    }
    
    if (config->init_shutdown) {
        err = init_shutdown_handler();
        if (err != ESP_OK) return err;
    }
    if (config->init_gpio) {
        err = init_gpio();
        if (err != ESP_OK) return err;
    }

    if (gpio_get_level(GPIO_BUTTON_PIN) == 0) {
        ESP_LOGI(TAG, "Button pressed, entering bootloader mode");
        // we are in bootloader mode
        return ESP_FAIL;
    }

    if (config->init_i2c) {
        err = init_i2c();
        if (err != ESP_OK) return err;
        if (config->init_hv) {
            err = pca9536_set_outputs(1, 1);
            if (err != ESP_OK) return err;
        }
    }

    ESP_LOGI(TAG, "Heap memory before wifi init: %lu bytes", esp_get_minimum_free_heap_size());
    
    if (config->init_wifi) {
        // Configure WiFi connectivity enforcement
        err = wifi_set_enforce_connectivity(config->enforce_wifi);
        if (err != ESP_OK) {
            ESP_LOGW(TAG, "Failed to set WiFi connectivity enforcement: %s", esp_err_to_name(err));
            // Continue despite this error
        }
        ESP_LOGI(TAG, "WiFi connectivity enforcement: %s", config->enforce_wifi ? "enabled" : "disabled");
        // start wifi
        err = wifi_init();
        if (err != ESP_OK) {
            ESP_LOGE(TAG, "Failed to initialize WiFi: %s", esp_err_to_name(err));
        } else {
            // Log detailed WiFi status information
            ESP_LOGI(TAG, "Checking WiFi connection status...");
            log_wifi_status();
        }
    }

    ESP_LOGI(TAG, "Heap memory after wifi init: %lu bytes", esp_get_minimum_free_heap_size());

    if (config->init_uart) {
        err = init_uart();
        if (err != ESP_OK) return err;
    }
    if (config->init_bus_stream) {
        err = init_bus_stream();
        if (err != ESP_OK) return err;
    }
    if (config->init_filesystem) {
        err = init_filesystem();
        if (err != ESP_OK) return err;
    }
    if (config->init_fpga) {
        err = init_fpga();
        if (err != ESP_OK) return err;
    }
    if (config->init_ctrl) {
        err = init_control_task();
        if (err != ESP_OK) return err;
    }

    ESP_LOGI(TAG, "Initialized system");
    system_initialized = true;
    return ESP_OK;
}

bool get_system_initialized() {
    return system_initialized;
}
