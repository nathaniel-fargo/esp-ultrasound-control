#include "esp_err.h"
#include "esp_log.h"
#include "esp_wifi.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "friends/pca9536.h"
#include "control/init.h"
#include "control/system.h"
#include "control/task.h"
#include "cmd/config.h"
#include "cmd/uart.h"
#include "cmd/cmds.h"
#include "cmd/interface.h"
#include "bus/stream.h"
#include "wifi/init.h"
#include "wifi/socket.h"
#include "wifi/config.h"
#include "util/leds.h"
#include "util/gpio_intr.h"

static const char *TAG = "system";
static bool system_running = false;

esp_err_t start_system (void) {

    if (!get_system_initialized()) {
        ESP_LOGE(TAG, "System not initialized");
        return ESP_FAIL;
    }

    if (system_running) {
        ESP_LOGW(TAG, "System already running");
        return ESP_OK;
    }

    ESP_LOGI(TAG, "Starting system");

    esp_err_t ret = ESP_OK;

    // Initialize FPGA with proper error handling
    ret = init_fpga();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to initialize FPGA: %s", esp_err_to_name(ret));
        return ret;
    }

    ESP_LOGI(TAG, "FPGA initialized successfully");
    
    // Wait for WiFi to connect and get IP
    ESP_LOGI(TAG, "Waiting for WiFi connection to establish...");
    ret = wifi_wait_for_connection();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to establish WiFi connection");
        return ret;
    }
    
    // Log WiFi status after connection
    log_wifi_status();

    // Initialize WiFi streaming
    ret = wifi_stream_init();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to initialize WiFi streaming: %s", esp_err_to_name(ret));
        // Continue anyway, as this is not critical for basic functionality
    } else {
        // // Test the queue functionality
        // ESP_LOGI(TAG, "Testing WiFi queue functionality");
        // ret = wifi_test_queue();
        // if (ret != ESP_OK) {
        //     ESP_LOGW(TAG, "WiFi queue test failed: %s", esp_err_to_name(ret));
        //     // Continue anyway, as this is just a test
        // } else {
        //     ESP_LOGI(TAG, "WiFi queue test passed");
        // }
    }
    
    // Mark system as initialized
    system_running = true;
    ESP_LOGI(TAG, "System started successfully");

    return ESP_OK;
}

esp_err_t stop_system (void) {

    ESP_LOGI(TAG, "Stopping system");
    
    // Add system shutdown steps here
    // Make sure to yield periodically during long operations
    vTaskDelay(pdMS_TO_TICKS(10));

    // Removed deinit_gpio_interrupts call to keep GPIO interrupts active for wakeup
    
    pca9536_set_outputs(0, 0);
    
    // Mark system as not initialized
    system_running = false;
    ESP_LOGI(TAG, "System stopped successfully");

    if (!system_running) {
        return ESP_OK;
    }
    
    return ESP_OK;
}

bool get_system_running(void) {
    return system_running && get_system_initialized();
}

