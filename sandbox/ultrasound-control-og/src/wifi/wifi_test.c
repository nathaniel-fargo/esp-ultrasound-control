#include <string.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "wifi/wifi_config.h"
#include "esp_wifi.h"
#include "lwip/sockets.h"
#include "lwip/err.h"
#include "lwip/sys.h"
#include "esp_timer.h"
#include "rom/ets_sys.h"
#include "esp_event.h"
#include "esp_netif.h"
#include "util/initialize.h"

static const char *TAG = "WIFI_TEST";

// Packet header structure
typedef struct {
    uint32_t sequence;      // Sequence number
    uint32_t total_size;    // Size of complete transfer (for multi-packet data)
    uint32_t offset;        // Offset in total data
    uint32_t data_size;     // Size of data in this packet
} packet_header_t;

#define HEADER_SIZE sizeof(packet_header_t)
#define MAX_PACKET_SIZE 1436  // Optimal UDP packet size (MTU - headers)
#define DATA_SIZE (MAX_PACKET_SIZE - HEADER_SIZE)
#define NUM_BUFFERS 32
#define REPORT_INTERVAL_MS 1000
#define TEST_SIZE (512 * 1024)  // 512KB test size (max image size)
#define MAX_CONSECUTIVE_ERRORS 100    // Maximum errors before backing off
#define ERROR_BACKOFF_TIME 1          // Ticks to wait after error threshold
#define MAX_RETRIES_PER_PACKET 4      // Try up to 4 times total (1 initial + 3 retries)
#define RETRY_DELAY_MS 1              // Short delay between retries
#define TRANSFER_PACKET_COUNT 375      // Number of packets for 512KB (reduced from 1500)

// Recovery protocol matching Python side
#define RECOVERY_MAGIC 0xABCD1234
#define RECOVERY_HEADER_SIZE 12  // 3 uint32: magic, start_seq, end_seq
#define MAX_RECOVERY_QUEUE 32    // Maximum number of recovery requests to queue

typedef struct {
    uint32_t start_seq;
    uint32_t end_seq;
} recovery_request_t;

typedef struct {
    recovery_request_t requests[MAX_RECOVERY_QUEUE];
    int head;
    int tail;
    int count;
} recovery_queue_t;

static recovery_queue_t recovery_queue = {
    .head = 0,
    .tail = 0,
    .count = 0
};

static void queue_recovery_request(uint32_t start_seq, uint32_t end_seq) {
    if (recovery_queue.count >= MAX_RECOVERY_QUEUE) {
        ESP_LOGW(TAG, "Recovery queue full, dropping request for %lu-%lu", 
                 start_seq, end_seq);
        return;
    }
    
    recovery_queue.requests[recovery_queue.tail].start_seq = start_seq;
    recovery_queue.requests[recovery_queue.tail].end_seq = end_seq;
    recovery_queue.tail = (recovery_queue.tail + 1) % MAX_RECOVERY_QUEUE;
    recovery_queue.count++;
}

static bool get_next_recovery_request(recovery_request_t *req) {
    if (recovery_queue.count == 0) {
        return false;
    }
    
    *req = recovery_queue.requests[recovery_queue.head];
    recovery_queue.head = (recovery_queue.head + 1) % MAX_RECOVERY_QUEUE;
    recovery_queue.count--;
    return true;
}

// Task to handle recovery requests
void recovery_task(void *pvParameters) {
    int sock = socket(AF_INET, SOCK_DGRAM, IPPROTO_IP);
    if (sock < 0) {
        ESP_LOGE(TAG, "Unable to create recovery socket: errno %d", errno);
        vTaskDelete(NULL);
        return;
    }
    
    // Bind to same port as main socket
    struct sockaddr_in bind_addr = {
        .sin_family = AF_INET,
        .sin_port = htons(SERVER_PORT),
        .sin_addr.s_addr = htonl(INADDR_ANY)
    };
    
    if (bind(sock, (struct sockaddr *)&bind_addr, sizeof(bind_addr)) < 0) {
        ESP_LOGE(TAG, "Socket unable to bind: errno %d", errno);
        goto CLEAN_UP;
    }
    
    uint8_t rx_buffer[RECOVERY_HEADER_SIZE];
    struct sockaddr_in source_addr;
    socklen_t socklen = sizeof(source_addr);
    
    while (1) {
        int len = recvfrom(sock, rx_buffer, sizeof(rx_buffer), 0,
                          (struct sockaddr *)&source_addr, &socklen);
        
        if (len == RECOVERY_HEADER_SIZE) {
            uint32_t magic, start_seq, end_seq;
            memcpy(&magic, rx_buffer, 4);
            memcpy(&start_seq, rx_buffer + 4, 4);
            memcpy(&end_seq, rx_buffer + 8, 4);
            
            if (magic == RECOVERY_MAGIC) {
                ESP_LOGI(TAG, "Recovery request for packets %lu-%lu", 
                        start_seq, end_seq);
                queue_recovery_request(start_seq, end_seq);
            }
        }
    }

CLEAN_UP:
    close(sock);
    vTaskDelete(NULL);
}

// Test task that sends data continuously
void wifi_test_task(void *pvParameters)
{
    // Configure WiFi for maximum performance
    configure_wifi_performance();

    // Start recovery task
    xTaskCreate(recovery_task, "recovery_task", 4096, NULL, 5, NULL);

    // Allocate multiple buffers for rotation
    uint8_t *buffers[NUM_BUFFERS];
    for (int i = 0; i < NUM_BUFFERS; i++) {
        buffers[i] = heap_caps_malloc(MAX_PACKET_SIZE, MALLOC_CAP_DMA);
        if (buffers[i] == NULL) {
            ESP_LOGE(TAG, "Failed to allocate buffer %d", i);
            return;
        }
    }

    // Wait for WiFi to be ready
    vTaskDelay(pdMS_TO_TICKS(5000));

    uint32_t bytes_sent = 0;
    uint32_t last_report_time = xTaskGetTickCount();
    uint32_t send_count = 0;
    uint32_t error_count = 0;
    uint32_t sequence = 0;
    uint32_t retry_count = 0;
    uint32_t consecutive_errors = 0;
    uint32_t dropped_packets = 0;
    int current_buffer = 0;

    // Check WiFi mode
    wifi_mode_t mode;
    ESP_ERROR_CHECK(esp_wifi_get_mode(&mode));
    ESP_LOGI(TAG, "WiFi mode: %s", 
             mode == WIFI_MODE_AP ? "AP" : 
             mode == WIFI_MODE_STA ? "STA" : 
             mode == WIFI_MODE_APSTA ? "AP+STA" : "unknown");

    ESP_LOGI(TAG, "Starting bandwidth test with %d byte packets (data: %d bytes)...", 
             MAX_PACKET_SIZE, DATA_SIZE);

    while (1) {
        static uint32_t current_attempt = 0;
        recovery_request_t recovery_req;
        
        // Check for recovery requests first
        if (get_next_recovery_request(&recovery_req)) {
            // Process recovery request
            for (uint32_t seq = recovery_req.start_seq; 
                 seq <= recovery_req.end_seq; seq++) {
                
                packet_header_t *header = (packet_header_t*)buffers[current_buffer];
                header->sequence = seq;
                header->total_size = TEST_SIZE;
                header->offset = (seq * DATA_SIZE) % TEST_SIZE;
                header->data_size = DATA_SIZE;
                
                // Fill data portion
                uint8_t *data = buffers[current_buffer] + HEADER_SIZE;
                for (int i = 0; i < DATA_SIZE; i++) {
                    data[i] = (header->offset + i) & 0xFF;
                }
                
                // Send recovery packet with extra retries
                bool sent = false;
                for (int retry = 0; retry < MAX_RETRIES_PER_PACKET * 2 && !sent; retry++) {
                    esp_err_t err = wifi_send_echo_data((const uint8_t*)buffers[current_buffer], MAX_PACKET_SIZE);
                    if (err == ESP_OK) {
                        sent = true;
                        retry_count++;
                    } else {
                        vTaskDelay(pdMS_TO_TICKS(RETRY_DELAY_MS * 2));  // Longer delay for recovery
                    }
                }
                
                current_buffer = (current_buffer + 1) % NUM_BUFFERS;
            }
            continue;  // Process next recovery request if available
        }
        
        // Normal packet sending logic continues...
        // Prepare packet header
        packet_header_t *header = (packet_header_t*)buffers[current_buffer];
        
        // Calculate offset first
        uint32_t current_offset = (bytes_sent + send_count * DATA_SIZE) % TEST_SIZE;
        
        // Reset sequence when starting a new image
        if (current_offset == 0) {
            sequence = 0;
            ESP_LOGI(TAG, "Starting new image, resetting sequence number");
        }
        
        header->sequence = sequence;
        header->total_size = TEST_SIZE;
        header->offset = current_offset;
        header->data_size = DATA_SIZE;

        // Fill data portion with test pattern
        uint8_t *data = buffers[current_buffer] + HEADER_SIZE;
        for (int i = 0; i < DATA_SIZE; i++) {
            data[i] = (header->offset + i) & 0xFF;
        }

        // Try to send with retries
        esp_err_t err;
        bool sent = false;
        for (int retry = 0; retry < MAX_RETRIES_PER_PACKET && !sent; retry++) {
            err = wifi_send_echo_data((const uint8_t*)buffers[current_buffer], MAX_PACKET_SIZE);
            if (err == ESP_OK) {
                sent = true;
                if (retry > 0) {
                    retry_count++;
                }
            } else {
                if (err == ESP_ERR_NO_MEM) {
                    vTaskDelay(pdMS_TO_TICKS(RETRY_DELAY_MS));  // Short backoff
                } else {
                    error_count++;
                }
                current_attempt++;
            }
        }
        
        current_buffer = (current_buffer + 1) % NUM_BUFFERS;
        
        if (sent) {
            bytes_sent += DATA_SIZE;
            send_count++;
            
            if (current_attempt == 0) {
                sequence++;  // Only increment sequence on first attempt
            }
            current_attempt = 0;  // Reset attempt counter on success
            consecutive_errors = 0;
        } else {
            // Packet completely failed after all retries
            dropped_packets++;
            sequence++;  // Move on to next packet
            current_attempt = 0;
            consecutive_errors++;

            if (consecutive_errors >= MAX_CONSECUTIVE_ERRORS) {
                vTaskDelay(ERROR_BACKOFF_TIME);
                consecutive_errors = 0;
            }
        }

        uint32_t current_time = xTaskGetTickCount();
        if ((current_time - last_report_time) >= pdMS_TO_TICKS(REPORT_INTERVAL_MS)) {
            float mbps = (bytes_sent * 8.0f) / (1000000.0f);
            float retry_rate = (retry_count * 100.0f) / (send_count + error_count);
            float drop_rate = (dropped_packets * 100.0f) / (sequence);
            
            ESP_LOGI(TAG, "Speed: %.2f Mbps | Packets: %lu | Drops: %.2f%% | Retries: %.2f%%", 
                    mbps, (unsigned long)send_count, drop_rate, retry_rate);
            
            bytes_sent = 0;
            send_count = 0;
            error_count = 0;
            retry_count = 0;
            dropped_packets = 0;
            last_report_time = current_time;
        }
    }
}

esp_err_t start_wifi_test(void) {
    esp_err_t ret;

    // Do minimal initialization
    ret = initialize_minimal();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Minimal initialization failed: %s", esp_err_to_name(ret));
        return ret;
    }

    // Initialize WiFi in AP mode
    ret = wifi_init_ap();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "WiFi AP initialization failed");
        return ret;
    }

    // Configure WiFi for maximum performance
    configure_wifi_performance();

    // Create WiFi test task
    xTaskCreatePinnedToCore(
        wifi_test_task,
        "wifi_test_task",
        4096,
        NULL,
        1,
        NULL,
        0  // Run on CPU 0
    );

    return ESP_OK;
} 