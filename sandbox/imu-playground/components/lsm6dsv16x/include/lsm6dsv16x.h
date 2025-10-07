#ifndef LSM6DSV16X_H
#define LSM6DSV16X_H

#include <stdio.h>
#include <stdint.h>
#include <stdbool.h>
#include "lsm6dsv16x_reg.h"
#include "esp_err.h"

#define LSM6DSV16X_ADDRESS_LOW    0x6A  // Default
#define LSM6DSV16X_ADDRESS_HIGH   0x6B

typedef struct {
    float x;
    float y;
    float z;
} lsm6dsv16x_data_t;

typedef struct {
    int16_t x;
    int16_t y;
    int16_t z;
} lsm6dsv16x_raw_data_t;

esp_err_t lsm6dsv16x_init(uint8_t i2c_addr);
bool lsm6dsv16x_is_connected(void);

esp_err_t lsm6dsv16x_set_accel_full_scale(lsm6dsv16x_xl_full_scale_t scale);
esp_err_t lsm6dsv16x_set_gyro_full_scale(lsm6dsv16x_gy_full_scale_t scale);

esp_err_t lsm6dsv16x_get_raw_accel(lsm6dsv16x_raw_data_t *accel_data);
esp_err_t lsm6dsv16x_get_raw_gyro(lsm6dsv16x_raw_data_t *gyro_data);
esp_err_t lsm6dsv16x_get_raw_temp(int16_t *temp_val);

esp_err_t lsm6dsv16x_get_accel(lsm6dsv16x_data_t *accel_data);
esp_err_t lsm6dsv16x_get_gyro(lsm6dsv16x_data_t *gyro_data);

esp_err_t lsm6dsv16x_device_reset(void);
esp_err_t lsm6dsv16x_set_accel_mode(lsm6dsv16x_xl_mode_t mode);
esp_err_t lsm6dsv16x_set_gyro_mode(lsm6dsv16x_gy_mode_t mode);

bool lsm6dsv16x_check_status(void);
bool lsm6dsv16x_check_accel_status(void);
bool lsm6dsv16x_check_gyro_status(void);
bool lsm6dsv16x_check_temp_status(void);

esp_err_t lsm6dsv16x_debug_config(void);

lsm6dsv16x_gy_full_scale_t lsm6dsv16x_get_gyro_full_scale(void);
esp_err_t lsm6dsv16x_set_gyro_data_rate(lsm6dsv16x_data_rate_t rate);

// High-pass filter configuration
typedef enum {
    LSM6DSV16X_HP_FILTER_NONE = 0,
    LSM6DSV16X_HP_FILTER_0_016Hz,
    LSM6DSV16X_HP_FILTER_0_065Hz,
    LSM6DSV16X_HP_FILTER_0_260Hz,
    LSM6DSV16X_HP_FILTER_1_04Hz
} lsm6dsv16x_hp_filter_t;

esp_err_t lsm6dsv16x_set_accel_hp_filter(lsm6dsv16x_hp_filter_t filter);
esp_err_t lsm6dsv16x_set_gyro_hp_filter(lsm6dsv16x_hp_filter_t filter);
esp_err_t lsm6dsv16x_get_accel_hp_filter(lsm6dsv16x_hp_filter_t *filter);
esp_err_t lsm6dsv16x_get_gyro_hp_filter(lsm6dsv16x_hp_filter_t *filter);

#endif // LSM6DSV16X_H 