#include "esp_err.h"
#include "esp_log.h"
#include "driver/gpio.h"
#include "gpio/fpga.h"
#include "esp_littlefs.h"
#include <errno.h>
#include <dirent.h>
#include <sys/stat.h>
#include <string.h>

static spi_device_handle_t spi_handle;

static const char *TAG = "fpga";

// keep track of whether spi is initialized
static bool spi_initialized = false;

// Initialize the SPI bus and device
static esp_err_t init_spi() {
    if (spi_initialized) {
        return ESP_OK;
    }

    spi_bus_config_t buscfg = {
        .mosi_io_num = SERIAL_OUT_GPIO_PIN,
        .miso_io_num = -1,         // Not used
        .sclk_io_num = CCLK_GPIO_PIN,
        .quadwp_io_num = -1,
        .quadhd_io_num = -1,
        .max_transfer_sz = 4096    // Adjust if needed
    };

    spi_device_interface_config_t devcfg = {
        .clock_speed_hz = SPI_CLOCK_SPEED_HZ,
        .mode = 0,                 // CPOL=0, CPHA=0
        .spics_io_num = -1,        // No CS line needed
        .queue_size = 1,
    };

    // error checking
    esp_err_t ret;
    
    // Initialize the SPI bus
    ret = spi_bus_initialize(SPI_HOST_USED, &buscfg, SPI_DMA_CH_AUTO);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "spi_bus_initialize failed: %s", esp_err_to_name(ret));
        return ret;
    }

    ret = spi_bus_add_device(SPI_HOST_USED, &devcfg, &spi_handle);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "spi_bus_add_device failed: %s", esp_err_to_name(ret));
        return ret;
    }

    if (spi_handle == NULL) {
        ESP_LOGE(TAG, "SPI handle is NULL after add_device");
        return ESP_FAIL;
    }

    spi_initialized = true;

    return ESP_OK;
}

esp_err_t takedown_spi() {
    if (!spi_initialized) {
        return ESP_OK;
    }

    esp_err_t ret1 = spi_bus_remove_device(spi_handle);
    if (ret1 != ESP_OK) {
        ESP_LOGE(TAG, "spi_bus_remove_device failed: %s", esp_err_to_name(ret1));
    }
    esp_err_t ret2 = spi_bus_free(SPI_HOST_USED);
    if (ret2 != ESP_OK) {
        ESP_LOGE(TAG, "spi_bus_free failed: %s", esp_err_to_name(ret2));
    }
    // if either call worked, set spi_initialized to false
    if (ret1 == ESP_OK || ret2 == ESP_OK) {
        spi_initialized = false;
    } 
    // return more pressing error
    return ret1 ? ret1 : ret2;
}

esp_err_t program_fpga (const char *filename) {
    esp_err_t ret;
    
    // Check if the specified file exists
    char full_path[128];
    int ret_len = snprintf(full_path, sizeof(full_path), "/littlefs/%s", filename);
    if (ret_len <= 0 || ret_len >= (int)sizeof(full_path)) {
        ESP_LOGE(TAG, "snprintf error");
        return ESP_FAIL;
    }

    ESP_LOGI(TAG, "Programming FPGA with %s", full_path);
    
    // Check if the file exists with more detailed error reporting
    struct stat st;
    if (stat(full_path, &st) != 0) {
        ESP_LOGE(TAG, "Bitstream file not found: %s (errno=%d: %s)", full_path, errno, strerror(errno));
        
        // Try to list files in the directory to debug
        DIR *dir = opendir("/littlefs");
        if (dir) {
            ESP_LOGI(TAG, "Contents of /littlefs directory:");
            struct dirent *entry;
            int count = 0;
            while ((entry = readdir(dir)) != NULL && count < 10) {  // Limit to 10 entries to avoid blocking too long
                ESP_LOGI(TAG, "  %s", entry->d_name);
                count++;
            }
            closedir(dir);
        } else {
            ESP_LOGE(TAG, "Could not open /littlefs directory (errno=%d: %s)", errno, strerror(errno));
        }
        
        return ESP_FAIL;
    }
    
    ESP_LOGI(TAG, "Found bitstream file: %s (size: %ld bytes)", full_path, st.st_size);
    
    ESP_LOGI(TAG, "Starting bitstream programming...");

    // Reset FPGA using PROGRAM_B
    gpio_set_level(PROGRAM_B_GPIO_PIN, 0);
    esp_rom_delay_us(10000);  // Hold reset active low for 10ms
    
    gpio_set_level(PROGRAM_B_GPIO_PIN, 1);
    esp_rom_delay_us(5000);  // Wait 5ms after releasing reset
    
    // Wait for INIT_B to go high (FPGA is ready for configuration)
    int timeout = 100;  // 100ms timeout
    while (gpio_get_level(INIT_B_GPIO_PIN) == 0) {
        vTaskDelay(pdMS_TO_TICKS(1));
        timeout -= 1;
        if (timeout <= 0) {
            ESP_LOGE(TAG, "INIT_B did not go high after reset");
            return ESP_ERR_TIMEOUT;
        }
    }

    // Stream bitstream in chunks
    uint8_t buffer[1024];
    size_t bytes_read;

    // Initialize the SPI bus
    ret = init_spi();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to initialize SPI: %s", esp_err_to_name(ret));
        return ret;
    }

    // testing delays...
    esp_rom_delay_us(100);

    // Open the bitstream file
    FILE *f = fopen(full_path, "rb");
    if (f == NULL) {
        ESP_LOGE(TAG, "Failed to open file for reading: errno=%d (%s)", errno, strerror(errno));
        takedown_spi();
        return ESP_FAIL;
    }
    
    while ((bytes_read = fread(buffer, 1, sizeof(buffer), f)) > 0) {
        // Send the buffer over SPI
        spi_transaction_t trans = {
            .length = bytes_read * 8,  // # of bits
            .tx_buffer = buffer,
        };
        ret = spi_device_transmit(spi_handle, &trans);
        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "Error sending data over SPI: %s", esp_err_to_name(ret));
            fclose(f);
            takedown_spi();  // Make sure to clean up SPI on error
            return ret;
        }
        // testing delays...
        esp_rom_delay_us(1);
    }
    
    fclose(f);

    // testing delays...
    // esp_rom_delay_us(100);

    // After sending all data, send extra CCLK cycles to ensure FPGA finalizes configuration
    uint8_t dummy[32] = {0};
    
    // Sending dummy bytes for additional clock cycles
    spi_transaction_t dummy_trans = {
        .length = 32 * 8,
        .tx_buffer = dummy,
    };
    for (int i = 0; i < 5; i++) {
        spi_device_transmit(spi_handle, &dummy_trans);
    }

    // Wait for DONE pin to go high
    timeout = 500000;  // 500ms timeout
    
    while (gpio_get_level(DONE_GPIO_PIN) == 0) {
        // Send additional clock pulses periodically
        if (timeout % 50000 == 0) {
            spi_device_transmit(spi_handle, &dummy_trans);
        }
        
        esp_rom_delay_us(100);
        timeout -= 100;
        
        if (timeout <= 0) {
            ESP_LOGE(TAG, "DONE did not go high");
            takedown_spi();
            return ESP_ERR_TIMEOUT;
        }
    }

    ESP_LOGI(TAG, "DONE pin went high");

    // Clean up SPI
    takedown_spi();

    ESP_LOGI(TAG, "FPGA programming complete");
    return ESP_OK;
}
