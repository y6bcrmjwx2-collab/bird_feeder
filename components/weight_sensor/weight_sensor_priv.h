#pragma once
#include "weight_sensor.h"
#include "driver/gpio.h"
#include "driver/adc.h"
#include "esp_adc_cal.h"
#include "esp_timer.h"
#include "esp_sleep.h"
#include "nvs_flash.h"
#include "nvs.h"

// ==================== Internal Data Structures ====================
typedef struct {
    // Task handles
    TaskHandle_t judge_task_handle;
    TaskHandle_t measure_task_handle;
    TaskHandle_t data_task_handle;
    
    // RTOS objects
    QueueHandle_t event_queue;      // Event queue
    QueueHandle_t data_queue;       // Data queue
    SemaphoreHandle_t adc_mutex;    // ADC mutex
    SemaphoreHandle_t nvs_mutex;    // NVS mutex
    SemaphoreHandle_t session_sem;  // Session semaphore
    
    // Hardware related
    adc_channel_t adc_channel;
    gpio_num_t trigger_gpio;
    gpio_num_t power_gpio;
    esp_adc_cal_characteristics_t *adc_chars;
    esp_timer_handle_t measure_timer;
    
    // System state
    system_state_t current_state;
    uint32_t last_activity_time;
    uint32_t session_counter;
    
    // Current session
    eating_session_t current_session;
    bool session_active;
    
    // Calibration data
    calibration_data_t calibration;
    
    // Callback functions
    bird_arrived_cb_t arrived_cb;
    bird_left_cb_t left_cb;
    measurement_cb_t measure_cb;
    error_cb_t error_cb;
    
    // Configuration parameters
    float min_threshold_g;
    float max_threshold_g;
    uint32_t measure_interval_ms;
    
} weight_system_t;

// ==================== Internal Function Declarations ====================
// Task functions
void weight_judge_task(void *pvParameters);
void weight_measure_task(void *pvParameters);
void weight_data_task(void *pvParameters);

// Interrupt handler
static void IRAM_ATTR gpio_isr_handler(void *arg);

// Measurement functions
float weight_measure_precise(void);
float IRAM_ATTR weight_measure_quick(void);
esp_err_t weight_perform_measurement(weight_sample_t *sample);

// Anti-error detection logic
bool weight_validate_trigger(void);

// Session management
void weight_start_session(float initial_weight);
void weight_stop_session(void);
void weight_add_sample(const weight_sample_t *sample);

// Storage management
esp_err_t weight_storage_init(void);
esp_err_t weight_save_session(const eating_session_t *session);
esp_err_t weight_load_sessions(eating_session_t *sessions, uint8_t max_count, uint8_t *actual_count);

// Low-power management
void weight_enter_light_sleep(void);
void weight_check_sleep_conditions(void);

// Utility functions
uint32_t get_timestamp_ms(void);
