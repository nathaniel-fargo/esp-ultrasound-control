#include <stdio.h>
#include <stdint.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "lsm6dsv16x_reg.h"
#include "lsm6dsv16x.h"
#include "i2c_helper.h"


static uint8_t _i2c_addr;
static stmdev_ctx_t _dev_ctx;
static bool _accel_scale_set = false;
static bool _gyro_scale_set = false;
static lsm6dsv16x_xl_full_scale_t _full_scale_accel;
static lsm6dsv16x_gy_full_scale_t _full_scale_gyro;

// I2C read/write functions required by ST's driver
static int32_t platform_write(void *handle, uint8_t reg, const uint8_t *bufp, uint16_t len) {
    for(uint16_t i = 0; i < len; i++) {
        esp_err_t ret = i2c_write_byte(_i2c_addr, reg + i, bufp[i]);
        if (ret != ESP_OK) return -1;
    }
    return 0;
}

static int32_t platform_read(void *handle, uint8_t reg, uint8_t *bufp, uint16_t len) {
    for(uint16_t i = 0; i < len; i++) {
        esp_err_t ret = i2c_read_byte(_i2c_addr, reg + i, &bufp[i]);
        if (ret != ESP_OK) return -1;
    }
    return 0;
}

esp_err_t lsm6dsv16x_init(uint8_t i2c_addr) {
    _i2c_addr = i2c_addr;
    _dev_ctx.write_reg = platform_write;
    _dev_ctx.read_reg = platform_read;
    _dev_ctx.handle = NULL;

    // Check connection with timeout/retry
    int retry = 3;
    while (!lsm6dsv16x_is_connected() && retry--) {
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    if (retry < 0) {
        return ESP_ERR_NOT_FOUND;
    }

    // Reset the device
    if (lsm6dsv16x_device_reset() != ESP_OK) {
        return ESP_FAIL;
    }
    
    // Wait for reset to complete
    vTaskDelay(pdMS_TO_TICKS(50));

    // Set accelerometer scale (2g by default)
    if (lsm6dsv16x_set_accel_full_scale(LSM6DSV16X_2g) != ESP_OK) {
        return ESP_FAIL;
    }

    // Set accelerometer data rate (60 Hz by default)
    lsm6dsv16x_data_rate_t xl_data_rate = LSM6DSV16X_ODR_AT_60Hz;
    if (lsm6dsv16x_xl_data_rate_set(&_dev_ctx, xl_data_rate) != 0) {
        return ESP_FAIL;
    }

    // Enable Block Data Update
    if (lsm6dsv16x_block_data_update_set(&_dev_ctx, 1) != 0) {
        return ESP_FAIL;
    }

    return ESP_OK;
}

bool lsm6dsv16x_is_connected(void) {
    uint8_t id;
    if (lsm6dsv16x_device_id_get(&_dev_ctx, &id) != 0) {
        return false;
    }
    return (id == LSM6DSV16X_ID);
}

esp_err_t lsm6dsv16x_set_accel_full_scale(lsm6dsv16x_xl_full_scale_t scale) {
    if (lsm6dsv16x_xl_full_scale_set(&_dev_ctx, scale) != 0) {
        return ESP_FAIL;
    }
    _full_scale_accel = scale;
    _accel_scale_set = true;
    return ESP_OK;
}

esp_err_t lsm6dsv16x_get_accel(lsm6dsv16x_data_t *accel_data) {
    int16_t raw_data[3];
    
    if (lsm6dsv16x_acceleration_raw_get(&_dev_ctx, raw_data) != 0) {
        return ESP_FAIL;
    }

    if (!_accel_scale_set) {
        lsm6dsv16x_xl_full_scale_get(&_dev_ctx, &_full_scale_accel);
        _accel_scale_set = true;
    }

    // Convert based on scale
    switch (_full_scale_accel) {
        case LSM6DSV16X_2g:
            accel_data->x = lsm6dsv16x_from_fs2_to_mg(raw_data[0]);
            accel_data->y = lsm6dsv16x_from_fs2_to_mg(raw_data[1]);
            accel_data->z = lsm6dsv16x_from_fs2_to_mg(raw_data[2]);
            break;
        case LSM6DSV16X_4g:
            accel_data->x = lsm6dsv16x_from_fs4_to_mg(raw_data[0]);
            accel_data->y = lsm6dsv16x_from_fs4_to_mg(raw_data[1]);
            accel_data->z = lsm6dsv16x_from_fs4_to_mg(raw_data[2]);
            break;
        // Add other scales as needed
        default:
            return ESP_ERR_INVALID_STATE;
    }

    return ESP_OK;
}

esp_err_t lsm6dsv16x_set_gyro_full_scale(lsm6dsv16x_gy_full_scale_t scale) {
    if (lsm6dsv16x_gy_full_scale_set(&_dev_ctx, scale) != 0) {
        return ESP_FAIL;
    }
    _full_scale_gyro = scale;
    _gyro_scale_set = true;
    return ESP_OK;
}

esp_err_t lsm6dsv16x_get_raw_accel(lsm6dsv16x_raw_data_t *accel_data) {
    int16_t raw_data[3];
    
    if (lsm6dsv16x_acceleration_raw_get(&_dev_ctx, raw_data) != 0) {
        return ESP_FAIL;
    }

    accel_data->x = raw_data[0];
    accel_data->y = raw_data[1];
    accel_data->z = raw_data[2];

    return ESP_OK;
}

esp_err_t lsm6dsv16x_get_raw_gyro(lsm6dsv16x_raw_data_t *gyro_data) {
    int16_t raw_data[3];
    
    if (lsm6dsv16x_angular_rate_raw_get(&_dev_ctx, raw_data) != 0) {
        return ESP_FAIL;
    }

    gyro_data->x = raw_data[0];
    gyro_data->y = raw_data[1];
    gyro_data->z = raw_data[2];

    return ESP_OK;
}

esp_err_t lsm6dsv16x_get_raw_temp(int16_t *temp_val) {
    if (lsm6dsv16x_temperature_raw_get(&_dev_ctx, temp_val) != 0) {
        return ESP_FAIL;
    }
    return ESP_OK;
}

esp_err_t lsm6dsv16x_get_gyro(lsm6dsv16x_data_t *gyro_data) {
    int16_t raw_data[3];
    
    if (lsm6dsv16x_angular_rate_raw_get(&_dev_ctx, raw_data) != 0) {
        return ESP_FAIL;
    }

    if (!_gyro_scale_set) {
        lsm6dsv16x_gy_full_scale_get(&_dev_ctx, &_full_scale_gyro);
        _gyro_scale_set = true;
    }

    // Convert based on scale
    switch (_full_scale_gyro) {
        case LSM6DSV16X_125dps:
            gyro_data->x = lsm6dsv16x_from_fs125_to_mdps(raw_data[0]);
            gyro_data->y = lsm6dsv16x_from_fs125_to_mdps(raw_data[1]);
            gyro_data->z = lsm6dsv16x_from_fs125_to_mdps(raw_data[2]);
            break;
        case LSM6DSV16X_250dps:
            gyro_data->x = lsm6dsv16x_from_fs250_to_mdps(raw_data[0]);
            gyro_data->y = lsm6dsv16x_from_fs250_to_mdps(raw_data[1]);
            gyro_data->z = lsm6dsv16x_from_fs250_to_mdps(raw_data[2]);
            break;
        case LSM6DSV16X_500dps:
            gyro_data->x = lsm6dsv16x_from_fs500_to_mdps(raw_data[0]);
            gyro_data->y = lsm6dsv16x_from_fs500_to_mdps(raw_data[1]);
            gyro_data->z = lsm6dsv16x_from_fs500_to_mdps(raw_data[2]);
            break;
        case LSM6DSV16X_2000dps:
            gyro_data->x = lsm6dsv16x_from_fs2000_to_mdps(raw_data[0]);
            gyro_data->y = lsm6dsv16x_from_fs2000_to_mdps(raw_data[1]);
            gyro_data->z = lsm6dsv16x_from_fs2000_to_mdps(raw_data[2]);
            break;
        default:
            return ESP_ERR_INVALID_STATE;
    }

    return ESP_OK;
}

esp_err_t lsm6dsv16x_device_reset(void) {
    uint8_t rst = 1;
    
    // Write directly to FUNC_CFG_ACCESS register to trigger software reset
    if (platform_write(NULL, LSM6DSV16X_FUNC_CFG_ACCESS, &rst, 1) != 0) {
        return ESP_FAIL;
    }
    
    // Wait a bit for the reset to complete
    vTaskDelay(pdMS_TO_TICKS(10));
    
    // Reset our internal state
    _accel_scale_set = false;
    _gyro_scale_set = false;
    
    return ESP_OK;
}

esp_err_t lsm6dsv16x_set_accel_mode(lsm6dsv16x_xl_mode_t mode) {
    if (lsm6dsv16x_xl_mode_set(&_dev_ctx, mode) != 0) {
        return ESP_FAIL;
    }
    return ESP_OK;
}

esp_err_t lsm6dsv16x_set_gyro_mode(lsm6dsv16x_gy_mode_t mode) {
    if (lsm6dsv16x_gy_mode_set(&_dev_ctx, mode) != 0) {
        return ESP_FAIL;
    }
    return ESP_OK;
}

bool lsm6dsv16x_check_status(void) {
    lsm6dsv16x_all_sources_t status;
    if (lsm6dsv16x_all_sources_get(&_dev_ctx, &status) != 0) {
        return false;
    }
    return (status.drdy_xl && status.drdy_gy);
}

bool lsm6dsv16x_check_accel_status(void) {
    lsm6dsv16x_all_sources_t status;
    if (lsm6dsv16x_all_sources_get(&_dev_ctx, &status) != 0) {
        return false;
    }
    return status.drdy_xl;
}

bool lsm6dsv16x_check_gyro_status(void) {
    lsm6dsv16x_all_sources_t status;
    if (lsm6dsv16x_all_sources_get(&_dev_ctx, &status) != 0) {
        return false;
    }
    return status.drdy_gy;
}

bool lsm6dsv16x_check_temp_status(void) {
    lsm6dsv16x_all_sources_t status;
    if (lsm6dsv16x_all_sources_get(&_dev_ctx, &status) != 0) {
        return false;
    }
    return status.drdy_temp;
}

esp_err_t lsm6dsv16x_debug_config(void) {
    uint8_t reg_val;
    
    // Read CTRL1 register (data rate and scale settings)
    if (platform_read(NULL, LSM6DSV16X_CTRL1, &reg_val, 1) != 0) {
        printf("Failed to read CTRL1\n");
        return ESP_FAIL;
    }
    printf("CTRL1: 0x%02X\n", reg_val);
    
    // Read CTRL3 register (BDU and other settings)
    if (platform_read(NULL, LSM6DSV16X_CTRL3, &reg_val, 1) != 0) {
        printf("Failed to read CTRL3\n");
        return ESP_FAIL;
    }
    printf("CTRL3: 0x%02X\n", reg_val);

    // Read STATUS register
    if (platform_read(NULL, LSM6DSV16X_STATUS_REG, &reg_val, 1) != 0) {
        printf("Failed to read STATUS\n");
        return ESP_FAIL;
    }
    printf("STATUS: 0x%02X\n", reg_val);

    return ESP_OK;
}

lsm6dsv16x_gy_full_scale_t lsm6dsv16x_get_gyro_full_scale(void) {
    return _full_scale_gyro;
}

esp_err_t lsm6dsv16x_set_gyro_data_rate(lsm6dsv16x_data_rate_t rate) {
    if (lsm6dsv16x_gy_data_rate_set(&_dev_ctx, rate) != 0) {
        return ESP_FAIL;
    }
    return ESP_OK;
}

esp_err_t lsm6dsv16x_set_accel_hp_filter(lsm6dsv16x_hp_filter_t filter) {
    uint8_t reg_val;
    
    // Read current CTRL8 register value
    if (platform_read(NULL, LSM6DSV16X_CTRL8, &reg_val, 1) != 0) {
        return ESP_FAIL;
    }
    
    // Clear and set HP filter bits (bits 5:4)
    reg_val &= ~(0x03 << 4);  // Clear bits 5:4
    reg_val |= ((filter & 0x03) << 4);  // Set new filter value
    
    // Write back to CTRL8
    if (platform_write(NULL, LSM6DSV16X_CTRL8, &reg_val, 1) != 0) {
        return ESP_FAIL;
    }
    
    return ESP_OK;
}

esp_err_t lsm6dsv16x_set_gyro_hp_filter(lsm6dsv16x_hp_filter_t filter) {
    uint8_t reg_val;
    
    // Read current CTRL7 register value
    if (platform_read(NULL, LSM6DSV16X_CTRL7, &reg_val, 1) != 0) {
        return ESP_FAIL;
    }
    
    // Clear and set HP filter bits (bits 7:6)
    reg_val &= ~(0x03 << 6);  // Clear bits 7:6
    reg_val |= ((filter & 0x03) << 6);  // Set new filter value
    
    // Write back to CTRL7
    if (platform_write(NULL, LSM6DSV16X_CTRL7, &reg_val, 1) != 0) {
        return ESP_FAIL;
    }
    
    return ESP_OK;
}

esp_err_t lsm6dsv16x_get_accel_hp_filter(lsm6dsv16x_hp_filter_t *filter) {
    uint8_t reg_val;
    
    if (platform_read(NULL, LSM6DSV16X_CTRL8, &reg_val, 1) != 0) {
        return ESP_FAIL;
    }
    
    *filter = (reg_val >> 4) & 0x03;
    return ESP_OK;
}

esp_err_t lsm6dsv16x_get_gyro_hp_filter(lsm6dsv16x_hp_filter_t *filter) {
    uint8_t reg_val;
    
    if (platform_read(NULL, LSM6DSV16X_CTRL7, &reg_val, 1) != 0) {
        return ESP_FAIL;
    }
    
    *filter = (reg_val >> 6) & 0x03;
    return ESP_OK;
}

// Implement other functions similarly... 
