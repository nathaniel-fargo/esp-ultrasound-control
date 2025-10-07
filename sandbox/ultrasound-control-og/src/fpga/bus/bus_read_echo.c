#include <stdint.h>
#include <stddef.h>
#include <stdbool.h>
#include <stdio.h>
#include <string.h>
#include <inttypes.h>  // Add this for PRIu32 macro
#include "driver/dedic_gpio.h"
#include "driver/gpio.h"
#include "esp_log.h"
#include "ultrasound/ultrasound_config.h"
#include "fpga/bus/bus_gpio.h"
#include "fpga/bus/bus_write_bf_config.h"
#include "fpga/bus/bus_utils.h"
#include "fpga/bus/bus_cmd.h"
#include "fpga/bus/bus_queue.h"
#include "esp_err.h"
#include "fpga/bus/bus_read_echo.h"
#include "wifi/wifi_config.h"
#include <stdatomic.h>  // Add this for atomic operations

static const char *TAG = "ECHO_READ";

// ---------------------------------------------------------------------------
// 1. Definitions
// ---------------------------------------------------------------------------

#ifndef MIN
#define MIN(a,b) ((a) < (b) ? (a) : (b))
#endif

// Test pattern configuration
#define TEST_SAMPLES_PER_SCANLINE 512
#define TEST_SCANLINES_PER_IMAGE 64
#define TEST_RAMP_MAX_VALUE 0x7FFF  // Maximum 15-bit value

// Calculate total image size
#define BYTES_PER_SAMPLE 2
#define BYTES_PER_SCANLINE (TEST_SAMPLES_PER_SCANLINE * BYTES_PER_SAMPLE)
#define BYTES_PER_IMAGE (TEST_SCANLINES_PER_IMAGE * BYTES_PER_SCANLINE)
#define MARKER_SIZE 2  // Size of each marker in bytes

// Calculate total size including markers
#define TOTAL_MARKERS (2 + TEST_SCANLINES_PER_IMAGE)  // Start + End + Scanline markers
#define TOTAL_MARKER_BYTES (TOTAL_MARKERS * MARKER_SIZE)
#define TOTAL_IMAGE_SIZE (BYTES_PER_IMAGE + TOTAL_MARKER_BYTES)

// Ensure buffer is large enough for complete image
#define BUFFER_SIZE 1024 * 8  // Add padding for safety

// UDP packet size limits - optimize for maximum throughput
#define MAX_UDP_PAYLOAD_SIZE 1472  // Maximum IPv4 UDP payload without fragmentation
#define HEADER_SIZE 16  // 4 * sizeof(uint32_t)
#define MAX_DATA_SIZE (MAX_UDP_PAYLOAD_SIZE - HEADER_SIZE)
#define MAX_SAMPLES_PER_PACKET ((MAX_DATA_SIZE) / sizeof(uint16_t))

// Add these new optimizations at the top with other defines
#define BUFFER_ALIGNMENT 32  // Optimize for cache line size
#define OPTIMAL_PACKET_SIZE MAX_DATA_SIZE
#define ERROR_DELAY_MS pdMS_TO_TICKS(1)  // Reduce delay on error
#define MAX_CONSECUTIVE_ERRORS_LIMIT 3  // Reduce max retries for faster recovery

// Add new retry constraints
#define MAX_SEND_RETRIES        3

// Add new big-endian store helper
static inline void store_16be(uint8_t *dest, uint16_t val)
{
    dest[1] = (val >> 8) & 0xFF;
    dest[0] = (val & 0xFF);
}

// Static variables to track image state
static uint32_t s_packet_sequence = 0;
static uint32_t s_current_byte_offset = 0;
static const uint32_t s_total_image_size = TOTAL_IMAGE_SIZE;  // Use calculated total size

// Add image tracking
static uint32_t s_current_image = 0;
static uint32_t s_last_sequence = 0;

// Test pattern state
static int16_t s_current_sample = -2;
static bool s_test_mode = true;  // Set to true to use test pattern

// Add test pattern configuration
#define TEST_IMAGE_INTERVAL_MS 100  // Send a new test image every 100ms
static uint32_t s_last_test_image_time = 0;

// Pre-allocated packet buffer to avoid stack allocation in send_packet
static uint8_t s_packet_buffer[MAX_UDP_PAYLOAD_SIZE] __attribute__((aligned(32)));  // Align to cache line

// Pre-generate test patterns for both parities
static uint16_t s_test_pattern_0[TEST_SAMPLES_PER_SCANLINE];
static uint16_t s_test_pattern_1[TEST_SAMPLES_PER_SCANLINE];
static bool s_test_patterns_initialized = false;

// Add atomic operations for better thread safety
static volatile atomic_uint_fast16_t s_current_scanline = 0;
static volatile atomic_bool s_image_parity = false;
static volatile atomic_uint_fast32_t s_bytes_sent_per_image = 0;

// Add error tracking
static uint32_t s_consecutive_errors = 0;

// Add new function to reset state
static void reset_state(void) {
    s_packet_sequence = 0;
    s_current_byte_offset = 0;
    atomic_store(&s_current_scanline, 0);
    atomic_store(&s_image_parity, false);
    atomic_store(&s_bytes_sent_per_image, 0);
    s_consecutive_errors = 0;
    s_last_sequence = 0;
}

// Forward declarations
static esp_err_t send_packet(const uint8_t* data, size_t data_size);
static esp_err_t send_buffer_in_packets(const uint8_t* buffer, size_t total_bytes);

static void initialize_test_patterns(void) {
    if (s_test_patterns_initialized) return;
    
    // Pre-compute both test patterns
    for (int i = 0; i < TEST_SAMPLES_PER_SCANLINE; i++) {
        s_test_pattern_0[i] = i;
        s_test_pattern_1[i] = TEST_SAMPLES_PER_SCANLINE - 1 - i;
    }
    s_test_patterns_initialized = true;
}

static uint16_t get_next_test_sample(void) {
    if (!s_test_patterns_initialized) {
        initialize_test_patterns();
    }

    // Fast path for normal samples (most common case)
    if (s_current_sample >= 0 && s_current_sample < TEST_SAMPLES_PER_SCANLINE) {
        uint16_t sample = atomic_load(&s_image_parity) ? 
                s_test_pattern_1[s_current_sample] : 
                s_test_pattern_0[s_current_sample];
        s_current_sample++;
        if (s_current_sample >= TEST_SAMPLES_PER_SCANLINE) {
            s_current_sample = -1;  // Will trigger scanline end next time
        }
        return sample;
    }
    
    // Handle special markers (less common cases)
    else if (s_current_sample == -2) {
        // Start of new image - reset sequence numbers
        s_packet_sequence = 0;
        s_current_byte_offset = 0;
        s_current_sample = -1;
        return IMAGE_START_MARKER + 0xAA;  // 0x20XX
    } else if (s_current_sample == -1) {
        uint16_t current_scanline = atomic_load(&s_current_scanline);
        
        // Add strict bounds checking
        if (current_scanline >= TEST_SCANLINES_PER_IMAGE) {
            // End of image - reset state for next image
            atomic_store(&s_current_scanline, 0);
            s_current_sample = -2;  // Will start new image next time
            atomic_store(&s_image_parity, !atomic_load(&s_image_parity));
            atomic_store(&s_bytes_sent_per_image, 0);
            s_current_image++;  // Increment image counter
            return IMAGE_END_MARKER;  // 0x22XX
        } else {
            s_current_sample = 0;
            atomic_fetch_add(&s_current_scanline, 1);
            return SCANLINE_START_MARKER;  // 0x21XX
        }
    }
    
    // Recovery path for corrupted state
    ESP_LOGE(TAG, "Invalid sample state detected, resetting");
    s_current_sample = -2;
    atomic_store(&s_current_scanline, 0);
    atomic_store(&s_image_parity, false);
    atomic_store(&s_bytes_sent_per_image, 0);
    s_packet_sequence = 0;  // Reset sequence number
    s_current_byte_offset = 0;  // Reset byte offset
    return 0x2300;  // 0x23XX
}

// read 8 bits out
uint8_t read_data_bus() {
    uint8_t value = 0;
    for (int i = 0; i < 8; i++) {
        int bit_val = gpio_get_level(data_pins[i]);
        value |= (bit_val << i);
    }
    return value;
}

// Optimize read_16bit_data for speed
static inline uint16_t read_16bit_data(/*dedic_gpio_bundle_handle_t data_bundle, uint8_t data_in_mask*/) {
    if (s_test_mode) {
        return get_next_test_sample();
    }
    
    uint16_t data = 0;
    uint16_t timeout_count = 0;
    // read data until we get good data
    while ((data < 0x2000 || data >= 0x2500) && ((data & 0x8000) != 0x8000)) {
        if (timeout_count > 1000) {
            ESP_LOGE(TAG, "Timeout reading data");
            return 0x0000;
        }
        timeout_count++;
        // Combine operations to reduce function calls
        gpio_set_level(FPGA_CLK, 0);
        // data = (dedic_gpio_bundle_read_in(data_bundle) & data_in_mask) << 8;
        data = read_data_bus() << 8;
        gpio_set_level(FPGA_CLK, 1);
        bus_precise_delay_cycles(5); 
    }
    gpio_set_level(FPGA_CLK, 0);
    // data |= (dedic_gpio_bundle_read_in(data_bundle) & data_in_mask);
    data |= read_data_bus();
    gpio_set_level(FPGA_CLK, 1);

    // print the data in hex format

    return data;
}

/**
 * @brief  Attempts to send a pre-built packet up to MAX_SEND_RETRIES times.
 */
static esp_err_t send_packet_with_retries(const uint8_t *packet_data, size_t packet_size)
{
    esp_err_t err = ESP_FAIL;

    for (int attempt = 0; attempt < MAX_SEND_RETRIES; attempt++) {
        err = wifi_send_echo_data(packet_data, packet_size);
        if (err == ESP_OK) {
            return ESP_OK;
        }
        vTaskDelay(pdMS_TO_TICKS(ERROR_DELAY_MS));
    }

    return err;
}

// Add packet header structure
typedef struct {
    uint32_t sequence;      // Packet sequence number
    uint32_t offset;        // Byte offset in current image
    uint32_t total_size;    // Total size of current image
    uint32_t image_number;  // Current image number
} packet_header_t;

// Update send_packet implementation
static esp_err_t send_packet(const uint8_t *data, size_t data_size)
{
    if (!data || data_size == 0 || data_size > MAX_DATA_SIZE) {
        return ESP_ERR_INVALID_ARG;
    }

    // Build packet header
    packet_header_t header = {
        .sequence = s_packet_sequence++,
        .offset = s_current_byte_offset,
        .total_size = s_total_image_size,
        .image_number = s_current_image
    };

    // Copy header and data into packet buffer
    memcpy(s_packet_buffer, &header, sizeof(header));
    memcpy(s_packet_buffer + sizeof(header), data, data_size);

    // Update byte offset for next packet
    s_current_byte_offset += data_size;

    // Send packet with retries
    esp_err_t err = send_packet_with_retries(s_packet_buffer, data_size + sizeof(header));
    
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to send packet seq=%lu offset=%lu size=%zu", 
                 header.sequence, header.offset, data_size);
        s_consecutive_errors++;
        if (s_consecutive_errors > MAX_CONSECUTIVE_ERRORS_LIMIT) {
            ESP_LOGE(TAG, "Too many consecutive errors (%lu), resetting state", s_consecutive_errors);
            reset_state();
        }
    } else {
        s_consecutive_errors = 0;
    }

    return err;
}

// Optimize send_buffer_in_packets
static esp_err_t send_buffer_in_packets(const uint8_t* buffer, size_t total_bytes) {
    if (!buffer || total_bytes == 0) {
        return ESP_ERR_INVALID_ARG;
    }
    
    size_t bytes_sent = 0;
    esp_err_t last_error = ESP_OK;
    
    while (bytes_sent < total_bytes) {
        size_t remaining = total_bytes - bytes_sent;
        size_t packet_size = MIN(remaining, MAX_DATA_SIZE);  // Use MAX_DATA_SIZE instead of MAX_UDP_PAYLOAD_SIZE
        
        last_error = send_packet(buffer + bytes_sent, packet_size);
        
        if (last_error != ESP_OK) {
            s_consecutive_errors++;
            ESP_LOGE(TAG, "Send error %d, consecutive errors: %lu", last_error, s_consecutive_errors);
            
            if (s_consecutive_errors >= MAX_CONSECUTIVE_ERRORS_LIMIT) {
                // Reset all state variables
                reset_state();
                
                ESP_LOGW(TAG, "Too many consecutive errors, resetting all state");
                return ESP_ERR_NO_MEM;
            }
            
            return last_error;
        }
        
        s_consecutive_errors = 0;
        bytes_sent += packet_size;
    }
    
    return ESP_OK;
}

// Update bus_read_echo_data with improved error handling and documentation
esp_err_t bus_read_echo_data(
    /*dedic_gpio_bundle_handle_t data_bundle,
    uint8_t data_in_mask,*/
    uint8_t *buffer,
    size_t max_length,
    size_t *bytes_read  // Now optional
)
{
    
    if (!buffer || max_length < 2) {
        ESP_LOGE(TAG, "Invalid arguments: buffer=%p, max_length=%zu", buffer, max_length);
        return ESP_ERR_INVALID_ARG;
    }

    size_t bytes_read_local = 0;
    uint16_t timeout_count = 0;
    const uint16_t TIMEOUT_THRESHOLD = 4096;  // Increased from 2048

    while (bytes_read_local < max_length) {
        if (!s_test_mode && (gpio_get_level(FPGA_SEN) == 1)) {
            if (++timeout_count > TIMEOUT_THRESHOLD) {
                ESP_LOGW(TAG, "Timeout reached with bytes_read_local=%zu", bytes_read_local);
                if (bytes_read_local > 0) {
                    if (bytes_read) {
                        *bytes_read = bytes_read_local;
                    }
                    return send_buffer_in_packets(buffer, bytes_read_local);
                }
                return ESP_ERR_TIMEOUT;
            }

            // toggle clock
            gpio_set_level(FPGA_CLK, 1);
            bus_precise_delay_cycles(5);
            gpio_set_level(FPGA_CLK, 0);
            bus_precise_delay_cycles(5);

            taskYIELD();
            
            continue;
        }

        uint16_t data = read_16bit_data();
        ESP_LOGD(TAG, "Read data: 0x%04x", data);
        
        if ((data & 0xFF00) == IMAGE_START_MARKER) {
            reset_state();
            s_current_image++;
            // ESP_LOGI(TAG, "Starting new image #%lu", s_current_image);
            store_16be(&buffer[bytes_read_local], data);
            bytes_read_local += 2;
            atomic_fetch_add(&s_bytes_sent_per_image, 2);
        }
        else if ((data & 0xFF00) == SCANLINE_START_MARKER) {
            // ESP_LOGD(TAG, "Got scanline start marker 0x%04x", data);
            store_16be(&buffer[bytes_read_local], data);
            bytes_read_local += 2;
            atomic_fetch_add(&s_bytes_sent_per_image, 2);
        }
        else if ((data & 0xFF00) == IMAGE_END_MARKER) {
            // ESP_LOGI(TAG, "Got image end marker 0x%04x", data);
            store_16be(&buffer[bytes_read_local], data);
            bytes_read_local += 2;
            atomic_fetch_add(&s_bytes_sent_per_image, 2);
            // ESP_LOGI(TAG, "Image #%lu complete, sent %lu bytes", 
            //  s_current_image, s_current_byte_offset);
            break;
        }
        else {
            store_16be(&buffer[bytes_read_local], data);
            bytes_read_local += 2;
            atomic_fetch_add(&s_bytes_sent_per_image, 2);
        }

        timeout_count = 0;
    }

    if (bytes_read) {
        *bytes_read = bytes_read_local;
    }
    
    return send_buffer_in_packets(buffer, bytes_read_local);
}

// Update bus_read_echo_data_task to handle test mode properly
void bus_read_echo_data_task(void *pvParameters) {
    ESP_LOGI(TAG, "Starting echo data transmission task");
    
    // Allocate buffer for reading data - make it large enough for a complete image
    uint8_t *buffer = heap_caps_malloc(BUFFER_SIZE, MALLOC_CAP_DMA);
    if (!buffer) {
        ESP_LOGE(TAG, "Failed to allocate buffer for echo data");
        vTaskDelete(NULL);
        return;
    }
    
    esp_err_t ret;
    
    // Initialize test patterns if in test mode
    if (s_test_mode) {
        initialize_test_patterns();
        ESP_LOGI(TAG, "Test patterns initialized");
    }
    
    while (1) {
        // Read from FPGA and send data
        ret = bus_read_echo_data(buffer, BUFFER_SIZE, NULL);
        if (ret != ESP_OK) {
            ESP_LOGW(TAG, "Error reading/sending echo data: %s", esp_err_to_name(ret));
            vTaskDelay(pdMS_TO_TICKS(10));  // Short delay on error
            continue;
        }
        
        // Small delay to prevent overwhelming the system
        vTaskDelay(1);
    }
    
    // Cleanup (should never reach here)
    heap_caps_free(buffer);
    vTaskDelete(NULL);
} 