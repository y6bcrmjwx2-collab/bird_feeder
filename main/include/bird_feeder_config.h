#pragma once

// ==================== Hardware Pin Configuration ====================
// ESP32-S3 pin configuration (adjust according to your actual wiring)
#define WEIGHT_SENSOR_ADC_CHANNEL   ADC_CHANNEL_6  // GPIO34
#define WEIGHT_TRIGGER_GPIO         GPIO_NUM_35    // Interrupt trigger pin
#define WEIGHT_SENSOR_POWER_GPIO    GPIO_NUM_36    // Sensor power control (optional)

// ==================== Measurement Parameter Configuration ====================
#define WEIGHT_MIN_THRESHOLD_G      35.0f          // Minimum trigger threshold (grams)
#define WEIGHT_MAX_THRESHOLD_G      55.0f          // Maximum trigger threshold (grams)
#define MEASUREMENT_INTERVAL_MS     5000           // Measurement interval 5 seconds
#define DEBOUNCE_TIME_MS            50             // Hardware debounce time

// Anti-error detection parameters
#define ANTI_ERROR_SAMPLES          3              // Error detection sample count
#define ANTI_ERROR_INTERVAL_MS      10             // Sampling interval
#define STABILITY_THRESHOLD_G       5.0f           // Stability threshold (grams)
#define MIN_TRIGGER_DURATION_MS     100            // Minimum trigger duration

// ADC configuration
#define ADC_SAMPLE_COUNT            10             // Precise measurement sample count
#define ADC_ATTENUATION             ADC_ATTEN_DB_11
#define ADC_WIDTH                   ADC_WIDTH_BIT_12

// ==================== RTOS Configuration ====================
#define EVENT_QUEUE_SIZE            10
#define WEIGHT_TASK_STACK_SIZE      4096
#define JUDGE_TASK_STACK_SIZE       2048
#define DATA_TASK_STACK_SIZE        3072

#define JUDGE_TASK_PRIORITY         6
#define MEASURE_TASK_PRIORITY       5
#define DATA_TASK_PRIORITY          4

// ==================== Low-Power Configuration ====================
#define LIGHT_SLEEP_ENABLED         1              // Enable light sleep
#define DEEP_SLEEP_TIMEOUT_MS       (30 * 60 * 1000) // 30 minutes idle before deep sleep
#define WAKEUP_LEVEL                1              // Wakeup level (1=High)

// ==================== Storage Configuration ====================
#define MAX_EATING_SESSIONS         100            // Maximum stored eating session records
#define NVS_NAMESPACE               "bird_feeder"
