#include "i2c/i2c_helper.h"
#include <stdio.h>
#include <stdint.h>

#define TPS65400_I2C_ADDRESS 0x69

/**
 * @brief Write data to a TPS65400 register with error checking.
 * 
 * @param reg Register address to write to.
 * @param data Data to write to the register.
 * @return esp_err_t ESP_OK if successful, otherwise an error code.
 */
esp_err_t tps65400_write_register(uint8_t reg, uint8_t data) {
    esp_err_t ret = i2c_write_byte(TPS65400_I2C_ADDRESS, reg, data);
    if (ret != ESP_OK) {
        printf("[TPS65400] Error: Failed to write to register 0x%02X, error: %s\n", reg, esp_err_to_name(ret));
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
    esp_err_t ret = i2c_send_byte(TPS65400_I2C_ADDRESS, data);
    if (ret != ESP_OK) {
        printf("[TPS65400] Error: Failed to send byte, error: %s\n", esp_err_to_name(ret));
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
    esp_err_t ret = i2c_read_byte(TPS65400_I2C_ADDRESS, reg, data);
    if (ret != ESP_OK) {
        printf("[TPS65400] Error: Failed to read from register 0x%02X, error: %s\n", reg, esp_err_to_name(ret));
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
    printf("TPS65400 configuration completed successfully.\n");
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

    // Read all four pages for "STATUS_BYTE"
    for (uint8_t page = 0; page < 4; page++) {
        ret = tps65400_write_register(0x00, page);
        if (ret != ESP_OK) return ret;

        // Read the status register
        ret = tps65400_read_register(0x78, &data);
        if (ret != ESP_OK) return ret;

        // Print out the status
        if (data == 0) {
            printf("[TPS65400] Status (page %d): All good\n", page);
        } else {
            printf("[TPS65400] Status (page %d): 0x%02X\n", page, data);

            if (data & (1 << 6)) {
                printf("    Bit 6 is high (specific issue not defined)\n");
            }
            if (data & (1 << 5)) {
                printf("    Overvoltage detected\n");
            }
            if (data & (1 << 4)) {
                printf("    Overcurrent detected\n");
            }
            if (data & (1 << 2)) {
                printf("    Overtemperature detected\n");
            }
            if (data & (1 << 1)) {
                printf("    Command error detected\n");
            }
            if (data & (1 << 0)) {
                ret = tps65400_read_register(0x7A, &data);
                if (data & (1 << 7)) {
                    printf("    Overvoltage detected\n");
                }
                if (data & (1 << 4)) {
                    printf("    Undervoltage detected\n");
                }
            }

        }
    }
    
    // // read out STATUS_MFR_SPECIFIC
    // ret = tps65400_read_register(0x80, &data);
    // if (ret != ESP_OK) return ret;
    // if (data != 0) {
    //     printf("[TPS65400] MFR Specific Status: 0x%02X\n", data);
    // }

    // then clear faults
    ret = tps65400_send_byte(0x03);

    return ESP_OK;

};