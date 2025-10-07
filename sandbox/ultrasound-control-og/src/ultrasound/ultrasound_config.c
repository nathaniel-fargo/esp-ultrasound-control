#include "esp_err.h"
#include "driver/gpio.h"
#include "soc/gpio_struct.h"
#include "esp_log.h"

#include "ultrasound/ultrasound_config.h"
#include "ultrasound/ultrasound_cmd.h"
#include "util/command_interface.h"

static ultrasound_config_t ultrasound_config = {
    .scan_depth = 0x15, // 512 samples
    .scan_fov = 90, // 90 degrees
    .scan_resolution = 61, // 32 scanlines
    .scanline_sample_rate = 6,
    .image_processing_options = 0x80, // idek
    .tx_config = 0x80, // idek
    .tx_bf_config = 0x28, // Start pattern at 0x005 [0x085] (2 * 2 + 1), start delay at 0x010 [0x090] (2 * 8)
    .tx_reset = 0, // reset off initially
    .uc_bus_status = 1,
    .scan_without_sources = 1, 
    .ft_bus_status = 0 // disable
};
static const char *TAG = "ULTRASOUND_CONTROL";

// Predefine functions
void send_all_config(void);

// Create GPIO
esp_err_t init_ultrasound_config (void) {

    esp_err_t ret;
    
    // Initialize GPIO ouptut 
    // Pulse Reset, Pulse PDN, Pulse CRC Enable, Echo Profile, Echo PDN, Tshut
    gpio_config_t io_conf_output = {
        .pin_bit_mask = (1ULL << GPIO_PULSE_RESET) | (1ULL << GPIO_PULSE_PDN) | (1ULL << GPIO_PULSE_CRC_EN) | (1ULL << GPIO_ECHO_PROF) | (1ULL << GPIO_ECHO_PDN),
        .mode = GPIO_MODE_OUTPUT,
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .intr_type = GPIO_INTR_DISABLE
    };

    // Initialize GPIO input
    // Pulse CRC Error, Tshut
    gpio_config_t io_conf_input = {
        .pin_bit_mask = (1ULL << GPIO_PULSE_CRC_ERR) | (1ULL << GPIO_PULSE_TSHUT),
        .mode = GPIO_MODE_INPUT,
        .pull_down_en = GPIO_PULLDOWN_ENABLE,
        .pull_up_en = GPIO_PULLUP_DISABLE,
        .intr_type = GPIO_INTR_DISABLE
    };

    // Config GPIOs
    ret = gpio_config(&io_conf_output);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "[Ultrasound] gpio_config failed: %s\n", esp_err_to_name(ret));
        return ret;
    }
    ret = gpio_config(&io_conf_input);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "[Ultrasound] gpio_config failed: %s\n", esp_err_to_name(ret));
        return ret;
    }

    // Set initial values
    gpio_set_level(GPIO_PULSE_RESET, 0);
    gpio_set_level(GPIO_PULSE_PDN, 0);
    gpio_set_level(GPIO_PULSE_CRC_EN, 0);
    gpio_set_level(GPIO_ECHO_PROF, 0);
    gpio_set_level(GPIO_ECHO_PDN, 0);

    // Write initial UART commands
    send_all_config();

    return ESP_OK;
    
}

// Scan Depth Functions
void ultrasound_tx_set_scan_depth(void) {
    send_command((CMD_SET_SCAN_DEPTH << 8) | ultrasound_config.scan_depth);
}

void ultrasound_rx_set_scan_depth(uint8_t depth) {
    if (depth >= MIN_SCAN_DEPTH && depth <= MAX_SCAN_DEPTH) {
        ultrasound_config.scan_depth = depth;
    }
}

void ultrasound_rx_get_scan_depth(void) {
    send_command((CMD_GET_SCAN_DEPTH << 8) | ultrasound_config.scan_depth);
}

// Scan FOV Functions
void ultrasound_tx_set_scan_fov(void) {
    send_command((CMD_SET_SCAN_FOV << 8) | ultrasound_config.scan_fov);
}

void ultrasound_rx_set_scan_fov(uint8_t fov) {
    if (fov >= MIN_SCAN_FOV && fov <= MAX_SCAN_FOV) {
        ultrasound_config.scan_fov = fov;
    }
}

void ultrasound_rx_get_scan_fov(void) {
    send_command((CMD_GET_SCAN_FOV << 8) | ultrasound_config.scan_fov);
}

// Scan Resolution Functions
void ultrasound_tx_set_scan_resolution(void) {
    send_command((CMD_SET_SCAN_RESOLUTION << 8) | ultrasound_config.scan_resolution);
}

void ultrasound_rx_set_scan_resolution(uint8_t resolution) {
    if (resolution >= MIN_SCAN_RESOLUTION && resolution <= MAX_SCAN_RESOLUTION) {
        ultrasound_config.scan_resolution = resolution;
    }
}

void ultrasound_rx_get_scan_resolution(void) {
    send_command((CMD_GET_SCAN_RESOLUTION << 8) | ultrasound_config.scan_resolution);
}

// Sample Rate Functions
void ultrasound_tx_set_scanline_sample_rate(void) {
    send_command((CMD_SET_SAMPLE_RATE << 8) | ultrasound_config.scanline_sample_rate);
}

void ultrasound_rx_set_scanline_sample_rate(uint8_t sample_rate) {
    if (sample_rate >= MIN_SAMPLE_RATE && sample_rate <= MAX_SAMPLE_RATE) {
        ultrasound_config.scanline_sample_rate = sample_rate;
    }
}

void ultrasound_rx_get_scanline_sample_rate(void) {
    send_command((CMD_GET_SAMPLE_RATE << 8) | ultrasound_config.scanline_sample_rate);
}

// Image Processing Functions
void ultrasound_tx_set_image_processing_options(void) {
    send_command((CMD_SET_IMAGE_PROCESSING << 8) | ultrasound_config.image_processing_options);
}

void ultrasound_rx_set_image_processing_options(uint8_t options) {
    ultrasound_config.image_processing_options = options;
}

void ultrasound_rx_get_image_processing_options(void) {
    send_command((CMD_GET_IMAGE_PROCESSING << 8) | ultrasound_config.image_processing_options);
}

// TX Config Functions
void ultrasound_tx_set_tx_config(void) {
    send_command((CMD_SET_TX_CONFIG << 8) | ultrasound_config.tx_config);
}

void ultrasound_rx_set_tx_config(uint8_t config) {
    ultrasound_config.tx_config = config;
}

void ultrasound_rx_get_tx_config(void) {
    send_command((CMD_GET_TX_CONFIG << 8) | ultrasound_config.tx_config);
}

// TX Beamforming Functions
void ultrasound_tx_set_tx_bf_config(void) {
    send_command((CMD_SET_TX_BF_CONFIG << 8) | ultrasound_config.tx_bf_config);
}

void ultrasound_rx_set_tx_bf_config(uint8_t config) {
    ESP_LOGI(TAG, "[Ultrasound] Setting TX BF Config to %d", config);
    ultrasound_config.tx_bf_config = config;
}

void ultrasound_rx_get_tx_bf_config(void) {
    send_command((CMD_GET_TX_BF_CONFIG << 8) | ultrasound_config.tx_bf_config);
}

// TX Reset Functions
void ultrasound_rx_set_tx_reset(uint8_t reset) {
    ultrasound_config.tx_reset = reset;
    // set the GPIO 
    gpio_set_level(GPIO_PULSE_RESET, reset & 0x01);
    uint8_t reset_status = gpio_get_level(GPIO_PULSE_RESET);
    ESP_LOGI(TAG, "[Ultrasound] TX Reset: set to %d, status is %d", reset, reset_status);
    // report the status of the reset
    ultrasound_rx_get_tx_reset();
}

void ultrasound_rx_get_tx_reset(void) {
    send_command((CMD_GET_TX_RESET << 8) | ultrasound_config.tx_reset);
}

// Helper function to send all configuration parameters
void send_all_config(void) {
    ultrasound_tx_set_scan_depth();
    ultrasound_tx_set_scan_fov();
    ultrasound_tx_set_scan_resolution();
    ultrasound_tx_set_scanline_sample_rate();
    ultrasound_tx_set_image_processing_options();
    ultrasound_tx_set_tx_config();
    ultrasound_tx_set_tx_bf_config();
    // enable scanning without sources
    send_command((CMD_SET_DATA_RECIPIENT << 8) | (ultrasound_config.scan_without_sources << 7) | (ultrasound_config.uc_bus_status << 5) | (ultrasound_config.ft_bus_status << 1));
}
