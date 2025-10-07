#ifndef GPIO_CONFIG_H
#define GPIO_CONFIG_H

#include "driver/gpio.h"

// GPIO Pin Definitions
#define GPIO_SWITCH_PIN 46
#define GPIO_BUTTON_PIN 45
#define GPIO_INPUT_PIN_SEL ((1ULL<<GPIO_SWITCH_PIN) | (1ULL<<GPIO_BUTTON_PIN))

// GPIO Check Interval
#define GPIO_CHECK_INTERVAL_MS 250  // Check GPIO every 250ms

// Initialize GPIO configuration
esp_err_t init_gpio(void);

#endif // GPIO_CONFIG_H 