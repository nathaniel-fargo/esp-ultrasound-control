#include "esp_littlefs.h"
#include "esp_err.h"

esp_err_t init_filesystem(void) {
    esp_vfs_littlefs_conf_t conf = {
        .base_path = "/littlefs",           // Mount point
        .partition_label = "storage",       // Must match partition label from CSV
        .format_if_mount_failed = false     // Prevent formatting if can't mount
    };

    esp_err_t ret = esp_vfs_littlefs_register(&conf);
    if (ret != ESP_OK) {
        printf("Error mounting LittleFS (%s)\n", esp_err_to_name(ret));
        return ret;
    }

    printf("LittleFS mounted at /littlefs\n");
    return ESP_OK;
}

esp_err_t print_bitstream(void) {
    FILE *f = fopen("/littlefs/B_Bus_Test.bin", "rb");
    if (f == NULL) {
        printf("Failed to open file for reading\n");
        return ESP_FAIL;
    }
    
    fseek(f, 0, SEEK_END);
    long fsize = ftell(f) > 100 ? 100 : ftell(f);
    fseek(f, 0, SEEK_SET);

    uint8_t *buffer = malloc(fsize);
    if (buffer == NULL) {
        printf("Failed to allocate memory\n");
        fclose(f);
        return ESP_FAIL;
    }

    fread(buffer, 1, fsize, f);
    fclose(f);

    for (int i = 0; i < 100; i++) {
        printf("%02X ", buffer[i]);
        if (i % 16 == 15) {
            printf("\n    ");
        }
    }
    printf("\n");


    free(buffer);
    return ESP_OK;
}