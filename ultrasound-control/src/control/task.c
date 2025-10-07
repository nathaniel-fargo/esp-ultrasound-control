#include "control/task.h"
#include "control/init.h"
#include "control/system.h"
#include "util/gpio_intr.h"
#include "util/leds.h"
#include "util/tx_temp.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/queue.h"
#include "freertos/timers.h"
#include "gpio/tactile.h"
#include "gpio/pulser.h"
#include "esp_sleep.h"
#include "driver/gpio.h"
#include "control/scan.h"
#include "friends/pca9536.h"
#include "cmd/config.h"
#include "cmd/interface.h"
#include "cmd/cmds.h"
#include "wifi/socket.h"

// setup queue 
QueueHandle_t control_instruction_queue = NULL;

// Predeclare functions
char *ctrl_inst_to_str(control_instruction_t inst);
char *ctrl_state_to_str(ctrl_state_t state);

// setup tag
static const char *TAG = "control_task";

// Timeout parameters
#define IDLE_TIMEOUT_MS 5 * 60000  // 5 minutes timeout for IDLE state

esp_err_t init_control_task() {
    
    // Create the instruction queue first
    control_instruction_queue = xQueueCreate(20, sizeof(control_instruction_t));
    if (control_instruction_queue == NULL) {
        ESP_LOGE(TAG, "Failed to create instruction queue");
        return ESP_FAIL;
    }

    // print out free heap memory
    ESP_LOGI(TAG, "Free heap memory: %lu bytes", esp_get_minimum_free_heap_size());
    // print out stack memory
    ESP_LOGI(TAG, "Stack memory: %d bytes", uxTaskGetStackHighWaterMark(NULL));


    // Create the control task
    // high priority for quick response to events
    BaseType_t task_ret = xTaskCreate(control_task, "control_task", 4096, NULL, 20, NULL);
    if (task_ret != pdPASS) {
        ESP_LOGE(TAG, "Failed to create control task");
        return ESP_FAIL;
    }
    
    // Initialize button GPIO with interrupt
    esp_err_t ret = init_button_gpio_interrupt();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to initialize button GPIO interrupt: %s", esp_err_to_name(ret));
        return ret;
    }

    ESP_LOGI(TAG, "Control task initialized");

    return ESP_OK;
}

void control_task(void *pvParameters) {

    // wait for things to wrap up
    vTaskDelay(pdMS_TO_TICKS(50));

    ctrl_state_t current_state = CTRL_STATE_INIT;
    ESP_LOGI(TAG, "Control task started");

    bool stop_scan_requested = false;
    uint16_t timeout_counter = 0;
    uint32_t last_activity_time = 0;

    while (1) {
        // Declare instruction variable outside the switch
        control_instruction_t inst;
        esp_err_t ret = ESP_OK;
        led_command_t led_command = {
            .state = LED_STATE_OFF,
            .pattern = 0
        };
        
        // State machine
        switch (current_state) {
            case CTRL_STATE_PDN: {
                led_command.state = LED_STATE_OFF;
                xQueueSend(led_queue, &led_command, portMAX_DELAY);

                // shut it all down
                stop_system();

                // Wait for an instruction with the appropriate timeout
                if (xQueueReceive(control_instruction_queue, &inst, portMAX_DELAY) == pdTRUE) {
                    ESP_LOGI(TAG, "Received instruction: %s in state: %s", 
                        ctrl_inst_to_str(inst), ctrl_state_to_str(current_state));
                    if (inst == CTRL_INST_BUTTON_PRESS) {
                        current_state = CTRL_STATE_INIT;
                    }
                }

                break;
            }
            case CTRL_STATE_INIT: {
                led_command.state = LED_STATE_ON;
                xQueueSend(led_queue, &led_command, portMAX_DELAY);

                ret = start_system();
                if (ret != ESP_OK) {
                    ESP_LOGE(TAG, "Failed to start system: %s. Attempt %d", esp_err_to_name(ret), timeout_counter + 1);
                    timeout_counter++;
                    if (timeout_counter > 10) {
                        ESP_LOGE(TAG, "Initialization timeout");
                        current_state = CTRL_STATE_ERROR;
                        stop_system();
                    }
                    vTaskDelay(pdMS_TO_TICKS(timeout_counter * 50));
                    continue;
                } else {
                    timeout_counter = 0;
                }
                
                // Handle any instructions received during initialization
                if (xQueueReceive(control_instruction_queue, &inst, 0) == pdTRUE) {
                    ESP_LOGI(TAG, "Received instruction: %s in state: %s", 
                        ctrl_inst_to_str(inst), ctrl_state_to_str(current_state));
                    if (inst == CTRL_INST_BUTTON_PRESS) {
                        ESP_LOGI(TAG, "Button pressed during initialization... please try again later");
                    }
                } else {
                    current_state = CTRL_STATE_IDLE;
                    last_activity_time = xTaskGetTickCount();
                }
                break;
            }
            case CTRL_STATE_IDLE: {
                // Check for idle timeout
                if ((xTaskGetTickCount() - last_activity_time) > pdMS_TO_TICKS(IDLE_TIMEOUT_MS)) {
                    ESP_LOGI(TAG, "Idle timeout, transitioning to PDN state");
                    current_state = CTRL_STATE_PDN;
                    continue;
                }

                ret = send_cmd(CMD_GET_TX_CUSTOM_STATUS, 0x6C);
                if (ret == ESP_OK) {
                    send_cmd(CMD_GET_TX_CUSTOM_STATUS, 0x78);
                    // send_cmd(CMD_GET_TX_CUSTOM_STATUS, 0x4D);
                    // send_cmd(CMD_GET_TX_CUSTOM_STATUS, 0x4E);
                    // send_cmd(CMD_GET_TX_CUSTOM_STATUS, 0x51);
                    // send_cmd(CMD_GET_TX_CUSTOM_STATUS, 0x62);
                    // send_cmd(CMD_GET_TX_CUSTOM_STATUS, 0x6E);
                }
                send_cmd(CMD_GET_TX_SPI_STATUS, 0);
                
                // send_cmd(CMD_DISABLE_ECHO, 1);
                send_cmd(CMD_GET_CORE_STATUS, 1);
                send_cmd(CMD_CORE_DEBUG, 1);

                timeout_counter = 0;

                led_command.state = LED_STATE_CYCLE;
                led_command.pattern = 0;
                xQueueSend(led_queue, &led_command, portMAX_DELAY);

                if (xQueueReceive(control_instruction_queue, &inst, pdMS_TO_TICKS(2500)) == pdTRUE) {
                    // ESP_LOGI(TAG, "Received instruction: %s in state: %s", 
                    //     ctrl_inst_to_str(inst), ctrl_state_to_str(current_state));
                    switch (inst) {
                        case CTRL_INST_BUTTON_PRESS:
                            // Check if WiFi is enforced and a device is connected
                            if (wifi_get_enforce_connectivity() && !wifi_is_device_connected()) {
                                ESP_LOGE(TAG, "No device connected to receive scan data. Cannot start scan.");
                                vTaskDelay(pdMS_TO_TICKS(500));
                                continue;  // Stay in IDLE state
                            }

                            ESP_LOGI(TAG, "Button pressed in IDLE state, transitioning to SCAN_START state");
                            current_state = CTRL_STATE_SCAN_START;
                            break;
                            
                        default:
                            ESP_LOGI(TAG, "Received instruction: %s in state: %s", 
                                ctrl_inst_to_str(inst), ctrl_state_to_str(current_state));
                            break;
                    }
                    // Update last activity time on any instruction
                    last_activity_time = xTaskGetTickCount();
                }
                
                break;
            }
            case CTRL_STATE_SCAN_START: {
                stop_scan_requested = false;

                // ESP_LOGI(TAG, "Scan start... (scanning status: %d)", get_fpga_scanning());

                if (!get_fpga_scanning()) {
                    // prep scan
                    // here we start a continuous scan so that we don't have to re-init every time
                    ret = start_scan_fpga(true);
                    if (ret != ESP_OK) {
                        ESP_LOGE(TAG, "Failed to start scan: %s", esp_err_to_name(ret));
                        current_state = CTRL_STATE_ERROR;
                        continue;
                    }
                } else {
                    // do a single scan
                    ret = start_scan_fpga(false);
                    if (ret != ESP_OK) {
                        ESP_LOGE(TAG, "Failed to start scan: %s", esp_err_to_name(ret));
                        current_state = CTRL_STATE_ERROR;
                        continue;
                    }
                }

                // set LED to custom pattern
                led_command.state = LED_STATE_CUSTOM;
                led_command.pattern = 0x11;
                xQueueSend(led_queue, &led_command, portMAX_DELAY);

                while (current_state == CTRL_STATE_SCAN_START) {
                    // receiving the FPGA scan started signal should take ms
                    if (xQueueReceive(control_instruction_queue, &inst, pdMS_TO_TICKS(get_fpga_scanning() ? 1000 : 2000)) == pdTRUE) {
                        // ESP_LOGI(TAG, "Received instruction: %s in state: %s", 
                        //     ctrl_inst_to_str(inst), ctrl_state_to_str(current_state));
                        switch (inst) {
                            case CTRL_INST_FPGA_SCAN_STARTED:
                                current_state = CTRL_STATE_SCAN_RUN;
                                break;
                            case CTRL_INST_BUTTON_PRESS:
                                stop_scanning();
                                current_state = CTRL_STATE_IDLE;
                                last_activity_time = xTaskGetTickCount();
                                ESP_LOGI(TAG, "Button pressed in SCAN_START state, stopping scan...");
                                break;
                            case CTRL_INST_BF_TX_READY:
                                ESP_LOGI(TAG, "BF TX ready...");
                                break;
                            default:
                                ESP_LOGI(TAG, "Received instruction: %s in state: %s", 
                                    ctrl_inst_to_str(inst), ctrl_state_to_str(current_state));
                                break;
                        }
                    } else {
                        current_state = CTRL_STATE_SCAN_TIMEOUT;
                    }
                }

                break;
            }
            case CTRL_STATE_SCAN_RUN: {
                // set LED to custom pattern
                led_command.state = LED_STATE_CUSTOM;
                led_command.pattern = 0x3C;
                xQueueSend(led_queue, &led_command, portMAX_DELAY);

                if (xQueueReceive(control_instruction_queue, &inst, pdMS_TO_TICKS(2000)) == pdTRUE) {
                    // ESP_LOGI(TAG, "Received instruction: %s in state: %s", 
                    //     ctrl_inst_to_str(inst), ctrl_state_to_str(current_state));
                    switch (inst) {
                        case CTRL_INST_SCAN_TRANSFER_FINISHED:
                            ESP_LOGW(TAG, "Scan transfer finished before FPGA...");
                            start_scan_transfer();
                            current_state = CTRL_STATE_SCAN_TRANSFER;
                            break;
                        case CTRL_INST_FPGA_SCAN_COMPLETED:
                            current_state = CTRL_STATE_SCAN_TRANSFER;
                            start_scan_transfer();
                            break;
                        case CTRL_INST_BUTTON_PRESS:
                            ESP_LOGI(TAG, "Button pressed in SCAN_RUN state, stopping scan...");
                            stop_scanning();
                            current_state = CTRL_STATE_IDLE;
                            last_activity_time = xTaskGetTickCount();
                            break;
                        default:
                            ESP_LOGI(TAG, "Received instruction: %s in state: %s", 
                                ctrl_inst_to_str(inst), ctrl_state_to_str(current_state));
                            break;
                    }
                } else {
                    current_state = CTRL_STATE_SCAN_TIMEOUT;
                }
                
                break;
            }
            case CTRL_STATE_SCAN_TRANSFER: {
                // set LED to custom pattern
                led_command.state = LED_STATE_CUSTOM;
                led_command.pattern = 0x7E;
                xQueueSend(led_queue, &led_command, portMAX_DELAY);

                bool scan_transfer_finished = false;

                tx_temp_get();

                while (!scan_transfer_finished) {
                    if (xQueueReceive(control_instruction_queue, &inst, pdMS_TO_TICKS(5000)) == pdTRUE) {
                        // ESP_LOGI(TAG, "Received instruction: %s in state: %s", 
                        //     ctrl_inst_to_str(inst), ctrl_state_to_str(current_state));
                        switch (inst) {
                            case CTRL_INST_SCAN_TRANSFER_FINISHED:
                                scan_transfer_finished = true;
                                break;
                            case CTRL_INST_BUTTON_PRESS:
                                stop_scanning();
                                current_state = CTRL_STATE_IDLE;
                                last_activity_time = xTaskGetTickCount();
                                ESP_LOGI(TAG, "Button pressed in SCAN_TRANSFER state, stopping scan...");
                                break;
                            default:
                                ESP_LOGI(TAG, "Received instruction: %s in state: %s", 
                                    ctrl_inst_to_str(inst), ctrl_state_to_str(current_state));
                                break;
                        }
                    } else {
                        // ESP_LOGE(TAG, "Scan transfer timeout");
                        current_state = CTRL_STATE_SCAN_TIMEOUT;
                        break;
                    }
                    if (current_state == CTRL_STATE_IDLE) {
                        break;
                    }
                }

                if (scan_transfer_finished) {
                    // otherwise, start scan over again
                    // ESP_LOGI(TAG, "Scan transfer finished, starting scan over again...");
                    current_state = CTRL_STATE_SCAN_START;
                    stop_scan_transfer();
                    // ESP_LOGI(TAG, "Just doing one scan...");
                    // current_state = CTRL_STATE_IDLE;
                    // stop_scanning();
                }

                break;
            }
            case CTRL_STATE_SCAN_TIMEOUT: {
                timeout_counter++;

                if (stop_scan_requested) {
                    current_state = CTRL_STATE_IDLE;
                    last_activity_time = xTaskGetTickCount();
                    stop_scanning();
                } else if (timeout_counter > 10) {
                    ESP_LOGE(TAG, "Scan timeout 10 times, transitioning to ERROR state");
                    current_state = CTRL_STATE_ERROR;
                    stop_scanning();
                } else {
                    // ESP_LOGW(TAG, "Scan timeout, retrying...");
                    current_state = CTRL_STATE_SCAN_START;
                    stop_scan_transfer();
                    vTaskDelay(pdMS_TO_TICKS(100));
                    continue;
                }

                break;
            }
            case CTRL_STATE_ERROR: {
                ESP_LOGI(TAG, "Error state...");

                led_command.state = LED_STATE_ERROR;
                xQueueSend(led_queue, &led_command, portMAX_DELAY);

                if (xQueueReceive(control_instruction_queue, &inst, portMAX_DELAY) == pdTRUE) {
                    ESP_LOGI(TAG, "Received instruction: %s in state: %s", 
                        ctrl_inst_to_str(inst), ctrl_state_to_str(current_state));
                    switch (inst) {
                        case CTRL_INST_BUTTON_PRESS:
                            ESP_LOGI(TAG, "Button pressed in ERROR state, resetting and then transitioning to IDLE states");
                            current_state = CTRL_STATE_IDLE;
                            last_activity_time = xTaskGetTickCount();
                            stop_system();
                            vTaskDelay(pdMS_TO_TICKS(100));
                            start_system();
                            break;
                        default:
                            ESP_LOGW(TAG, "ERROR state, invalid instruction: %d", inst);
                            break;
                    }
                }
                break;
            }
            default:
                ESP_LOGE(TAG, "Unknown state: %d", current_state);
                current_state = CTRL_STATE_ERROR;
                break;
        }
    }
}

char *ctrl_state_to_str(ctrl_state_t state) {
    switch (state) {
        case CTRL_STATE_PDN:
            return "PDN";
        case CTRL_STATE_INIT:
            return "INIT";
        case CTRL_STATE_IDLE:
            return "IDLE";
        case CTRL_STATE_SCAN_START:
            return "SCAN_START";
        case CTRL_STATE_SCAN_RUN:
            return "SCAN_RUN";
        case CTRL_STATE_SCAN_TRANSFER:
            return "SCAN_TRANSFER";
        case CTRL_STATE_ERROR:
            return "ERROR";
        default:
            return "UNKNOWN";
    }
}

char *ctrl_inst_to_str(control_instruction_t inst) {
    switch (inst) {
        case CTRL_INST_BUTTON_PRESS:
            return "BUTTON_PRESS";
        case CTRL_INST_BF_TX_READY:
            return "BF_TX_READY";
        case CTRL_INST_FPGA_SCAN_STARTED:
            return "FPGA_SCAN_STARTED";
        case CTRL_INST_FPGA_SCAN_COMPLETED:
            return "FPGA_SCAN_COMPLETED";
        case CTRL_INST_SCAN_TRANSFER_FINISHED:
            return "SCAN_TRANSFER_FINISHED";
        default:
            return "UNKNOWN";
    }
}

