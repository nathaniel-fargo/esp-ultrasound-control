#include "util/gpio_intr.h"
#include "gpio/tactile.h"
#include "gpio/bus.h"  // Add this for FPGA_SEN definition
#include "esp_log.h"
#include "esp_sleep.h"
#include "driver/gpio.h"
#include "control/task.h"  // Added for control_instruction_queue and control_instruction_t
#include "freertos/timers.h" // Added for timer functionality

// setup tag
static const char *TAG = "gpio_intr";

static bool isr_service_installed = false;

// SEN pin state tracking
static volatile bool sen_is_low = false;
static bool sen_interrupt_initialized = false;

// Queue handle for sending instructions to other tasks
extern QueueHandle_t control_instruction_queue;

// Button debounce parameters
#define BUTTON_DEBOUNCE_TIME_MS 100  // 100ms debounce time for button
static TimerHandle_t button_debounce_timer = NULL;
static bool button_debounce_in_progress = false;

// Function to be called when button debounce timer expires
static void button_debounce_timer_callback(TimerHandle_t xTimer)
{
    // Read the current button state to ensure it's still pressed
    // For a button with pull-up, pressed state is LOW (0)
    int current_button_state = gpio_get_level(GPIO_BUTTON_PIN);
    
    // Only send instruction if the button is still pressed (LOW)
    if (current_button_state == 0) {
        // Send the button press instruction to the control task
        if (control_instruction_queue != NULL) {
            control_instruction_t instruction = CTRL_INST_BUTTON_PRESS;
            xQueueSend(control_instruction_queue, &instruction, portMAX_DELAY);
            ESP_LOGD(TAG, "Debounced button press, sending instruction");
        }
    }
    
    // Reset debounce flag
    button_debounce_in_progress = false;
}

// GPIO interrupt handler for button
static void IRAM_ATTR gpio_button_isr_handler(void* arg)
{
    // Start the debounce timer if not already in progress
    if (!button_debounce_in_progress) {
        button_debounce_in_progress = true;
        
        BaseType_t xHigherPriorityTaskWoken = pdFALSE;
        
        // Reset and start the timer from ISR context
        if (button_debounce_timer != NULL) {
            xTimerResetFromISR(button_debounce_timer, &xHigherPriorityTaskWoken);
            xTimerStartFromISR(button_debounce_timer, &xHigherPriorityTaskWoken);
        }
        
        // If a higher priority task was woken, request a context switch
        if (xHigherPriorityTaskWoken == pdTRUE) {
            portYIELD_FROM_ISR();
        }
    }
}

// SEN pin interrupt handler
void update_sen_state (void) {
    int level = gpio_get_level(FPGA_SEN);
    sen_is_low = (level == 0);
}

static void IRAM_ATTR gpio_sen_isr_handler(void* arg) {
    update_sen_state();
}

esp_err_t init_button_gpio_interrupt(void)
{
    ESP_LOGI(TAG, "Initializing button GPIO interrupt");

    // Check if control_instruction_queue is initialized
    if (control_instruction_queue == NULL) {
        ESP_LOGE(TAG, "Control instruction queue not initialized");
        return ESP_ERR_INVALID_STATE;
    }

    // Configure button pin as input with pull-up
    gpio_config_t io_conf = {};
    io_conf.intr_type = GPIO_INTR_NEGEDGE;  // Interrupt on negative edge (when button is pressed)
    io_conf.pin_bit_mask = (1ULL << GPIO_BUTTON_PIN);
    io_conf.mode = GPIO_MODE_INPUT;
    io_conf.pull_up_en = GPIO_PULLUP_ENABLE;
    io_conf.pull_down_en = GPIO_PULLDOWN_DISABLE;
    
    // First reset the GPIO pin configuration to ensure clean state
    esp_err_t ret = gpio_reset_pin(GPIO_BUTTON_PIN);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to reset button GPIO pin: %s", esp_err_to_name(ret));
        return ret;
    }
    
    // Apply the new configuration
    ret = gpio_config(&io_conf);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to configure button GPIO: %s", esp_err_to_name(ret));
        return ret;
    }

    // Create button debounce timer if it doesn't exist
    if (button_debounce_timer == NULL) {
        button_debounce_timer = xTimerCreate(
            "button_debounce_timer",
            pdMS_TO_TICKS(BUTTON_DEBOUNCE_TIME_MS),
            pdFALSE,  // Auto-reload disabled
            0,
            button_debounce_timer_callback
        );
        
        if (button_debounce_timer == NULL) {
            ESP_LOGE(TAG, "Failed to create button debounce timer");
            return ESP_FAIL;
        }
    }

    // Install GPIO ISR service
    if (!isr_service_installed) {
        ESP_LOGI(TAG, "Installing GPIO ISR service");
        ret = gpio_install_isr_service(0);
        if (ret != ESP_OK && ret != ESP_ERR_INVALID_STATE) {
            ESP_LOGE(TAG, "Failed to install GPIO ISR service: %s", esp_err_to_name(ret));
            return ret;
        }
        isr_service_installed = true;
    }

    ESP_LOGI(TAG, "Adding ISR handler for button pin");

    // Remove any existing ISR handler for this pin first
    gpio_isr_handler_remove(GPIO_BUTTON_PIN);
    
    // Add ISR handler for button pin
    ret = gpio_isr_handler_add(GPIO_BUTTON_PIN, gpio_button_isr_handler, NULL);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to add GPIO ISR handler for button: %s", esp_err_to_name(ret));
        return ret;
    }

    ESP_LOGI(TAG, "Button GPIO interrupt configured successfully with debouncing");
    return ESP_OK;
}

esp_err_t init_sen_interrupt(void) {
    if (sen_interrupt_initialized) {
        return ESP_OK;
    }

    // Install GPIO ISR service if not already installed
    esp_err_t ret = ESP_OK;
    if (!isr_service_installed) {
        ret = gpio_install_isr_service(0);
        if (ret != ESP_OK && ret != ESP_ERR_INVALID_STATE) {
            ESP_LOGE(TAG, "Failed to install GPIO ISR service");
            return ret;
        }
        isr_service_installed = true;
    }

    // Add ISR handler for SEN pin
    ret = gpio_isr_handler_add(FPGA_SEN, gpio_sen_isr_handler, NULL);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to add SEN ISR handler");
        return ret;
    }

    // Set interrupt type (pin configuration is handled by set_bus_direction)
    ret = gpio_set_intr_type(FPGA_SEN, GPIO_INTR_ANYEDGE);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to set SEN interrupt type");
        gpio_isr_handler_remove(FPGA_SEN);
        return ret;
    }

    // Initialize state based on current pin level
    sen_is_low = (gpio_get_level(FPGA_SEN) == 0);
    sen_interrupt_initialized = true;

    // ESP_LOGI(TAG, "SEN interrupt initialized successfully");
    return ESP_OK;
}

esp_err_t deinit_sen_interrupt(void) {
    if (!sen_interrupt_initialized) {
        return ESP_OK;
    }

    // Remove the interrupt handler
    esp_err_t ret = gpio_isr_handler_remove(FPGA_SEN);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to remove SEN ISR handler");
        return ret;
    }

    sen_interrupt_initialized = false;
    // ESP_LOGI(TAG, "SEN interrupt deinitialized successfully");
    return ESP_OK;
}

bool get_sen_state(void) {
    return sen_is_low;
}