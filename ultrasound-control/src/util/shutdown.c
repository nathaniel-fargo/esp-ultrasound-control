#include "esp_system.h"
#include "esp_err.h"
#include "esp_log.h"
#include "esp_event.h"
#include "esp_sleep.h"
#include "soc/rtc_cntl_reg.h"
#include "soc/rtc.h"
#include <stdio.h>
#include "cmd/cmds.h"
#include "cmd/interface.h"
#include "friends/lm3488.h"
#include "friends/pca9536.h"
#include "friends/pcf8574.h"
#include "friends/tps65400.h"

ESP_EVENT_DEFINE_BASE(SHUTDOWN_EVENT);
static const char *TAG = "shutdown";

static void log_reset_reason(void) {
    esp_reset_reason_t reason = esp_reset_reason();
    switch (reason) {
        case ESP_RST_BROWNOUT:
            ESP_LOGW(TAG, "Reset due to brownout!");
            break;
        case ESP_RST_PANIC:
            ESP_LOGW(TAG, "Reset due to system panic!");
            break;
        case ESP_RST_INT_WDT:
        case ESP_RST_TASK_WDT:
            ESP_LOGW(TAG, "Reset due to watchdog timeout!");
            break;
        case ESP_RST_POWERON:
            ESP_LOGI(TAG, "Power-on reset");
            break;
        case ESP_RST_SW:
            ESP_LOGI(TAG, "Software reset");
            break;
        default:
            ESP_LOGI(TAG, "Reset reason: %d", reason);
            break;
    }
}

void shutdown_handler(void *handler_arg, esp_event_base_t base, int32_t id, void *event_data) {
    ESP_LOGI(TAG, "System is shutting down! Saving state...");
    
    // Send power down command to FPGA
    send_cmd(CMD_POWER_DOWN_CORE, 0x01);
    vTaskDelay(pdMS_TO_TICKS(2)); // ensures at least 1ms delay
    
    // Turn off high voltage
    pca9536_set_outputs(0, 0);
    
    // Deinitialize all I2C devices
    lm3488_deinit();
    pca9536_deinit();
    pcf8574_deinit();
    tps65400_deinit();
    
    ESP_LOGI(TAG, "All I2C devices deinitialized");
}

esp_err_t init_shutdown_handler(void) {
    // Log the reason for the last reset
    log_reset_reason();

    // Register for system events
    esp_err_t ret = esp_event_handler_register(SHUTDOWN_EVENT, ESP_EVENT_ANY_ID, shutdown_handler, NULL);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to register shutdown handler: %s", esp_err_to_name(ret));
        return ret;
    }
    return ESP_OK;
}