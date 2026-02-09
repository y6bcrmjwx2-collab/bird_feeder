#pragma once
#include <stdint.h>
#include <stdbool.h>
#include "freertos/FreeRTOS.h"
#include "freertos/task.h"
#include "freertos/queue.h"
#include "freertos/semphr.h"
#include "esp_err.h"

#ifdef __cplusplus
extern "C" {
#endif

// ==================== Data Structure Definitions ====================
typedef struct {
    uint32_t time_ms;          // Timestamp (milliseconds)
    float weight_g;            // Weight (grams)
    float delta_g;             // Difference from previous measurement (grams)
    uint8_t quality;           // Measurement quality flag (0-100)
} weight_sample_t;

typedef struct {
    uint32_t session_id;       // Session ID
    uint32_t start_time_ms;    // Start time
    uint32_t end_time_ms;      // End time
    float initial_weight_g;    // Initial weight
    float final_weight_g;      // Final weight
    float consumption_g;       // Consumption amount
    weight_sample_t samples[40]; // Up to 40 samples (5s interval × 200s)
    uint8_t sample_count;      // Actual sample count
    uint8_t bird_detected;     // Bird detected (reserved)
    uint32_t reserved;         // Reserved field
} eating_session_t;

// Event types
typedef enum {
    EVENT_NONE = 0,
    EVENT_TRIGGER_DETECTED,    // Trigger detected
    EVENT_BIRD_ARRIVED,        // Bird arrival confirmed
    EVENT_MEASURE_REQUEST,     // Measurement request
    EVENT_BIRD_LEFT,           // Bird left
    EVENT_STORAGE_REQUEST,     // Storage request
    EVENT_ERROR_TRIGGER,       // False trigger
} weight_event_type_t;

// Event structure
typedef struct {
    weight_event_type_t type;
    uint32_t timestamp_ms;
    float weight_g;            // Related weight
    uint32_t session_id;       // Related session ID
    void* extra_data;          // Extra data
} weight_event_t;

// ==================== System State ====================
typedef enum {
    SYSTEM_IDLE,               // System idle (waiting for trigger)
    SYSTEM_VALIDATING,         // Validating trigger
    SYSTEM_MEASURING,          // Measurement in progress
    SYSTEM_STORING,            // Data storage in progress
    SYSTEM_ERROR               // System error
} system_state_t;

// ==================== Calibration Data Structure ====================
typedef struct {
    float calibration_factor;   // Calibration factor
    float tare_value;          // Tare value (empty load ADC value)
    float adc_ref_weight_g;    // Reference weight
    uint32_t adc_ref_value;    // Reference ADC value
    bool is_calibrated;        // Whether calibrated
    uint32_t calibration_time; // Calibration time
} calibration_data_t;

// ==================== Initialization Functions ====================
/**
 * @brief Initialize weight sensor system
 * @return ESP_OK on success, other error code on failure
 */
esp_err_t weight_sensor_init(void);

/**
 * @brief Start weight sensor system
 * @return ESP_OK on success, other error code on failure
 */
esp_err_t weight_sensor_start(void);

/**
 * @brief Stop weight sensor system
 */
void weight_sensor_stop(void);

/**
 * @brief Get current system state
 */
system_state_t weight_sensor_get_state(void);

/**
 * @brief Get latest eating session records
 * @param session Output parameter, stores session information
 * @param count Number of records to request, maximum 10 returned
 * @return Actual number of records returned
 */
uint8_t weight_sensor_get_sessions(eating_session_t *sessions, uint8_t count);

/**
 * @brief Perform sensor calibration
 * @param known_weight_g Known weight (grams)
 * @return ESP_OK on success
 */
esp_err_t weight_sensor_calibrate(float known_weight_g);

/**
 * @brief Set tare (zero)
 */
esp_err_t weight_sensor_tare(void);

/**
 * @brief Enter low-power mode
 */
void weight_sensor_enter_sleep(void);

// ==================== Callback Function Type Definitions ====================
typedef void (*bird_arrived_cb_t)(uint32_t session_id, float initial_weight);
typedef void (*bird_left_cb_t)(uint32_t session_id, float consumption);
typedef void (*measurement_cb_t)(uint32_t session_id, const weight_sample_t *sample);
typedef void (*error_cb_t)(const char *error_msg);

/**
 * @brief Set callback functions
 */
void weight_sensor_set_callbacks(
    bird_arrived_cb_t arrived_cb,
    bird_left_cb_t left_cb,
    measurement_cb_t measure_cb,
    error_cb_t error_cb
);

#ifdef __cplusplus
}
#endif
