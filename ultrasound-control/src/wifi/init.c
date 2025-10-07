#include <string.h>
#include <sys/param.h>
#include <sys/socket.h>
#include <errno.h>
#include <netdb.h>
#include <arpa/inet.h>

#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/event_groups.h"
#include "esp_system.h"
#include "esp_wifi.h"
#include "esp_event.h"
#include "esp_log.h"
#include "nvs_flash.h"
#include "esp_netif.h"
#include "lwip/err.h"
#include "lwip/sys.h"
#include "lwip/inet.h"
#include "lwip/ip4_addr.h"
#include "lwip/dns.h"
#include "ping/ping_sock.h"

#include "wifi/config.h"
#include "wifi/init.h"
#include "wifi/socket.h"  // Add this include for update_udp_destination

static const char *TAG = "wifi_init";

bool wifi_initialized = false;
// Add a global variable to store the connected client's IP address in AP mode
static char connected_client_ip[16] = {0}; // Format: xxx.xxx.xxx.xxx\0

// Current WiFi mode that we're using
static wifi_mode_t current_wifi_mode = WIFI_MODE_NULL;

// Counter for STA connection failures
static int sta_connection_failures = 0;

// Event group for WiFi events
static EventGroupHandle_t s_wifi_event_group = NULL;

// Event bits for WiFi status
#define WIFI_CONNECTED_BIT BIT0
#define WIFI_FAIL_BIT      BIT1
#define AP_STARTED_BIT     BIT2
#define AP_CLIENT_CONNECTED_BIT BIT3

// Forward declarations for helper functions
static esp_err_t switch_to_ap_mode(void);

/**
 * @brief Get the WiFi event group handle for checking event bits
 * 
 * @return The event group handle, or NULL if not initialized
 */
EventGroupHandle_t get_wifi_event_group(void) {
    return s_wifi_event_group;
}

/**
 * @brief Get the current WiFi mode
 * 
 * @return The current WiFi mode
 */
wifi_mode_t get_current_wifi_mode(void) {
    return current_wifi_mode;
}

/* Event handler for Wi‑Fi & IP events.
 * This handler helps you reconnect if things get lonely (or disconnected). */
static void wifi_event_handler(void* arg, esp_event_base_t event_base,
                               int32_t event_id, void* event_data) {
    if (event_base == WIFI_EVENT) {
        switch (event_id) {
            case WIFI_EVENT_STA_START:
                ESP_LOGI(TAG, "Station started, attempting to connect to SSID: %s", STA_WIFI_SSID);
                esp_wifi_connect();
                break;
            case WIFI_EVENT_STA_CONNECTED:
                ESP_LOGI(TAG, "Successfully connected to SSID: %s", STA_WIFI_SSID);
                ESP_LOGI(TAG, "Waiting for IP address assignment...");
                // Reset connection failure counter on successful connection
                sta_connection_failures = 0;
                break;
            case WIFI_EVENT_STA_DISCONNECTED:
                if (current_wifi_mode == WIFI_MODE_STA) {
                    sta_connection_failures++;
                    ESP_LOGW(TAG, "Disconnected from SSID: %s, retrying... (attempt %d/%d)", 
                             STA_WIFI_SSID, sta_connection_failures, MAX_STA_CONNECTION_RETRIES);
                    
                    // Check if we need to switch to AP mode
                    if (sta_connection_failures >= MAX_STA_CONNECTION_RETRIES) {
                        ESP_LOGW(TAG, "Maximum STA connection attempts reached. Switching to AP mode.");
                        xEventGroupSetBits(s_wifi_event_group, WIFI_FAIL_BIT);
                        
                        // Switch to AP mode
                        switch_to_ap_mode();
                    } else {
                        // Try to reconnect
                        esp_wifi_connect();
                    }
                }
                break;
            case WIFI_EVENT_AP_START:
                ESP_LOGI(TAG, "AP started");
                xEventGroupSetBits(s_wifi_event_group, AP_STARTED_BIT);
                break;
            case WIFI_EVENT_AP_STACONNECTED: {
                // A station connected to the AP
                wifi_event_ap_staconnected_t* event = (wifi_event_ap_staconnected_t*) event_data;
                ESP_LOGI(TAG, "Station %02x:%02x:%02x:%02x:%02x:%02x joined, AID=%d", 
                         event->mac[0], event->mac[1], event->mac[2], 
                         event->mac[3], event->mac[4], event->mac[5], 
                         event->aid);
                xEventGroupSetBits(s_wifi_event_group, AP_CLIENT_CONNECTED_BIT);
                break;
            }
            case WIFI_EVENT_AP_STADISCONNECTED: {
                // A station disconnected from the AP
                wifi_event_ap_stadisconnected_t* event = (wifi_event_ap_stadisconnected_t*) event_data;
                ESP_LOGI(TAG, "Station %02x:%02x:%02x:%02x:%02x:%02x left, AID=%d",
                         event->mac[0], event->mac[1], event->mac[2], 
                         event->mac[3], event->mac[4], event->mac[5], 
                         event->aid);
                // Clear the stored IP if this was our client
                if (strlen(connected_client_ip) > 0) {
                    ESP_LOGI(TAG, "Clearing stored client IP: %s", connected_client_ip);
                    memset(connected_client_ip, 0, sizeof(connected_client_ip));
                    
                    // Update the UDP destination (will revert to default)
                    if (get_wifi_stream_status()) {
                        update_udp_destination();
                    }
                }
                xEventGroupClearBits(s_wifi_event_group, AP_CLIENT_CONNECTED_BIT);
                break;
            }
            default:
                ESP_LOGI(TAG, "Received WiFi event: %ld", event_id);
                break;
        }
    } else if (event_base == IP_EVENT) {
        if (event_id == IP_EVENT_STA_GOT_IP) {
            ip_event_got_ip_t* event = (ip_event_got_ip_t*) event_data;
            ESP_LOGI(TAG, "Got IP address: " IPSTR, IP2STR(&event->ip_info.ip));
            ESP_LOGI(TAG, "Subnet mask: " IPSTR, IP2STR(&event->ip_info.netmask));
            ESP_LOGI(TAG, "Gateway: " IPSTR, IP2STR(&event->ip_info.gw));
            ESP_LOGI(TAG, "WiFi connection established successfully!");
            
            // Clear connection failure counter on successful IP acquisition
            sta_connection_failures = 0;
            
            xEventGroupSetBits(s_wifi_event_group, WIFI_CONNECTED_BIT);
        } else if (event_id == IP_EVENT_AP_STAIPASSIGNED) {
            // A station got an IP from our AP
            ip_event_ap_staipassigned_t* event = (ip_event_ap_staipassigned_t*) event_data;
            ESP_LOGI(TAG, "Client assigned IP: " IPSTR, IP2STR(&event->ip));
            
            // Store the client's IP address for UDP communication
            snprintf(connected_client_ip, sizeof(connected_client_ip), 
                     IPSTR, IP2STR(&event->ip));
            ESP_LOGI(TAG, "Stored client IP for UDP communication: %s", connected_client_ip);
            
            // Update the UDP destination with the new client IP
            if (get_wifi_stream_status()) {
                update_udp_destination();
            }
        } else {
            ESP_LOGI(TAG, "Received IP event: %ld", event_id);
        }
    }
}

/* Initialize Wi‑Fi in Station mode. */
esp_err_t wifi_init_sta(void) {
    ESP_LOGI(TAG, "Initializing Wi-Fi in Station mode");
    esp_netif_create_default_wifi_sta();
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    esp_err_t ret = esp_wifi_init(&cfg);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to initialize Wi-Fi");
        return ret;
    }

    ret = esp_event_handler_instance_register(WIFI_EVENT,
                                                        ESP_EVENT_ANY_ID,
                                                        &wifi_event_handler,
                                                        NULL,
                                                        NULL);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to register Wi-Fi event handler");
        return ret;
    }
    ret = esp_event_handler_instance_register(IP_EVENT,
                                                        IP_EVENT_STA_GOT_IP,
                                                        &wifi_event_handler,
                                                        NULL,
                                                        NULL);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to register Wi-Fi event handler");
        return ret;
    }
    wifi_config_t wifi_config = {
        .sta = {
            .ssid = STA_WIFI_SSID,
            .password = STA_WIFI_PASS,
            .threshold.authmode = WIFI_AUTH_WPA2_PSK,
        },
    };

    ret = esp_wifi_set_mode(WIFI_MODE_STA);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to set Wi-Fi mode");
        return ret;
    }
    ret = esp_wifi_set_config(WIFI_IF_STA, &wifi_config);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to set Wi-Fi config");
        return ret;
    }
    
    // Update current mode
    current_wifi_mode = WIFI_MODE_STA;
    
    ESP_LOGI(TAG, "Wi-Fi STA initialization complete.");
    return ESP_OK;
}

/* Initialize Wi‑Fi in Access Point mode with a password.
 * Adjust parameters as needed (and remember: your ESP becomes the hotspot!). */
esp_err_t wifi_init_ap(void) {
    ESP_LOGI(TAG, "Initializing Wi‑Fi in Access Point mode");
    esp_netif_create_default_wifi_ap();
    wifi_init_config_t cfg = WIFI_INIT_CONFIG_DEFAULT();
    esp_err_t ret = esp_wifi_init(&cfg);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to initialize Wi-Fi");
        return ret;
    }

    // Register event handlers for AP mode
    ret = esp_event_handler_instance_register(WIFI_EVENT,
                                             ESP_EVENT_ANY_ID,
                                             &wifi_event_handler,
                                             NULL,
                                             NULL);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to register Wi-Fi event handler");
        return ret;
    }
    
    // Register for IP events
    ret = esp_event_handler_instance_register(IP_EVENT,
                                             IP_EVENT_AP_STAIPASSIGNED,
                                             &wifi_event_handler,
                                             NULL,
                                             NULL);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to register IP event handler");
        return ret;
    }
    
    // Configure the AP
    wifi_config_t wifi_config = {
        .ap = {
            .ssid = AP_WIFI_SSID,
            .ssid_len = strlen(AP_WIFI_SSID),
            .channel = 1,
            .max_connection = 4,
            .authmode = WIFI_AUTH_WPA_WPA2_PSK,  // Secure network: use WPA/WPA2
        },
    };

    // Set the password; ensure it's at least 8 characters.
    strcpy((char*)wifi_config.ap.password, AP_WIFI_PASS);

    ret = esp_wifi_set_mode(WIFI_MODE_AP);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to set Wi-Fi mode");
        return ret;
    }
    ret = esp_wifi_set_config(WIFI_IF_AP, &wifi_config);
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to set Wi-Fi config");
        return ret;
    }
    
    // Update current mode
    current_wifi_mode = WIFI_MODE_AP;
    
    ESP_LOGI(TAG, "Wi-Fi AP initialization complete. SSID: %s, Password: %s", 
             AP_WIFI_SSID, AP_WIFI_PASS);
    ESP_LOGI(TAG, "Connect to this network from your computer and set your IP to %s", AP_DEFAULT_IP);
    
    return ESP_OK;
}

/**
 * @brief Switch from STA mode to AP mode
 * 
 * @return ESP_OK on success, ESP_FAIL on failure
 */
static esp_err_t switch_to_ap_mode(void) {
    if (current_wifi_mode == WIFI_MODE_AP) {
        ESP_LOGI(TAG, "Already in AP mode, no need to switch");
        return ESP_OK;
    }
    
    ESP_LOGI(TAG, "Switching from STA to AP mode");
    
    // Stop WiFi first
    esp_err_t ret = esp_wifi_stop();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to stop WiFi: %s", esp_err_to_name(ret));
        return ret;
    }
    
    // Deinitialize WiFi to start fresh
    ret = esp_wifi_deinit();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to deinitialize WiFi: %s", esp_err_to_name(ret));
        return ret;
    }
    
    // Initialize AP mode
    ret = wifi_init_ap();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to initialize AP mode: %s", esp_err_to_name(ret));
        return ret;
    }
    
    // Start WiFi in AP mode
    ret = esp_wifi_start();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to start WiFi in AP mode: %s", esp_err_to_name(ret));
        return ret;
    }
    
    ESP_LOGI(TAG, "Successfully switched to AP mode");
    return ESP_OK;
}

esp_err_t wifi_init() {
    if (wifi_initialized) {
        ESP_LOGI(TAG, "WiFi already initialized");
        return ESP_OK;
    }

    // Create the event group if it doesn't exist
    if (s_wifi_event_group == NULL) {
        s_wifi_event_group = xEventGroupCreate();
        if (s_wifi_event_group == NULL) {
            ESP_LOGE(TAG, "Failed to create event group");
            return ESP_FAIL;
        }
    }

    // Reset failure counter
    sta_connection_failures = 0;

    // Initialize NVS — because your flash memory deserves a fresh start too.
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ret = nvs_flash_erase();
        if (ret != ESP_OK) {
            ESP_LOGE(TAG, "Failed to erase NVS flash");
            return ret;
        }
        ret = nvs_flash_init();
    }
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to initialize NVS flash");
        return ret;
    }

    // Initialize the underlying TCP/IP stack and event loop.
    ret = esp_netif_init();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to initialize TCP/IP stack");
        return ret;
    }
    
    // Check if the event loop already exists before creating it
    ret = esp_event_loop_create_default();
    if (ret != ESP_OK && ret != ESP_ERR_INVALID_STATE) {
        // ESP_ERR_INVALID_STATE means the event loop already exists, which is fine
        ESP_LOGE(TAG, "Failed to create event loop");
        return ret;
    }

    // Start with the configured mode (STA by default)
    int wifi_mode = WIFI_MODE_CONFIG;
    if (wifi_mode == WIFI_MODE_STA) {
        ret = wifi_init_sta();
    } else if (wifi_mode == WIFI_MODE_AP) {
        ret = wifi_init_ap();
    } else {
        ESP_LOGE(TAG, "Invalid WIFI_MODE_CONFIG value - please choose STA or AP mode.");
        return ESP_ERR_INVALID_ARG;
    }

    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to initialize WiFi in the selected mode");
        return ret;
    }

    // Start WiFi
    ret = esp_wifi_start();
    if (ret != ESP_OK) {
        ESP_LOGE(TAG, "Failed to start WiFi: %s", esp_err_to_name(ret));
        return ret;
    }
    
    ESP_LOGI(TAG, "Wi-Fi initialization complete.");

    wifi_initialized = true;

    return ret;
}

bool get_wifi_status(void) {
    return wifi_initialized;
}

// Simple function to log current WiFi status
void log_wifi_status(void) {
    if (!wifi_initialized) {
        ESP_LOGW(TAG, "WiFi not initialized");
        return;
    }
    
    // Get WiFi mode
    wifi_mode_t mode;
    if (esp_wifi_get_mode(&mode) != ESP_OK) {
        ESP_LOGE(TAG, "Failed to get WiFi mode");
        return;
    }
    
    // Log WiFi mode
    ESP_LOGI(TAG, "WiFi mode: %s", 
             mode == WIFI_MODE_STA ? "Station" : 
             mode == WIFI_MODE_AP ? "Access Point" : 
             mode == WIFI_MODE_APSTA ? "AP+STA" : "Unknown");
    
    // If in station mode, check connection status
    if (mode == WIFI_MODE_STA || mode == WIFI_MODE_APSTA) {
        wifi_ap_record_t ap_info;
        if (esp_wifi_sta_get_ap_info(&ap_info) == ESP_OK) {
            ESP_LOGI(TAG, "Connected to AP: %s, RSSI: %d", ap_info.ssid, ap_info.rssi);
        } else {
            ESP_LOGW(TAG, "Not connected to any AP");
        }
    }
    
    // Get IP info
    esp_netif_t *netif = NULL;
    if (mode == WIFI_MODE_STA) {
        netif = esp_netif_get_handle_from_ifkey("WIFI_STA_DEF");
    } else if (mode == WIFI_MODE_AP) {
        netif = esp_netif_get_handle_from_ifkey("WIFI_AP_DEF");
    }
    
    if (netif) {
        esp_netif_ip_info_t ip_info;
        if (esp_netif_get_ip_info(netif, &ip_info) == ESP_OK) {
            ESP_LOGI(TAG, "IP Address: " IPSTR, IP2STR(&ip_info.ip));
            ESP_LOGI(TAG, "Subnet Mask: " IPSTR, IP2STR(&ip_info.netmask));
            ESP_LOGI(TAG, "Gateway: " IPSTR, IP2STR(&ip_info.gw));
            
            // Check if we have a valid IP address (not 0.0.0.0)
            if (ip_info.ip.addr == 0) {
                ESP_LOGW(TAG, "No IP address assigned yet. WiFi may not be connected.");
                ESP_LOGW(TAG, "Please check your WiFi credentials and network availability.");
            }
        } else {
            ESP_LOGE(TAG, "Failed to get IP info");
        }
    } else {
        ESP_LOGE(TAG, "Failed to get netif handle");
    }
}

// Function to get the connected client's IP address in AP mode
// Returns a pointer to the IP string or NULL if no client is connected
const char* get_connected_client_ip(void) {
    if (strlen(connected_client_ip) > 0) {
        return connected_client_ip;
    }
    
    // If we're in AP mode but no client is connected yet, return NULL
    wifi_mode_t mode;
    if (esp_wifi_get_mode(&mode) == ESP_OK && mode == WIFI_MODE_AP) {
        // ESP_LOGW(TAG, "No client connected to AP yet");
    }
    
    return NULL;
}

esp_err_t wifi_wait_for_connection(void) {
    // Get current WiFi mode
    wifi_mode_t mode;
    ESP_ERROR_CHECK(esp_wifi_get_mode(&mode));
    
    // Wait for appropriate event bits based on mode
    EventBits_t bits;
    if (mode == WIFI_MODE_AP || mode == WIFI_MODE_APSTA) {
        bits = xEventGroupWaitBits(s_wifi_event_group,
                                 AP_STARTED_BIT,
                                 pdFALSE,
                                 pdFALSE,
                                 portMAX_DELAY);
        if (!(bits & AP_STARTED_BIT)) {
            ESP_LOGE(TAG, "Failed to start AP mode");
            return ESP_FAIL;
        }
    } else {
        bits = xEventGroupWaitBits(s_wifi_event_group,
                                 WIFI_CONNECTED_BIT | WIFI_FAIL_BIT,
                                 pdFALSE,
                                 pdFALSE,
                                 portMAX_DELAY);
        if (bits & WIFI_FAIL_BIT) {
            ESP_LOGE(TAG, "Failed to connect to AP");
            return ESP_FAIL;
        }
        if (!(bits & WIFI_CONNECTED_BIT)) {
            ESP_LOGE(TAG, "Unexpected WiFi state");
            return ESP_FAIL;
        }
    }
    
    return ESP_OK;
}