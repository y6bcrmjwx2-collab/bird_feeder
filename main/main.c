#include <stdio.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "esp_log.h"
#include "esp_system.h"
#include "esp_chip_info.h"
#include "nvs_flash.h"
#include "bird_feeder_config.h"
#include "weight_sensor.h"

static const char *TAG = "Main";

// Callback function definitions
static void on_bird_arrived(uint32_t session_id, float initial_weight) {
    ESP_LOGI(TAG, "Bird arrived! Session ID: %u, Initial weight: %.2fg", session_id, initial_weight);
}

static void on_bird_left(uint32_t session_id, float consumption) {
    ESP_LOGI(TAG, "Bird left! Session ID: %u, Food consumed: %.2fg", session_id, consumption);
}

static void on_measurement(uint32_t session_id, const weight_sample_t *sample) {
    ESP_LOGD(TAG, "Measurement - Session ID: %u, Weight: %.2fg, Change: %.2fg", 
             session_id, sample->weight_g, sample->delta_g);
}

static void on_error(const char *error_msg) {
    ESP_LOGE(TAG, "System error: %s", error_msg);
}

void app_main(void) {
    ESP_LOGI(TAG, "Bird feeder system starting");
    
    // Print chip information
    esp_chip_info_t chip_info;
    esp_chip_info(&chip_info);
    ESP_LOGI(TAG, "ESP32-S3 Chip Revision: %d", chip_info.revision);
    ESP_LOGI(TAG, "%dMB %s Flash", spi_flash_get_chip_size() / (1024 * 1024),
             (chip_info.features & CHIP_FEATURE_EMB_FLASH) ? "Embedded" : "External");
    
    // Initialize NVS storage
    esp_err_t ret = nvs_flash_init();
    if (ret == ESP_ERR_NVS_NO_FREE_PAGES || ret == ESP_ERR_NVS_NEW_VERSION_FOUND) {
        ESP_ERROR_CHECK(nvs_flash_erase());
        ret = nvs_flash_init();
    }
    ESP_ERROR_CHECK(ret);
    
    // Set callback functions
    weight_sensor_set_callbacks(
        on_bird_arrived,
        on_bird_left,
        on_measurement,
        on_error
    );
    
    // Initialize weight sensor system
    ESP_ERROR_CHECK(weight_sensor_init());
    
    // Start system
    ESP_ERROR_CHECK(weight_sensor_start());
    
    ESP_LOGI(TAG, "System initialization complete, waiting for birds...");
    
    // Main loop - mainly for system monitoring
    while (1) {
        // Check system state
        system_state_t state = weight_sensor_get_state();
        
        static system_state_t last_state = SYSTEM_IDLE;
        if (state != last_state) {
            const char *state_names[] = {
                "Idle", "Validating", "Measuring", "Storing", "Error"
            };
            if (state < 5) {
                ESP_LOGI(TAG, "System state changed: %s -> %s", 
                         state_names[last_state], state_names[state]);
            }
            last_state = state;
        }
        
        // Print status every 30 seconds
        static uint32_t last_print_time = 0;
        uint32_t now = get_timestamp_ms();
        if (now - last_print_time > 30000) {
            const char *state_names[] = {
                "Idle", "Validating", "Measuring", "Storing", "Error"
            };
            if (state < 5) {
                ESP_LOGI(TAG, "System running normal, current state: %s", state_names[state]);
            }
            last_print_time = now;
            
            // Display number of stored sessions (debug)
            eating_session_t sessions[5];
            uint8_t count = weight_sensor_get_sessions(sessions, 5);
            if (count > 0) {
                ESP_LOGI(TAG, "Stored %d eating sessions", count);
            }
        }
        
        // Brief delay to yield CPU
        vTaskDelay(pdMS_TO_TICKS(1000));
    }
}
