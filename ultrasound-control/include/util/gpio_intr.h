#ifndef GPIO_INTR_H
#define GPIO_INTR_H

#include "esp_err.h"
#include <stdbool.h>

/**
 * @brief Initialize GPIO with interrupt for button pin
 * 
 * Configures the button pin as an input with interrupt on positive edge.
 * 
 * @return ESP_OK on success, or an error code on failure
 */
esp_err_t init_button_gpio_interrupt(void);

// SEN pin interrupt management functions
esp_err_t init_sen_interrupt(void);
esp_err_t deinit_sen_interrupt(void);
bool get_sen_state(void);
void update_sen_state(void);

#endif // GPIO_INTR_H 