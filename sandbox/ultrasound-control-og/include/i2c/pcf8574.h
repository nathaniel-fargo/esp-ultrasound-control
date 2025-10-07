#ifndef PCF8574_H
#define PCF8574_H

#include <stdint.h>
#include "esp_err.h"

// Function prototypes
esp_err_t pcf8574_write_LEDs(uint8_t data);
esp_err_t pcf8574_LED_animation();

#endif // PCF8574_H