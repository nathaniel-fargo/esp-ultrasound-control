#include <stdint.h>
#include <stdio.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_timer.h"

#include "lsm6dsv16x.h"
#include <math.h>

#define GRAVITY 9.81
#define TIME_STEP_MS 1000
#define DEG_TO_RAD (M_PI / 180.0)
#define MICROSECONDS_TO_SECONDS (1.0f / 1000000.0f)
#define GRAVITY_MAGNITUDE 9.81f
#define STATIONARY_ACCEL_THRESHOLD 0.1f    // m/s^2
#define STATIONARY_GYRO_THRESHOLD  0.05f   // rad/s
#define VELOCITY_DECAY_FACTOR      0.95f   // Decay factor for velocity when nearly stationary
#define COMPLEMENTARY_ALPHA        0.02f   // Weight for accelerometer in complementary filter

// Helper function: Quaternion multiplication
void quaternion_multiply(float q1[4], float q2[4], float result[4]) {
    result[0] = q1[0] * q2[0] - q1[1] * q2[1] - q1[2] * q2[2] - q1[3] * q2[3];
    result[1] = q1[0] * q2[1] + q1[1] * q2[0] + q1[2] * q2[3] - q1[3] * q2[2];
    result[2] = q1[0] * q2[2] - q1[1] * q2[3] + q1[2] * q2[0] + q1[3] * q2[1];
    result[3] = q1[0] * q2[3] + q1[1] * q2[2] - q1[2] * q2[1] + q1[3] * q2[0];
}

// Helper function: Rotate vector using quaternion
void rotate_vector(float q[4], float v[3], float result[3]) {
    float q_conj[4] = { q[0], -q[1], -q[2], -q[3] };
    float v_quat[4] = { 0, v[0], v[1], v[2] };
    float temp[4], rotated[4];
    
    quaternion_multiply(q, v_quat, temp);
    quaternion_multiply(temp, q_conj, rotated);

    result[0] = rotated[1];
    result[1] = rotated[2];
    result[2] = rotated[3];
}

// Calculate initial orientation from accelerometer (gravity vector)
void calculate_initial_orientation(lsm6dsv16x_data_t *accel_data, float orientation[4]) {
    // Normalize acceleration vector
    float acc_magnitude = sqrt(accel_data->x * accel_data->x + 
                             accel_data->y * accel_data->y + 
                             accel_data->z * accel_data->z);
    
    float ax = accel_data->x / acc_magnitude;
    float ay = accel_data->y / acc_magnitude;
    float az = accel_data->z / acc_magnitude;
    
    // Calculate rotation from [0,0,1] to measured gravity vector
    float angle = acos(az);
    float axis_x = -ay;
    float axis_y = ax;
    float axis_magnitude = sqrt(axis_x * axis_x + axis_y * axis_y);
    
    if (axis_magnitude > 0.001f) {
        axis_x /= axis_magnitude;
        axis_y /= axis_magnitude;
        
        float half_angle = angle * 0.5f;
        float sin_half = sin(half_angle);
        
        orientation[0] = cos(half_angle);
        orientation[1] = axis_x * sin_half;
        orientation[2] = axis_y * sin_half;
        orientation[3] = 0.0f;
    } else {
        // Device is level, use identity quaternion
        orientation[0] = 1.0f;
        orientation[1] = 0.0f;
        orientation[2] = 0.0f;
        orientation[3] = 0.0f;
    }
}

// Remove gravity from accelerometer readings
void remove_gravity(float q[4], lsm6dsv16x_data_t *accel_data, float result[3]) {
    // Calculate gravity vector in sensor frame
    float gravity[3];
    float inv_q[4] = {q[0], -q[1], -q[2], -q[3]};
    rotate_vector(inv_q, (float[]){0, 0, GRAVITY_MAGNITUDE}, gravity);
    
    // Subtract gravity
    result[0] = accel_data->x - gravity[0];
    result[1] = accel_data->y - gravity[1];
    result[2] = accel_data->z - gravity[2];
}

// Check if device is approximately stationary
bool is_stationary(lsm6dsv16x_data_t *accel_data, lsm6dsv16x_data_t *gyro_data) {
    float accel_magnitude = sqrt(accel_data->x * accel_data->x + 
                               accel_data->y * accel_data->y + 
                               accel_data->z * accel_data->z);
    
    float gyro_magnitude = sqrt(gyro_data->x * gyro_data->x + 
                               gyro_data->y * gyro_data->y + 
                               gyro_data->z * gyro_data->z) * DEG_TO_RAD;
    
    // Check if acceleration is close to gravity and angular velocity is near zero
    return (fabs(accel_magnitude - GRAVITY_MAGNITUDE) < STATIONARY_ACCEL_THRESHOLD) &&
            (gyro_magnitude < STATIONARY_GYRO_THRESHOLD);
}

// Apply complementary filter to quaternion using accelerometer data
void apply_complementary_filter(float q[4], lsm6dsv16x_data_t *accel_data) {
    // Calculate gravity direction from current orientation
    float gravity_from_q[3];
    float inv_q[4] = {q[0], -q[1], -q[2], -q[3]};
    rotate_vector(inv_q, (float[]){0, 0, 1}, gravity_from_q);
    
    // Get normalized accelerometer vector
    float acc_magnitude = sqrt(accel_data->x * accel_data->x + 
                              accel_data->y * accel_data->y + 
                              accel_data->z * accel_data->z);
    float acc_norm[3] = {
        accel_data->x / acc_magnitude,
        accel_data->y / acc_magnitude,
        accel_data->z / acc_magnitude
    };
    
    // Calculate rotation axis and angle between vectors
    float cross_product[3] = {
        gravity_from_q[1] * acc_norm[2] - gravity_from_q[2] * acc_norm[1],
        gravity_from_q[2] * acc_norm[0] - gravity_from_q[0] * acc_norm[2],
        gravity_from_q[0] * acc_norm[1] - gravity_from_q[1] * acc_norm[0]
    };
    
    float correction_q[4] = {1.0f, 0.0f, 0.0f, 0.0f};
    float cross_magnitude = sqrt(cross_product[0] * cross_product[0] +
                               cross_product[1] * cross_product[1] +
                               cross_product[2] * cross_product[2]);
    
    if (cross_magnitude > 0.001f) {
        float dot_product = gravity_from_q[0] * acc_norm[0] +
                          gravity_from_q[1] * acc_norm[1] +
                          gravity_from_q[2] * acc_norm[2];
        float correction_angle = COMPLEMENTARY_ALPHA * acos(dot_product);
        
        correction_q[0] = cos(correction_angle / 2.0f);
        float sin_correction = sin(correction_angle / 2.0f) / cross_magnitude;
        correction_q[1] = cross_product[0] * sin_correction;
        correction_q[2] = cross_product[1] * sin_correction;
        correction_q[3] = cross_product[2] * sin_correction;
    }
    
    // Apply correction
    float temp_q[4];
    quaternion_multiply(correction_q, q, temp_q);
    for (int i = 0; i < 4; i++) {
        q[i] = temp_q[i];
    }
}

void app_main() {
    esp_err_t ret;

    // Initialize I2C
    ret = i2c_master_init(21, 22); // Set SDA to GPIO 21, SCL to GPIO 22
    if (ret != ESP_OK) {
        printf("I2C initialization failed: %s\n", esp_err_to_name(ret));
        return;
    }

    // Initialize IMU
    ret = lsm6dsv16x_init(LSM6DSV16X_ADDRESS_HIGH);
    if (ret != ESP_OK) {
        printf("LSM6DSV16X initialization failed: %s\n", esp_err_to_name(ret));
        return;
    }

    // Reset device and configure
    lsm6dsv16x_device_reset();
    lsm6dsv16x_set_accel_full_scale(LSM6DSV16X_4g);
    lsm6dsv16x_set_gyro_full_scale(LSM6DSV16X_2000dps);
    lsm6dsv16x_set_accel_mode(LSM6DSV16X_GY_HIGH_PERFORMANCE_MD);
    lsm6dsv16x_set_gyro_mode(LSM6DSV16X_GY_HIGH_PERFORMANCE_MD);

    // Enable high-pass filters
    lsm6dsv16x_set_accel_hp_filter(LSM6DSV16X_HP_FILTER_0_260Hz); // ~4s time constant
    lsm6dsv16x_set_gyro_hp_filter(LSM6DSV16X_HP_FILTER_0_260Hz);  // ~4s time constant

    // Variables
    lsm6dsv16x_data_t accel_data, gyro_data;
    float velocity[3] = {0.0, 0.0, 0.0};
    float position[3] = {0.0, 0.0, 0.0};
    float orientation[4] = {1.0, 0.0, 0.0, 0.0}; // Quaternion: w, x, y, z
    float dt;
    int64_t last_time = esp_timer_get_time();
    int64_t last_print_time = esp_timer_get_time();

    // Wait for sensor to stabilize
    vTaskDelay(pdMS_TO_TICKS(1000));

    // Get initial accelerometer reading for orientation
    ret = lsm6dsv16x_get_accel(&accel_data);
    if (ret == ESP_OK) {
        calculate_initial_orientation(&accel_data, orientation);
        printf("Initial orientation: w=%f, x=%f, y=%f, z=%f\n",
               orientation[0], orientation[1], orientation[2], orientation[3]);
    }

    // Set gyroscope data rate
    lsm6dsv16x_data_rate_t gy_data_rate = LSM6DSV16X_ODR_AT_60Hz;
    if (lsm6dsv16x_set_gyro_data_rate(gy_data_rate) != ESP_OK) {
        printf("Failed to set gyro data rate\n");
        return;
    }

    // Debug prints for raw data
    lsm6dsv16x_raw_data_t raw_gyro;
    ret = lsm6dsv16x_get_raw_gyro(&raw_gyro);
    printf("Raw gyro data: x=%d, y=%d, z=%d\n", raw_gyro.x, raw_gyro.y, raw_gyro.z);

    // Print the actual gyro data before conversion
    ret = lsm6dsv16x_get_gyro(&gyro_data);
    printf("Gyro data (mdps): x=%f, y=%f, z=%f\n", gyro_data.x, gyro_data.y, gyro_data.z);

    printf("Starting combined motion and rotation tracking...\n");

    // After initialization
    printf("Gyro scale setting: %d\n", lsm6dsv16x_get_gyro_full_scale());
    lsm6dsv16x_debug_config(); // This will print register values

    while (true) {

        for (int i = 0; i < 100; i++) {

            // Read accelerometer and gyroscope data
            ret = lsm6dsv16x_get_accel(&accel_data);
            if (ret != ESP_OK) {
                printf("Error reading accelerometer: %s\n", esp_err_to_name(ret));
                continue;
            }
            ret = lsm6dsv16x_get_gyro(&gyro_data);
            if (ret != ESP_OK) {
                printf("Error reading gyroscope: %s\n", esp_err_to_name(ret));
                continue;
            }

            // Convert gyroscope readings to radians
            float gx = gyro_data.x * DEG_TO_RAD;
            float gy = gyro_data.y * DEG_TO_RAD;
            float gz = gyro_data.z * DEG_TO_RAD;

            // Remove gravity and get linear acceleration
            float linear_accel[3];
            remove_gravity(orientation, &accel_data, linear_accel);

            // Check if device is stationary
            bool stationary = is_stationary(&accel_data, &gyro_data);

            // Calculate actual dt
            int64_t current_time = esp_timer_get_time();
            dt = (float)(current_time - last_time) * MICROSECONDS_TO_SECONDS;
            // Sanity check on dt
            if (dt > 0.1f) { // More than 100ms has passed
                printf("Warning: Large dt detected: %f seconds\n", dt);
                dt = TIME_STEP_MS / 1000.0f; // Use nominal value instead
            }
            last_time = current_time;

            // Update orientation quaternion (gyroscope integration)
            float q_dot[4] = {
                0.5 * (-orientation[1] * gx - orientation[2] * gy - orientation[3] * gz),
                0.5 * ( orientation[0] * gx + orientation[2] * gz - orientation[3] * gy),
                0.5 * ( orientation[0] * gy - orientation[1] * gz + orientation[3] * gx),
                0.5 * ( orientation[0] * gz + orientation[1] * gy - orientation[2] * gx)
            };
            for (int i = 0; i < 4; i++) {
                orientation[i] += q_dot[i] * dt;
            }

            // Normalize quaternion
            float norm = sqrt(orientation[0] * orientation[0] + orientation[1] * orientation[1] +
                            orientation[2] * orientation[2] + orientation[3] * orientation[3]);
            for (int i = 0; i < 4; i++) {
                orientation[i] /= norm;
            }

            // Apply complementary filter when device is relatively stable
            if (stationary) {
                apply_complementary_filter(orientation, &accel_data);
            }

            // Rotate accelerometer data to global frame
            float accel_global[3];
            rotate_vector(orientation, linear_accel, accel_global);

            // Integrate acceleration to calculate velocity and position
            for (int i = 0; i < 3; i++) {
                // Apply velocity decay when nearly stationary
                if (stationary) {
                    velocity[i] *= VELOCITY_DECAY_FACTOR;
                }
                velocity[i] += accel_global[i] * dt;
                position[i] += velocity[i] * dt;
            }

        }

        // Check if it's time to print (every TIME_STEP_MS milliseconds)
        int64_t current_time = esp_timer_get_time();
        if ((current_time - last_print_time) >= (TIME_STEP_MS * 1000)) { // Convert ms to µs
            // Print results
            printf("Position (m): x=%f, y=%f, z=%f\n", position[0], position[1], position[2]);
            printf("Orientation (quat): w=%f, x=%f, y=%f, z=%f\n", 
                   orientation[0], orientation[1], orientation[2], orientation[3]);
            
            last_print_time = current_time;
        }

    }
}

