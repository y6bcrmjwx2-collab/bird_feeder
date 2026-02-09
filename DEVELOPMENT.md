# Bird Feeder Project - Development and Extension Guide

## Architecture Overview

```
┌─────────────────────────────────────────────────────┐
│           Main Application (main.c)                 │
│      - System initialization                        │
│      - Callback registration                        │
│      - Main monitoring loop                         │
└─────────────────────────────────────────────────────┘
                         │
        ┌────────────────┼────────────────┐
        │                │                │
        ▼                ▼                ▼
   ┌──────────┐  ┌──────────────┐  ┌──────────┐
   │  Judge   │  │  Measurement │  │  Data    │
   │  Task    │  │     Task     │  │  Task    │
   │(Pri 6)   │  │  (Pri 5)     │  │(Pri 4)   │
   └────┬─────┘  └──────┬───────┘  └─────┬────┘
        │               │                 │
        └───────────────┼─────────────────┘
                        │
        ┌───────────────┼───────────────┐
        │               │               │
        ▼               ▼               ▼
    ┌─────────┐   ┌─────────┐   ┌──────────────┐
    │ ADC     │   │ GPIO    │   │ NVS Storage  │
    │ Driver  │   │ Interrupt│   │ (Persistent) │
    └─────────┘   └─────────┘   └──────────────┘
```

## Task Responsibilities

### Judge Task (Priority 6 - Highest)
**Responsibilities:**
- Receive interrupt events from GPIO
- Validate trigger signals (anti-error detection)
- Start/stop eating sessions
- Manage system state transitions
- Make high-level decisions

**Event Processing Flow:**
```
EVENT_TRIGGER_DETECTED → weight_validate_trigger() → 
  Create EVENT_BIRD_ARRIVED → weight_start_session()
```

### Measurement Task (Priority 5)
**Responsibilities:**
- Periodic weight measurement during active sessions
- Sample collection and session tracking
- Detect when bird leaves (weight drop)
- Record measurement timestamps

**Operation:**
```
While session_active:
  weight_perform_measurement()
  weight_add_sample()
  Check for bird departure
  Wait MEASUREMENT_INTERVAL_MS
  Exit if bird leaves
```

### Data Storage Task (Priority 4 - Lowest)
**Responsibilities:**
- Persistent storage of session data to NVS
- Session indexing and retrieval
- Storage quota management
- Non-blocking I/O operations

## Extending the System

### 1. Adding WiFi Connectivity

Create a new task for WiFi:

```c
// In weight_sensor_priv.h, add task handle
TaskHandle_t wifi_task_handle;

// Create WiFi task
void weight_wifi_task(void *pvParameters) {
    // Initialize WiFi
    // Connect to network
    // Send data to cloud
    // Keep connection alive
}
```

### 2. Adding MQTT Support

```c
// Add to callbacks
typedef void (*mqtt_publish_cb_t)(const eating_session_t *session);

// In weight_sensor_set_callbacks, add MQTT callback
void weight_sensor_set_mqtt_callback(mqtt_publish_cb_t mqtt_cb);

// Modify data_task to publish after storage
if (mqtt_cb) {
    mqtt_cb(&session);
}
```

### 3. Implementing Bird Species Detection

Create a new analysis component:

```c
// In components/bird_classifier/include/bird_classifier.h
typedef struct {
    float weight;
    uint32_t feed_duration;
    float consumption_rate;
    // More features...
} bird_features_t;

bird_species_t classify_bird(const eating_session_t *session);
```

### 4. Adding Environmental Monitoring

Connect temperature and humidity sensors:

```c
// In main/include/bird_feeder_config.h
#define TEMP_SENSOR_ADC_CHANNEL   ADC_CHANNEL_7  // GPIO35
#define HUMIDITY_SENSOR_ADC_CHANNEL ADC_CHANNEL_8 // GPIO36

// Add to eating_session_t
typedef struct {
    // ... existing fields ...
    float temperature_c;
    float humidity_percent;
} extended_session_t;
```

## Modifying Core Parameters

### ADC Calibration Process

To implement custom calibration:

```c
// 1. Tare calibration (empty load)
esp_err_t custom_tare() {
    // Get ADC value when empty
    uint32_t empty_adc = average_adc_readings(20);
    weight_system.calibration.tare_value = (float)empty_adc;
    return ESP_OK;
}

// 2. Full scale calibration
esp_err_t custom_calibrate(float ref_weight) {
    uint32_t full_adc = average_adc_readings(20);
    float raw = (float)full_adc - weight_system.calibration.tare_value;
    weight_system.calibration.calibration_factor = ref_weight / raw;
}
```

### Adjusting Task Priorities

In `bird_feeder_config.h`:

```c
// Higher number = higher priority (0-31 valid range, 15 is idle task)
#define JUDGE_TASK_PRIORITY         8   // Even higher urgency
#define MEASURE_TASK_PRIORITY       7
#define DATA_TASK_PRIORITY          5
```

### Changing Measurement Behavior

Modify measurement interval dynamically:

```c
// In weight_measure_task
void weight_set_measurement_interval(uint32_t interval_ms) {
    weight_system.measure_interval_ms = interval_ms;
}

// Use adaptive intervals based on bird behavior
if (last_delta < 1.0f) {
    // Bird eating slowly, measure less frequently
    vTaskDelay(pdMS_TO_TICKS(10000));  // 10 seconds
} else {
    // Bird eating quickly, measure more frequently
    vTaskDelay(pdMS_TO_TICKS(2000));   // 2 seconds
}
```

## Data Structure Extensions

### Extending eating_session_t

```c
typedef struct {
    // Original fields...
    uint32_t session_id;
    uint32_t start_time_ms;
    
    // New fields
    uint8_t bird_species_id;  // Detected species
    float ambient_temp_c;     // Environmental data
    float humidity_percent;
    
    // Statistics
    float max_weight_g;
    float min_weight_g;
    float avg_consumption_rate;
    
    uint8_t reserved;
} extended_eating_session_t;
```

### Extending weight_sample_t

```c
typedef struct {
    uint32_t time_ms;
    float weight_g;
    float delta_g;
    uint8_t quality;
    
    // New fields
    int16_t raw_adc_value;    // Raw sensor data
    uint8_t signal_quality;   // SNR estimate
    uint16_t reserved;
} extended_weight_sample_t;
```

## Testing and Debugging

### Unit Testing Structure

```c
// tests/test_weight_validation.c
#include "unity.h"
#include "weight_sensor_priv.h"

void test_validate_trigger_stable_input() {
    // Mock ADC readings
    // Test validation logic
}

void test_validate_trigger_unstable_input() {
    // Test with noisy input
}
```

### Simulation Tools

Create test scripts to simulate bird arrival:

```bash
#!/bin/bash
# Simulate 50g bird landing on feeder
# Would require custom firmware with test mode
python3 bird_simulator.py --weight 50 --duration 30
```

### Logging Strategies

```c
// Enable comprehensive logging
#define DEBUG_WEIGHT_SENSOR 1
#define DEBUG_ADC_READINGS  1
#define DEBUG_TASK_TIMING   1

// In weight_sensor.c
#if DEBUG_ADC_READINGS
ESP_LOGD(TAG, "Raw ADC: %u (%.2fg)", adc_raw, weight_g);
#endif
```

## Low-Power Optimization

### Reduce Sleep Overhead

```c
// Optimize GPIO wakeup configuration
esp_sleep_enable_gpio_wakeup();
esp_sleep_gpio_config(GPIO_NUM_35, ESP_GPIO_WAKEUP_GPIO_HIGH);

// Disable unnecessary power domains
esp_sleep_pd_config(ESP_PD_DOMAIN_XTAL, ESP_PD_OPTION_OFF);
esp_sleep_pd_config(ESP_PD_DOMAIN_CPU, ESP_PD_OPTION_OFF);
```

### Selective ADC Usage

```c
// Power down ADC between measurements
adc_power_release();  // After measurement

// Power up before measurement
adc_power_acquire();  // Before measurement
```

### Task Stack Optimization

Monitor actual usage:

```bash
idf.py size-components
# Check stack allocation vs actual usage
```

Adjust in config:

```c
#define WEIGHT_TASK_STACK_SIZE      3072  // Reduced from 4096
#define JUDGE_TASK_STACK_SIZE       2048  // If adequate
#define DATA_TASK_STACK_SIZE        2048  // Usually lower
```

## Integration Checklist

When adding new features:

- [ ] Add configuration parameters to `bird_feeder_config.h`
- [ ] Update `weight_system_t` structure if needed
- [ ] Add public APIs to `weight_sensor.h`
- [ ] Implement internal functions in `weight_sensor_priv.h`
- [ ] Add task/thread if needed (with proper priority)
- [ ] Update documentation
- [ ] Test with existing callbacks
- [ ] Verify no memory leaks
- [ ] Check power consumption impact
- [ ] Add debugging logs

## Common Modifications

### Changing Feeder Location

Different locations might have different environmental impacts:

```c
// Outdoor feeder - higher ADC noise
#define ADC_SAMPLE_COUNT            20   // More averaging
#define STABILITY_THRESHOLD_G       8.0f  // More tolerance

// Indoor feeder - cleaner environment
#define ADC_SAMPLE_COUNT            5    // Less averaging needed
#define STABILITY_THRESHOLD_G       2.0f  // Tighter tolerance
```

### Multiple Feeders on One Device

```c
// Modify to support multiple feeders
typedef struct {
    // ... existing fields ...
    uint8_t feeder_id;
    uint32_t feeder_adc_channel;  // Per-feeder ADC
} multi_feeder_config_t;

// Create multiple instances
multi_feeder_config_t feeders[3];  // Support 3 feeders
```

### Cloud Data Synchronization

```c
// Add to eating_session_t
typedef struct {
    // ... existing fields ...
    bool uploaded;  // Sync status
    uint32_t upload_timestamp;
    uint8_t retry_count;
} cloudSync_session_t;
```

## Performance Profiling

### Memory Usage
```bash
espmonitor.py --print-filter="D" /dev/cu.usbserial-0001
```

### Task Runtime Monitoring
```c
// Get task runtime stats
TaskStatus_t *pxTaskStatusArray;
volatile UBaseType_t uxArraySize;

uxArraySize = uxTaskGetNumberOfTasks();
vTaskGetInfo(NULL, &pxTaskStatusArray[i], pdTRUE, eRunning);
```

## Advanced Configuration Examples

### High-Frequency Monitoring Mode
```c
#define MEASUREMENT_INTERVAL_MS     1000   // 1 second
#define ADC_SAMPLE_COUNT            20     // More averaging
#define DEEP_SLEEP_TIMEOUT_MS       (5 * 60 * 1000)  // 5 min
```

### Conserve Power Mode
```c
#define MEASUREMENT_INTERVAL_MS     30000  // 30 seconds
#define ADC_SAMPLE_COUNT            5      // Minimal averaging
#define DEEP_SLEEP_TIMEOUT_MS       (60 * 60 * 1000) // 1 hour
```

### Development/Debug Mode
```c
#define MEASUREMENT_INTERVAL_MS     2000   // Fast feedback
#define DEEP_SLEEP_TIMEOUT_MS       (60 * 60 * 1000) // Stay awake
#define LOG_LEVEL                   ESP_LOG_DEBUG
```

## API Extension Template

When adding new functionality:

```c
// In weight_sensor.h (public API)
typedef struct {
    uint32_t param1;
    float param2;
} new_feature_config_t;

esp_err_t weight_sensor_new_feature_init(new_feature_config_t *config);
void weight_sensor_new_feature_process(void);

// In weight_sensor_priv.h (internal)
void new_feature_internal_handler(weight_event_t *event);

// In weight_sensor.c (implementation)
void weight_new_feature_task(void *pvParameters);
```

## Version Control and Branching

Suggested branch strategy:

```
main (stable releases)
├── develop (integration branch)
│   ├── feature/wifi-connectivity
│   ├── feature/mqtt-integration
│   ├── feature/bird-classifier
│   └── feature/cloud-sync
└── hotfix/calibration-issue
```

## Migration Guide

### From v1.0 to v2.0 (hypothetical)

```c
// Old API
esp_err_t weight_sensor_measure(float *result);

// New API
esp_err_t weight_sensor_get_latest_sample(weight_sample_t *sample);

// Migration function
esp_err_t weight_sensor_measure_compat(float *result) {
    weight_sample_t sample;
    esp_err_t ret = weight_sensor_get_latest_sample(&sample);
    if (ret == ESP_OK) {
        *result = sample.weight_g;
    }
    return ret;
}
```
