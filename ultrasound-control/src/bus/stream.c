#include <stdbool.h>
#include <stdint.h>
#include "bus/stream.h"
#include "cmd/interface.h"
#include "cmd/cmds.h"
#include "esp_err.h"
#include "esp_log.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/semphr.h"
#include "driver/gpio.h"
#include "driver/dedic_gpio.h"
#include "gpio/bus.h"
#include "bus/read_echo_task.h"
#include "bus/write_bf_task.h"
#include "util/gpio_intr.h"

// Implementation of the data pins array
const int data_pins[8] = {
    FPGA_DATA_0, FPGA_DATA_1, FPGA_DATA_2, FPGA_DATA_3,
    FPGA_DATA_4, FPGA_DATA_5, FPGA_DATA_6, FPGA_DATA_7
}; 

static const char *TAG = "bus_stream";

// Current direction of the bus stream (true = input, false = output)
static bool bus_direction_in = true;
static bool stream_initialized = false;

// Task handles for the two bus tasks
static TaskHandle_t read_echo_task_handle = NULL;
static TaskHandle_t write_bf_task_handle = NULL;

// Mutex to control access to the bus
static SemaphoreHandle_t bus_mutex = NULL;

// Dedicated GPIO bundle for data pins
static dedic_gpio_bundle_handle_t data_bundle = NULL;
static TaskHandle_t init_bus_stream_task_handle = NULL;

// Define which core to pin the tasks to (0 or 1)
#define BUS_TASK_CORE 0
// Define stack sizes for the tasks
#define READ_ECHO_TASK_STACK_SIZE 4096
#define WRITE_BF_TASK_STACK_SIZE 3072
// Define task priorities
#define READ_ECHO_TASK_PRIORITY 5
#define WRITE_BF_TASK_PRIORITY 6

// Modified initialization task with synchronization
void init_bus_stream_task(void *pvParameters) {
    ESP_LOGI(TAG, "Starting GPIO init task");
    
    // Create mutex for bus access
    bus_mutex = xSemaphoreCreateMutex();
    if (bus_mutex == NULL) {
        ESP_LOGE(TAG, "Failed to create bus mutex");
        return;
    }
    
    // Configure OE pin (Output Enable)
    // High: FPGA drives bus; Low: MCU drives bus
    gpio_config_t io_conf = {
        .pin_bit_mask = (1ULL << FPGA_OE_B) | (1ULL << FPGA_CLK),
        .mode = GPIO_MODE_OUTPUT,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .intr_type = GPIO_INTR_DISABLE
    };
    gpio_config(&io_conf);
    
    // Configure clock pin as regular GPIO
    gpio_set_level(FPGA_CLK, 0);  // Initialize clock low
    gpio_set_level(FPGA_OE_B, 0);  // Initialize OE low (MCU drives bus)

    // Initialize the bus in output mode
    bus_direction_in = true; // Start with true so set_bus_direction will actually change it
    esp_err_t ret = set_bus_direction(false);
    
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to initialize bus direction: %s", esp_err_to_name(ret));
    } else {
        ESP_LOGI(TAG, "Bus initialized in output mode");
    }
        
    ESP_LOGI(TAG, "Dedicated GPIO initialization complete");
    
    // Create the read_echo_task, pinned to BUS_TASK_CORE
    BaseType_t ret_echo = xTaskCreatePinnedToCore(
        read_echo_task,
        "read_echo_task",
        READ_ECHO_TASK_STACK_SIZE,
        NULL,
        READ_ECHO_TASK_PRIORITY,
        &read_echo_task_handle,
        BUS_TASK_CORE
    );
    
    if (ret_echo != pdPASS) {
        ESP_LOGE(TAG, "Failed to create read_echo_task");
        vSemaphoreDelete(bus_mutex);
        return;
    }

    ESP_LOGI(TAG, "Read echo task created");
    
    // Create the write_bf_task, also pinned to the same core
    ret = xTaskCreatePinnedToCore(
        write_bf_task,
        "write_bf_task",
        WRITE_BF_TASK_STACK_SIZE,
        NULL,
        WRITE_BF_TASK_PRIORITY,
        &write_bf_task_handle,
        BUS_TASK_CORE
    );
    
    if (ret != pdPASS) {
        ESP_LOGE(TAG, "Failed to create write_bf_task");
        // Clean up the previously created task and mutex
        if (read_echo_task_handle != NULL) {
            vTaskDelete(read_echo_task_handle);
            read_echo_task_handle = NULL;
        }
        vSemaphoreDelete(bus_mutex);
        return;
    }

    ESP_LOGI(TAG, "Write BF task created");
    ESP_LOGI(TAG, "Bus stream tasks initialized and pinned to core %d", BUS_TASK_CORE);
    
    // naturally exit the task....
    vTaskDelete(xTaskGetCurrentTaskHandle());
}

esp_err_t init_bus_stream() {
    if (stream_initialized) {
        return ESP_OK;
    }

    ESP_LOGI(TAG, "Initializing bus stream initialization task");
    
    // Create the initialization task on the correct core with appropriate stack size
    BaseType_t ret = xTaskCreatePinnedToCore(
        init_bus_stream_task,
        "init_bus_stream_task",
        4096,  
        NULL,
        10, 
        &init_bus_stream_task_handle,
        BUS_TASK_CORE
    );
    
    if (ret != pdPASS) {
        ESP_LOGE(TAG, "Failed to create init_bus_stream_task");
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "Bus stream initialization task created");
    return ESP_OK;
}

esp_err_t set_bus_direction(bool set_direction_in) {
    // Note: Mutex handling is now the responsibility of the calling task
    
    // If the direction is already set correctly, just return success
    if (bus_direction_in == set_direction_in) {
        return ESP_OK;
    }

    esp_err_t ret;

    // setup dedic_gpio
    // Clean up existing bundle if it exists
    if (data_bundle != NULL) {
        dedic_gpio_del_bundle(data_bundle);
        data_bundle = NULL;
    }
    
    gpio_set_level(FPGA_OE_B, set_direction_in ? 1 : 0); // Set OE based on direction
    
    // Configure SEN pin based on direction
    gpio_reset_pin(FPGA_SEN);
    gpio_config_t sen_conf = {
        .pin_bit_mask = (1ULL << FPGA_SEN),
        .mode = set_direction_in ? GPIO_MODE_INPUT : GPIO_MODE_OUTPUT,  // Input for reading, output for driving
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .intr_type = GPIO_INTR_DISABLE
    };
    
    ret = gpio_config(&sen_conf);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to configure SEN pin");
        return ret;
    }

    // If switching to input mode, initialize SEN interrupt
    // If switching to output mode, deinitialize SEN interrupt and set initial level
    if (set_direction_in) {
        ret = init_sen_interrupt();
        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "Failed to initialize SEN interrupt: %s", esp_err_to_name(ret));
            return ret;
        }
    } else {
        ret = deinit_sen_interrupt();
        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "Failed to deinitialize SEN interrupt: %s", esp_err_to_name(ret));
            return ret;
        }
        gpio_set_level(FPGA_SEN, 1); // Initially high for output mode
    }
    
    // Reset data pins first
    for (int i = 0; i < 8; i++) {
        gpio_reset_pin(data_pins[i]);
    }

    // Configure them to be the appropriate direction
    gpio_config_t data_conf = {
        .pin_bit_mask = (1ULL << FPGA_DATA_0) | (1ULL << FPGA_DATA_1) | (1ULL << FPGA_DATA_2) | (1ULL << FPGA_DATA_3) |
                        (1ULL << FPGA_DATA_4) | (1ULL << FPGA_DATA_5) | (1ULL << FPGA_DATA_6) | (1ULL << FPGA_DATA_7),
        .mode = set_direction_in ? GPIO_MODE_INPUT : GPIO_MODE_OUTPUT,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .intr_type = GPIO_INTR_DISABLE
    };
    ret = gpio_config(&data_conf);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to configure data pins");
        return ret;
    }
    
    // Configure dedicated GPIO bundle based on direction
    dedic_gpio_bundle_config_t data_bundle_config = {
        .gpio_array = data_pins,
        .array_size = sizeof(data_pins) / sizeof(data_pins[0]),
        .flags = {
            .in_en = set_direction_in ? 1 : 0,
            .out_en = set_direction_in ? 0 : 1,
            .in_invert = 0,
            .out_invert = 0
        },
    };
    
    ret = dedic_gpio_new_bundle(&data_bundle_config, &data_bundle);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to create dedicated GPIO bundle for %s", set_direction_in ? "input" : "output");
        return ret;
    }
    
    // Update the direction
    bus_direction_in = set_direction_in;
    ESP_LOGI(TAG, "Setting bus direction to %s", set_direction_in ? "input" : "output");
    
    return ESP_OK;
}

esp_err_t write_bus_data(uint8_t *data, size_t length) {
    // bring sen low
    gpio_set_level(FPGA_SEN, 0);
    
    // Check if we're in the correct direction
    if (bus_direction_in) {
        ESP_LOGE(TAG, "Cannot write data when bus is in input mode");
        return ESP_ERR_INVALID_STATE;
    }
    
    // Check if data bundle is initialized
    if (data_bundle == NULL) {
        ESP_LOGE(TAG, "Data bundle not initialized");
        return ESP_ERR_INVALID_STATE;
    }
    
    // Write data to the bus using dedicated GPIO
    for (size_t i = 0; i < length; i++) {
        esp_rom_delay_us(5);
        gpio_set_level(FPGA_CLK, 0);

        // Write the byte to the data pins
        dedic_gpio_bundle_write(data_bundle, 0xFF, data[i]);
        
        // Toggle clock to latch the data
        esp_rom_delay_us(5);
        gpio_set_level(FPGA_CLK, 1);

    }

    // set it back high
    gpio_set_level(FPGA_SEN, 1);
    
    return ESP_OK;
}

// // returns 0x7FFF for error/timeout
// uint16_t read_bus_data_16 () {

//     gpio_set_level(FPGA_CLK, 0);

//     uint16_t value = 0x0000;

//     if (!get_sen_state()) {
//         update_sen_state();
//         if (!get_sen_state()) {

//             gpio_set_level(FPGA_CLK, 1);
//             return 0x7FFF;
//         }
//     }

//     __asm__("nop");
//     __asm__("nop");

//     value |= dedic_gpio_bundle_read_in(data_bundle) << 8;

//     gpio_set_level(FPGA_CLK, 1);

//     if (!get_sen_state()) {
//         ESP_LOGI(TAG, "SEN timeout mid word");
//         return 0x7FFF;
//     }

//     gpio_set_level(FPGA_CLK, 0);

//     __asm__("nop");
//     __asm__("nop");

//     value |= dedic_gpio_bundle_read_in(data_bundle);

//     gpio_set_level(FPGA_CLK, 1);

//     return value;
// }


// Function to get the bus mutex handle - to be used by tasks to manage bus access
SemaphoreHandle_t get_bus_mutex() {
    if (bus_mutex == NULL) {
        ESP_LOGE(TAG, "Bus mutex not initialized");
    }
    return bus_mutex;
}

// Function to get the data bundle handle
dedic_gpio_bundle_handle_t get_data_bundle() {
    if (data_bundle == NULL) {
        ESP_LOGE(TAG, "Data bundle not initialized");
    }
    return data_bundle;
}
