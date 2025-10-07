#ifndef GPIO_INTR_H
#define GPIO_INTR_H

#include "esp_err.h"
#include <stdbool.h>

/**
 * @brief Initialize GPIO with interrupt for switch pin
 * 
 * Configures the switch pin as an input with interrupt on positive edge,
 * and enables it as a wakeup source for light sleep mode.
 * 
 * @return ESP_OK on success, or an error code on failure
 */
esp_err_t init_switch_gpio_interrupt(void);

/**
 * @brief Check if the switch has been activated via interrupt
 * 
 * @return true if the switch has been activated, false otherwise
 */
bool is_switch_activated(void);

/**
 * @brief Clear the switch activated flag
 */
void clear_switch_activated(void);

#endif // GPIO_INTR_H 