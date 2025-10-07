#include "friends/i2c_helper.h"
#include "esp_log.h"
#include <stdio.h>
#include <stdint.h>

#define TPS65400_I2C_ADDRESS 0x69

static const char *TAG = "TPS65400";
static i2c_master_dev_handle_t tps65400_dev_handle = NULL;

/**
 * @brief Initialize the TPS65400 device.
 * 
 * @return esp_err_t ESP_OK if successful, otherwise an error code.
 */
esp_err_t tps65400_init(void) {
    if (tps65400_dev_handle != NULL) {
        // Already initialized
        return ESP_OK;
    }
    
    esp_err_t ret = i2c_create_device(TPS65400_I2C_ADDRESS, &tps65400_dev_handle);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to create TPS65400 device handle: %s", esp_err_to_name(ret));
        return ret;
    }
    
    ESP_LOGI(TAG, "TPS65400 device initialized successfully");
    return ESP_OK;
}

/**
 * @brief Deinitialize the TPS65400 device.
 * 
 * @return esp_err_t ESP_OK if successful, otherwise an error code.
 */
esp_err_t tps65400_deinit(void) {
    if (tps65400_dev_handle == NULL) {
        // Already deinitialized
        return ESP_OK;
    }
    
    esp_err_t ret = i2c_remove_device(tps65400_dev_handle);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to remove TPS65400 device handle: %s", esp_err_to_name(ret));
        return ret;
    }
    
    tps65400_dev_handle = NULL;
    ESP_LOGI(TAG, "TPS65400 device deinitialized successfully");
    return ESP_OK;
}

/**
 * @brief Write data to a TPS65400 register with error checking.
 * 
 * @param reg Register address to write to.
 * @param data Data to write to the register.
 * @return esp_err_t ESP_OK if successful, otherwise an error code.
 */
esp_err_t tps65400_write_register(uint8_t reg, uint8_t data) {
    // Ensure device handle exists
    if (tps65400_dev_handle == NULL) {
        esp_err_t ret = tps65400_init();
        if (ret != ESP_OK) {
            return ret;
        }
    }
    
    esp_err_t ret = i2c_device_write_byte(tps65400_dev_handle, reg, data);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Error: Failed to write to register 0x%02X, error: %s\n", reg, esp_err_to_name(ret));
    }
    return ret;
}

/**
 * @brief Send a single byte to a TPS65400 register with error checking.
 * 
 * @param data Data to write to the register.
 * @return esp_err_t ESP_OK if successful, otherwise an error code.
 */
esp_err_t tps65400_send_byte(uint8_t data) {
    // Ensure device handle exists
    if (tps65400_dev_handle == NULL) {
        esp_err_t ret = tps65400_init();
        if (ret != ESP_OK) {
            return ret;
        }
    }
    
    esp_err_t ret = i2c_device_send_byte(tps65400_dev_handle, data);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Error: Failed to send byte, error: %s\n", esp_err_to_name(ret));
    }
    return ret;
}

/**
 * @brief Read data from a TPS65400 register with error checking.
 * 
 * @param reg Register address to read from.
 * @param data Data read from the register.
 * @return esp_err_t ESP_OK if successful, otherwise an error code.
 */
esp_err_t tps65400_read_register(uint8_t reg, uint8_t *data) {
    // Ensure device handle exists
    if (tps65400_dev_handle == NULL) {
        esp_err_t ret = tps65400_init();
        if (ret != ESP_OK) {
            return ret;
        }
    }
    
    esp_err_t ret = i2c_device_read_byte(tps65400_dev_handle, reg, data);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Error: Failed to read from register 0x%02X, error: %s\n", reg, esp_err_to_name(ret));
    }
    return ret;
}

/**
 * @brief Configure the TPS65400 chip with a 50 ms delay between power-up steps.
 * 
 * @return esp_err_t ESP_OK if successful, otherwise an error code.
 */
esp_err_t configure_tps65400() {
    esp_err_t ret;

    // Ensure device handle exists
    ret = tps65400_init();
    if (ret != ESP_OK) {
        return ret;
    }

    // Step 0: allow writing to all pages
    ret = tps65400_write_register(0x10, 0x00);
    if (ret != ESP_OK) return ret;

    // Step 1: Set single enable mode and AND the power good signals
    ret = tps65400_write_register(0xD2, 0b00111111);
    if (ret != ESP_OK) return ret;

    // Step 3: Set sequence config
    ret = tps65400_write_register(0xD4, 0b00000000);
    if (ret != ESP_OK) return ret;

    // Step 4: Configure the 1V0 output
    ret = tps65400_write_register(0x00, 0x00); // Page 0
    if (ret != ESP_OK) return ret;
    ret = tps65400_write_register(0xD5, 0b00001100); // Power-up sequence
    if (ret != ESP_OK) return ret;
    ret = tps65400_write_register(0xD9, 0b00000011); // Current limit
    if (ret != ESP_OK) return ret;
    ret = tps65400_write_register(0xD8, 0b00010100); // VREF = 0.8V
    if (ret != ESP_OK) return ret;
    ret = tps65400_write_register(0xDD, 0b00001001); // ton/toff delay = 1ms
    if (ret != ESP_OK) return ret;
    ret = tps65400_write_register(0xD3, 0b00000001); // PG/SS to PG
    if (ret != ESP_OK) return ret;
    ret = tps65400_write_register(0xDE, 0b00000001); // Digital SS time = 800µs
    if (ret != ESP_OK) return ret;

    // Step 5: Configure the 1V2 output
    ret = tps65400_write_register(0x00, 0x01); // Page 1
    if (ret != ESP_OK) return ret;
    ret = tps65400_write_register(0xD5, 0b00001001); // Power-up sequence
    if (ret != ESP_OK) return ret;
    ret = tps65400_write_register(0xD9, 0b00000001); // Current limit
    if (ret != ESP_OK) return ret;
    ret = tps65400_write_register(0xD8, 0b00010100); // VREF = 0.8V
    if (ret != ESP_OK) return ret;
    ret = tps65400_write_register(0xDD, 0b00001001); // ton/toff delay = 1ms
    if (ret != ESP_OK) return ret;
    ret = tps65400_write_register(0xD3, 0b00000001); // PG/SS to PG
    if (ret != ESP_OK) return ret;
    ret = tps65400_write_register(0xDE, 0b00000001); // Digital SS time = 800µs
    if (ret != ESP_OK) return ret;

    // Step 6: Configure the 1V8 output
    ret = tps65400_write_register(0x00, 0x02); // Page 2
    if (ret != ESP_OK) return ret;
    ret = tps65400_write_register(0xD5, 0b00000110); // Power-up sequence
    if (ret != ESP_OK) return ret;
    ret = tps65400_write_register(0xD9, 0b00000011); // Current limit
    if (ret != ESP_OK) return ret;
    ret = tps65400_write_register(0xD8, 0b00010100); // VREF = 0.8V
    if (ret != ESP_OK) return ret;
    ret = tps65400_write_register(0xDD, 0b00001001); // ton/toff delay = 1ms
    if (ret != ESP_OK) return ret;
    ret = tps65400_write_register(0xD3, 0b00000001); // PG/SS to PG
    if (ret != ESP_OK) return ret;
    ret = tps65400_write_register(0xDE, 0b00000001); // Digital SS time = 800µs
    if (ret != ESP_OK) return ret;

    // Step 7: Configure the 2V5 output
    ret = tps65400_write_register(0x00, 0x03); // Page 3
    if (ret != ESP_OK) return ret;
    ret = tps65400_write_register(0xD5, 0b00000011); // Power-up sequence
    if (ret != ESP_OK) return ret;
    ret = tps65400_write_register(0xD9, 0b00000011); // Current limit
    if (ret != ESP_OK) return ret;
    ret = tps65400_write_register(0xD8, 0b00010100); // VREF = 0.8V
    if (ret != ESP_OK) return ret;
    ret = tps65400_write_register(0xDD, 0b00001001); // ton/toff delay = 1ms
    if (ret != ESP_OK) return ret;
    ret = tps65400_write_register(0xD3, 0b00000001); // PG/SS to PG
    if (ret != ESP_OK) return ret;
    ret = tps65400_write_register(0xDE, 0b00000001); // Digital SS time = 800µs
    if (ret != ESP_OK) return ret;

    // Step 8: Set reset wait time
    ret = tps65400_write_register(0xDC, 0b00000001); // 50ms
    if (ret != ESP_OK) return ret;

    // Step 10: turn all of them on
    ret = tps65400_write_register(0x00, 0xFF); // All pages
    if (ret != ESP_OK) return ret;
    ret = tps65400_write_register(0x01, 0b00000000); // OPERATION: ON
    if (ret != ESP_OK) return ret;

    // Step 9: Save settings as default and soft reset
    ret = tps65400_send_byte(0x11); // Save settings
    if (ret != ESP_OK) return ret;
    ret = tps65400_send_byte(0xDB); // Soft reset
    if (ret != ESP_OK) return ret;

    // Print out status
    ESP_LOGI(TAG, "TPS65400 configuration completed successfully.");
    return ESP_OK;
}

/**
 * @brief Check and print the status of the output.
 * 
 * @return esp_err_t ESP_OK if successful, otherwise an error code.
 */
esp_err_t print_tps65400_status() {
    esp_err_t ret;
    uint8_t data;

    // Ensure device handle exists
    ret = tps65400_init();
    if (ret != ESP_OK) {
        return ret;
    }

    // Read all four pages for "STATUS_BYTE"
    for (uint8_t page = 0; page < 4; page++) {
        ret = tps65400_write_register(0x00, page);
        if (ret != ESP_OK) return ret;

        // Read the status register
        ret = tps65400_read_register(0x78, &data);
        if (ret != ESP_OK) return ret;

        // Print out the status
        if (data == 0) {
            ESP_LOGI(TAG, "Status (page %d): All good", page);
        } else {
            ESP_LOGI(TAG, "Status (page %d): 0x%02X", page, data);

            if (data & (1 << 6)) {
                ESP_LOGI(TAG, "    Bit 6 is high (specific issue not defined)");
            }
            if (data & (1 << 5)) {
                ESP_LOGI(TAG, "    Overvoltage detected");
            }
            if (data & (1 << 4)) {
                ESP_LOGI(TAG, "    Overcurrent detected");
            }
            if (data & (1 << 2)) {
                ESP_LOGI(TAG, "    Overtemperature detected");
            }
            if (data & (1 << 1)) {
                ESP_LOGI(TAG, "    Command error detected");
            }
            if (data & (1 << 0)) {
                ret = tps65400_read_register(0x7A, &data);
                if (data & (1 << 7)) {
                    ESP_LOGI(TAG, "    Overvoltage detected");
                }
                if (data & (1 << 4)) {
                    ESP_LOGI(TAG, "    Undervoltage detected");
                }
            }
        }
    }

    // then clear faults
    ret = tps65400_send_byte(0x03);

    return ESP_OK;
}

