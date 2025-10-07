#include <stdint.h>
#include <stdio.h>
#include "lsm6dsv16x.h"

void app_main() {
    printf("Hello, World!\n");

    while (true) {
        vTaskDelay(pdMS_TO_TICKS(1000));

        lsm6dsv16x_data_t accel_data;
        lsm6dsv16x_get_accel(&accel_data);
        printf("Accelerometer: x=%f, y=%f, z=%f\n", accel_data.x, accel_data.y, accel_data.z);
        
    }
}
