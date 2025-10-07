
#include "wifi/socket.h"
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_err.h"

static const char *TAG = "pool_test";


// Test task for static memory pool
void pool_test_task(void *pvParameters) {
    ESP_LOGI(TAG, "Starting memory pool test");
    
    // Initialize WiFi for testing (this also initializes the packet pool)
    ESP_LOGI(TAG, "Initializing WiFi for memory pool test");
    esp_err_t ret = wifi_stream_init();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "WiFi initialization failed: %s", esp_err_to_name(ret));
        vTaskDelete(NULL);
        return;
    }
    
    // Enable data transfer
    wifi_set_transfer_enabled(true);
    
    // Get multiple packets from the pool
    const int num_packets = 10;
    ultrasound_packet_t *packets[num_packets];
    
    // Get packets
    ESP_LOGI(TAG, "Getting %d packets from pool", num_packets);
    for (int i = 0; i < num_packets; i++) {
        packets[i] = get_packet_from_pool();
        if (packets[i] == NULL) {
            ESP_LOGW(TAG, "Could only get %d packets from pool", i);
            break;
        }
        
        // Fill with test data
        packets[i]->sequence = i;
        packets[i]->total_image_size = 1024;
        packets[i]->byte_offset = i * 100;
        packets[i]->data_size = 100;
        
        // Fill data buffer with pattern
        for (int j = 0; j < 50; j++) {
            packets[i]->data[j] = (uint8_t)(i + j);
        }
        
        ESP_LOGI(TAG, "Got packet %d from pool", i);
    }
    
    // Queue packets for sending (this will move them to the WiFi queue)
    ESP_LOGI(TAG, "Queueing packets for sending");
    for (int i = 0; i < num_packets; i++) {
        if (packets[i] != NULL) {
            ret = queue_data_for_sending(packets[i], sizeof(ultrasound_packet_t) + packets[i]->data_size, (i == num_packets - 1));
            if (ret != ESP_OK) {
                ESP_LOGE(TAG, "Failed to queue packet %d: %s", i, esp_err_to_name(ret));
            } else {
                ESP_LOGI(TAG, "Queued packet %d for sending", i);
            }
        }
    }
    
    // Wait a bit for packets to be processed
    vTaskDelay(pdMS_TO_TICKS(1000));
    
    // Request more packets to verify pool reuse
    ESP_LOGI(TAG, "Testing pool reuse by getting more packets");
    for (int i = 0; i < 5; i++) {
        ultrasound_packet_t *packet = get_packet_from_pool();
        if (packet == NULL) {
            ESP_LOGW(TAG, "Could not get additional packet %d", i);
        } else {
            ESP_LOGI(TAG, "Got additional packet %d from pool", i);
            
            // Fill with test data
            packet->sequence = i + 100;
            packet->total_image_size = 1024;
            packet->byte_offset = i * 100;
            packet->data_size = 100;
            
            // Queue for sending
            ret = queue_data_for_sending(packet, sizeof(ultrasound_packet_t) + packet->data_size, (i == 4));
            if (ret != ESP_OK) {
                ESP_LOGE(TAG, "Failed to queue additional packet %d: %s", i, esp_err_to_name(ret));
            } else {
                ESP_LOGI(TAG, "Queued additional packet %d for sending", i);
            }
        }
    }
    
    // Test complete
    ESP_LOGI(TAG, "Memory pool test complete");
    
    // Keep the task alive
    while (1) {
        vTaskDelay(pdMS_TO_TICKS(1000));
        ESP_LOGI(TAG, "mem background");
    }
}
