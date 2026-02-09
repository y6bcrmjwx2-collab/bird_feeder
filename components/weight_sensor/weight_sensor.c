#include "weight_sensor_priv.h"
#include "bird_feeder_config.h"
#include <string.h>
#include <math.h>
#include <inttypes.h>

static const char *TAG = "WeightSensor";
static weight_system_t weight_system = {0};

// ==================== Initialization Functions ====================
esp_err_t weight_sensor_init(void) {
    ESP_LOGI(TAG, "Initializing weight sensor system");
    
    // 1. Initialize hardware configuration
    weight_system.adc_channel = WEIGHT_SENSOR_ADC_CHANNEL;
    weight_system.trigger_gpio = WEIGHT_TRIGGER_GPIO;
    weight_system.power_gpio = WEIGHT_SENSOR_POWER_GPIO;
    
    // 2. Initialize ADC
    ESP_ERROR_CHECK(adc1_config_width(ADC_WIDTH));
    ESP_ERROR_CHECK(adc1_config_channel_atten(weight_system.adc_channel, ADC_ATTENUATION));
    
    // Initialize ADC calibration
    weight_system.adc_chars = calloc(1, sizeof(esp_adc_cal_characteristics_t));
    if (!weight_system.adc_chars) {
        ESP_LOGE(TAG, "ADC calibration structure allocation failed");
        return ESP_ERR_NO_MEM;
    }
    
    esp_adc_cal_value_t val_type = esp_adc_cal_characterize(
        ADC_UNIT_1, ADC_ATTENUATION, ADC_WIDTH, 
        1100, weight_system.adc_chars
    );
    
    if (val_type == ESP_ADC_CAL_VAL_EFUSE_VREF) {
        ESP_LOGI(TAG, "Using eFuse Vref calibration for ADC");
    } else if (val_type == ESP_ADC_CAL_VAL_EFUSE_TP) {
        ESP_LOGI(TAG, "Using two-point calibration values for ADC");
    } else {
        ESP_LOGW(TAG, "Using default voltage 1100mV for ADC calibration");
    }
    
    // 3. Initialize GPIO interrupt
    gpio_config_t io_conf = {
        .intr_type = GPIO_INTR_ANYEDGE,  // Both edge trigger
        .mode = GPIO_MODE_INPUT,
        .pin_bit_mask = (1ULL << weight_system.trigger_gpio),
        .pull_down_en = GPIO_PULLDOWN_DISABLE,
        .pull_up_en = GPIO_PULLUP_ENABLE  // Enable pull-up, default high level
    };
    ESP_ERROR_CHECK(gpio_config(&io_conf));
    
    // 4. Initialize sensor power control (if used)
    if (weight_system.power_gpio > 0) {
        gpio_set_direction(weight_system.power_gpio, GPIO_MODE_OUTPUT);
        gpio_set_level(weight_system.power_gpio, 0);  // Initially power off
    }
    
    // 5. Create RTOS objects
    weight_system.event_queue = xQueueCreate(EVENT_QUEUE_SIZE, sizeof(weight_event_t));
    weight_system.data_queue = xQueueCreate(5, sizeof(eating_session_t));
    weight_system.adc_mutex = xSemaphoreCreateMutex();
    weight_system.nvs_mutex = xSemaphoreCreateMutex();
    weight_system.session_sem = xSemaphoreCreateBinary();
    
    if (!weight_system.event_queue || !weight_system.adc_mutex || 
        !weight_system.nvs_mutex || !weight_system.session_sem) {
        ESP_LOGE(TAG, "RTOS object creation failed");
        return ESP_FAIL;
    }
    
    // 6. Initialize configuration parameters
    weight_system.min_threshold_g = WEIGHT_MIN_THRESHOLD_G;
    weight_system.max_threshold_g = WEIGHT_MAX_THRESHOLD_G;
    weight_system.measure_interval_ms = MEASUREMENT_INTERVAL_MS;
    
    // 7. Initial state
    weight_system.current_state = SYSTEM_IDLE;
    weight_system.last_activity_time = get_timestamp_ms();
    weight_system.session_counter = 0;
    weight_system.session_active = false;
    
    // 8. Initialize calibration data
    memset(&weight_system.calibration, 0, sizeof(calibration_data_t));
    weight_system.calibration.calibration_factor = 1.0f;
    
    // 9. Initialize NVS storage
    ESP_ERROR_CHECK(weight_storage_init());
    
    // 10. Load calibration data if exists
    nvs_handle_t nvs_handle;
    if (nvs_open(NVS_NAMESPACE, NVS_READONLY, &nvs_handle) == ESP_OK) {
        size_t size = sizeof(calibration_data_t);
        if (nvs_get_blob(nvs_handle, "calibration", &weight_system.calibration, &size) == ESP_OK) {
            ESP_LOGI(TAG, "Calibration data loaded successfully");
        }
        nvs_close(nvs_handle);
    }
    
    ESP_LOGI(TAG, "Weight sensor initialization complete");
    return ESP_OK;
}

esp_err_t weight_sensor_start(void) {
    ESP_LOGI(TAG, "Starting weight sensor system");
    
    // 1. Install GPIO interrupt service
    ESP_ERROR_CHECK(gpio_install_isr_service(0));
    ESP_ERROR_CHECK(gpio_isr_handler_add(
        weight_system.trigger_gpio, 
        gpio_isr_handler, 
        NULL
    ));
    
    // 2. Create tasks
    BaseType_t ret;
    
    // Event judgment task
    ret = xTaskCreate(
        weight_judge_task,
        "weight_judge",
        JUDGE_TASK_STACK_SIZE,
        NULL,
        JUDGE_TASK_PRIORITY,
        &weight_system.judge_task_handle
    );
    if (ret != pdPASS) {
        ESP_LOGE(TAG, "Failed to create judgment task");
        return ESP_FAIL;
    }
    
    // Measurement task
    ret = xTaskCreate(
        weight_measure_task,
        "weight_measure",
        WEIGHT_TASK_STACK_SIZE,
        NULL,
        MEASURE_TASK_PRIORITY,
        &weight_system.measure_task_handle
    );
    if (ret != pdPASS) {
        ESP_LOGE(TAG, "Failed to create measurement task");
        return ESP_FAIL;
    }
    
    // Data processing task
    ret = xTaskCreate(
        weight_data_task,
        "weight_data",
        DATA_TASK_STACK_SIZE,
        NULL,
        DATA_TASK_PRIORITY,
        &weight_system.data_task_handle
    );
    if (ret != pdPASS) {
        ESP_LOGE(TAG, "Failed to create data processing task");
        return ESP_FAIL;
    }
    
    // 3. Turn on sensor power if used
    if (weight_system.power_gpio > 0) {
        gpio_set_level(weight_system.power_gpio, 1);
        vTaskDelay(pdMS_TO_TICKS(100));  // Wait for sensor to stabilize
    }
    
    ESP_LOGI(TAG, "System startup complete, waiting for interrupt trigger");
    return ESP_OK;
}

// ==================== Interrupt Service Routine ====================
static void IRAM_ATTR gpio_isr_handler(void *arg) {
    static uint32_t last_isr_time = 0;
    uint32_t now = xthal_get_ccount() / (CONFIG_ESP32S3_DEFAULT_CPU_FREQ_MHZ * 1000);
    
    // Hardware debounce: no repeated trigger within 50ms
    if (now - last_isr_time < (DEBOUNCE_TIME_MS * 1000)) {
        return;
    }
    last_isr_time = now;
    
    // Create event
    weight_event_t event = {
        .type = EVENT_TRIGGER_DETECTED,
        .timestamp_ms = now / 1000,
        .weight_g = 0.0f,
        .session_id = 0
    };
    
    // Send to event queue (from interrupt context)
    BaseType_t xHigherPriorityTaskWoken = pdFALSE;
    xQueueSendFromISR(weight_system.event_queue, &event, &xHigherPriorityTaskWoken);
    
    if (xHigherPriorityTaskWoken) {
        portYIELD_FROM_ISR();
    }
    
    // Update activity time (prevent entering deep sleep)
    weight_system.last_activity_time = now / 1000;
}

// ==================== Event Judgment Task ====================
void weight_judge_task(void *pvParameters) {
    ESP_LOGI(TAG, "Event judgment task started");
    weight_event_t event;
    
    while (1) {
        // Wait for event (blocking)
        if (xQueueReceive(weight_system.event_queue, &event, portMAX_DELAY) == pdTRUE) {
            
            // Update system state
            weight_system.current_state = SYSTEM_VALIDATING;
            
            switch (event.type) {
                case EVENT_TRIGGER_DETECTED:
                    ESP_LOGD(TAG, "Trigger signal detected");
                    
                    // Perform anti-error detection validation
                    if (weight_validate_trigger()) {
                        // Valid trigger - bird arrived
                        event.type = EVENT_BIRD_ARRIVED;
                        event.weight_g = weight_measure_quick();  // Quick measurement of initial weight
                        
                        // Send confirmation event
                        xQueueSend(weight_system.event_queue, &event, 0);
                        ESP_LOGI(TAG, "Bird arrival confirmed, initial weight: %.2fg", event.weight_g);
                    } else {
                        // False trigger
                        event.type = EVENT_ERROR_TRIGGER;
                        xQueueSend(weight_system.event_queue, &event, 0);
                        ESP_LOGW(TAG, "False trigger detected, ignored");
                    }
                    break;
                    
                case EVENT_BIRD_ARRIVED:
                    // Start new eating session
                    weight_start_session(event.weight_g);
                    weight_system.current_state = SYSTEM_MEASURING;
                    
                    // Notify measurement task to start
                    xSemaphoreGive(weight_system.session_sem);
                    
                    // Call callback function
                    if (weight_system.arrived_cb) {
                        weight_system.arrived_cb(
                            weight_system.current_session.session_id,
                            event.weight_g
                        );
                    }
                    break;
                    
                case EVENT_ERROR_TRIGGER:
                    // False trigger handling, return to idle state
                    weight_system.current_state = SYSTEM_IDLE;
                    
                    if (weight_system.error_cb) {
                        weight_system.error_cb("False trigger detected");
                    }
                    break;
                    
                default:
                    break;
            }
            
            // Check if should enter sleep
            weight_check_sleep_conditions();
        }
    }
}

// ==================== Anti-Error Detection Validation Logic ====================
bool weight_validate_trigger(void) {
    ESP_LOGD(TAG, "Performing anti-error detection validation");
    
    float samples[ANTI_ERROR_SAMPLES];
    float last_sample = 0.0f;
    
    // 1. Multiple sampling to verify stability
    for (int i = 0; i < ANTI_ERROR_SAMPLES; i++) {
        samples[i] = weight_measure_quick();
        
        if (i > 0) {
            // Check change between adjacent samples
            float delta = fabsf(samples[i] - samples[i-1]);
            if (delta > STABILITY_THRESHOLD_G) {
                ESP_LOGD(TAG, "Sampling unstable, delta=%.2fg > threshold %.2fg", 
                         delta, STABILITY_THRESHOLD_G);
                return false;
            }
        }
        
        if (i < ANTI_ERROR_SAMPLES - 1) {
            vTaskDelay(pdMS_TO_TICKS(ANTI_ERROR_INTERVAL_MS));
        }
    }
    
    // 2. Calculate average weight
    float avg_weight = 0.0f;
    for (int i = 0; i < ANTI_ERROR_SAMPLES; i++) {
        avg_weight += samples[i];
    }
    avg_weight /= ANTI_ERROR_SAMPLES;
    
    // 3. Check if weight change is within bird range
    if (avg_weight < weight_system.min_threshold_g) {
        ESP_LOGD(TAG, "Weight change too small: %.2fg < threshold %.2fg", 
                 avg_weight, weight_system.min_threshold_g);
        return false;
    }
    
    if (avg_weight > weight_system.max_threshold_g) {
        ESP_LOGD(TAG, "Weight change too large: %.2fg > threshold %.2fg", 
                 avg_weight, weight_system.max_threshold_g);
        return false;
    }
    
    ESP_LOGD(TAG, "Anti-error detection validation passed, average weight: %.2fg", avg_weight);
    return true;
}

// ==================== Measurement Task ====================
void weight_measure_task(void *pvParameters) {
    ESP_LOGI(TAG, "Measurement task started");
    
    // Wait for session start signal
    xSemaphoreTake(weight_system.session_sem, portMAX_DELAY);
    
    // Create 5-second timer
    esp_timer_create_args_t timer_args = {
        .callback = NULL,  // We use our own loop
        .arg = NULL,
        .dispatch_method = ESP_TIMER_TASK,
        .name = "measure_timer"
    };
    ESP_ERROR_CHECK(esp_timer_create(&timer_args, &weight_system.measure_timer));
    
    ESP_LOGI(TAG, "Measurement session started, measuring every 5 seconds");
    
    while (weight_system.session_active) {
        // Perform measurement
        weight_sample_t sample;
        esp_err_t ret = weight_perform_measurement(&sample);
        
        if (ret == ESP_OK) {
            // Add to current session
            weight_add_sample(&sample);
            
            // Call measurement callback
            if (weight_system.measure_cb) {
                weight_system.measure_cb(
                    weight_system.current_session.session_id,
                    &sample
                );
            }
            
            // Check if bird left (significant weight drop)
            if (sample.delta_g < -weight_system.min_threshold_g) {
                ESP_LOGI(TAG, "Detected significant weight drop, bird may have left");
                
                weight_event_t event = {
                    .type = EVENT_BIRD_LEFT,
                    .timestamp_ms = sample.time_ms,
                    .weight_g = sample.weight_g,
                    .session_id = weight_system.current_session.session_id
                };
                xQueueSend(weight_system.event_queue, &event, 0);
                break;
            }
        }
        
        // Wait 5 seconds
        vTaskDelay(pdMS_TO_TICKS(MEASUREMENT_INTERVAL_MS));
    }
    
    // Stop timer
    esp_timer_stop(weight_system.measure_timer);
    esp_timer_delete(weight_system.measure_timer);
    
    ESP_LOGI(TAG, "Measurement task ended");
    vTaskDelete(NULL);
}

// ==================== Precise Measurement Function ====================
esp_err_t weight_perform_measurement(weight_sample_t *sample) {
    if (!sample) return ESP_ERR_INVALID_ARG;
    
    // Get mutex to protect ADC access
    if (xSemaphoreTake(weight_system.adc_mutex, pdMS_TO_TICKS(100)) != pdTRUE) {
        ESP_LOGE(TAG, "ADC mutex acquisition timeout");
        return ESP_ERR_TIMEOUT;
    }
    
    // Multiple sampling with averaging
    uint32_t adc_sum = 0;
    for (int i = 0; i < ADC_SAMPLE_COUNT; i++) {
        adc_sum += adc1_get_raw(weight_system.adc_channel);
        vTaskDelay(pdMS_TO_TICKS(2));  // Sampling interval
    }
    
    uint32_t adc_avg = adc_sum / ADC_SAMPLE_COUNT;
    
    // Calculate weight
    float raw_weight = (float)adc_avg - weight_system.calibration.tare_value;
    float weight_g = raw_weight * weight_system.calibration.calibration_factor;
    
    // Get timestamp
    sample->time_ms = get_timestamp_ms();
    sample->weight_g = weight_g;
    
    // Calculate change from previous measurement
    static float last_weight = 0.0f;
    if (weight_system.session_active && weight_system.current_session.sample_count > 0) {
        sample->delta_g = weight_g - last_weight;
    } else {
        sample->delta_g = 0.0f;
    }
    last_weight = weight_g;
    
    // Estimate measurement quality (simple implementation)
    sample->quality = 90;  // Can be calculated based on actual conditions
    
    // Release mutex
    xSemaphoreGive(weight_system.adc_mutex);
    
    ESP_LOGD(TAG, "Measurement complete: %.2fg, ADC: %u", weight_g, adc_avg);
    return ESP_OK;
}

// ==================== Session Management ====================
void weight_start_session(float initial_weight) {
    ESP_LOGI(TAG, "Starting new eating session");
    
    // Initialize session structure
    memset(&weight_system.current_session, 0, sizeof(eating_session_t));
    
    weight_system.session_counter++;
    weight_system.current_session.session_id = weight_system.session_counter;
    weight_system.current_session.start_time_ms = get_timestamp_ms();
    weight_system.current_session.initial_weight_g = initial_weight;
    weight_system.current_session.final_weight_g = initial_weight;
    weight_system.current_session.sample_count = 0;
    
    // Add initial sample
    weight_sample_t initial_sample = {
        .time_ms = weight_system.current_session.start_time_ms,
        .weight_g = initial_weight,
        .delta_g = 0.0f,
        .quality = 100
    };
    weight_add_sample(&initial_sample);
    
    weight_system.session_active = true;
}

void weight_stop_session(void) {
    if (!weight_system.session_active) return;
    
    ESP_LOGI(TAG, "Ending eating session");
    
    // Calculate consumption
    weight_system.current_session.end_time_ms = get_timestamp_ms();
    
    if (weight_system.current_session.sample_count > 0) {
        weight_system.current_session.final_weight_g = 
            weight_system.current_session.samples[weight_system.current_session.sample_count - 1].weight_g;
    }
    
    weight_system.current_session.consumption_g = 
        weight_system.current_session.initial_weight_g - weight_system.current_session.final_weight_g;
    
    ESP_LOGI(TAG, "Eating statistics - Session ID: %u, Duration: %u seconds, Consumption: %.2fg",
             weight_system.current_session.session_id,
             (weight_system.current_session.end_time_ms - weight_system.current_session.start_time_ms) / 1000,
             weight_system.current_session.consumption_g);
    
    // Send to data queue for storage
    xQueueSend(weight_system.data_queue, &weight_system.current_session, 0);
    
    // Call left callback
    if (weight_system.left_cb) {
        weight_system.left_cb(
            weight_system.current_session.session_id,
            weight_system.current_session.consumption_g
        );
    }
    
    weight_system.session_active = false;
    weight_system.current_state = SYSTEM_STORING;
}

void weight_add_sample(const weight_sample_t *sample) {
    if (!sample || !weight_system.session_active) return;
    
    if (weight_system.current_session.sample_count < 40) {
        weight_system.current_session.samples[weight_system.current_session.sample_count] = *sample;
        weight_system.current_session.sample_count++;
    } else {
        ESP_LOGW(TAG, "Sample array full, discarding new sample");
    }
}

// ==================== Data Processing Task ====================
void weight_data_task(void *pvParameters) {
    ESP_LOGI(TAG, "Data processing task started");
    
    eating_session_t session;
    
    while (1) {
        // Wait for session data to store
        if (xQueueReceive(weight_system.data_queue, &session, portMAX_DELAY) == pdTRUE) {
            
            ESP_LOGI(TAG, "Storing session data: ID=%u", session.session_id);
            
            // Get NVS mutex
            if (xSemaphoreTake(weight_system.nvs_mutex, pdMS_TO_TICKS(500)) == pdTRUE) {
                // Store to NVS
                esp_err_t ret = weight_save_session(&session);
                
                if (ret == ESP_OK) {
                    ESP_LOGI(TAG, "Session stored successfully");
                } else {
                    ESP_LOGE(TAG, "Session storage failed: %d", ret);
                }
                
                xSemaphoreGive(weight_system.nvs_mutex);
            }
            
            // Return to idle state
            weight_system.current_state = SYSTEM_IDLE;
            
            // Check if should enter sleep
            weight_check_sleep_conditions();
        }
    }
}

// ==================== Quick Measurement Function (for interrupt context) ====================
float IRAM_ATTR weight_measure_quick(void) {
    // Single quick sample
    uint32_t adc_raw = adc1_get_raw(weight_system.adc_channel);
    float raw_weight = (float)adc_raw - weight_system.calibration.tare_value;
    return raw_weight * weight_system.calibration.calibration_factor;
}

// ==================== Low-Power Management ====================
void weight_check_sleep_conditions(void) {
    if (weight_system.current_state != SYSTEM_IDLE) {
        return;  // System busy, no sleep
    }
    
    uint32_t now = get_timestamp_ms();
    uint32_t idle_time = now - weight_system.last_activity_time;
    
    // If idle time exceeds 30 minutes, enter deep sleep
    if (idle_time > DEEP_SLEEP_TIMEOUT_MS) {
        ESP_LOGI(TAG, "Entering deep sleep, wakeup via GPIO%u",
                 weight_system.trigger_gpio);
        
        // Configure wakeup source
        esp_sleep_enable_ext0_wakeup(
            weight_system.trigger_gpio,
            WAKEUP_LEVEL
        );
        
        // Turn off sensor power if used
        if (weight_system.power_gpio > 0) {
            gpio_set_level(weight_system.power_gpio, 0);
        }
        
        // Enter deep sleep
        esp_deep_sleep_start();
    }
    
#if LIGHT_SLEEP_ENABLED
    // Light sleep condition: idle for more than 5 seconds
    else if (idle_time > 5000) {
        weight_enter_light_sleep();
    }
#endif
}

void weight_enter_light_sleep(void) {
    ESP_LOGD(TAG, "Entering light sleep");
    
    // Configure wakeup source (GPIO interrupt)
    esp_sleep_enable_gpio_wakeup();
    esp_sleep_pd_config(ESP_PD_DOMAIN_RTC_PERIPH, ESP_PD_OPTION_ON);
    
    // Enter light sleep
    esp_light_sleep_start();
    
    ESP_LOGD(TAG, "Woken up from light sleep");
}

// ==================== Storage Management ====================
esp_err_t weight_storage_init(void) {
    ESP_LOGI(TAG, "Initializing NVS storage");
    
    // Storage initialization already done in main
    return ESP_OK;
}

esp_err_t weight_save_session(const eating_session_t *session) {
    if (!session) return ESP_ERR_INVALID_ARG;
    
    nvs_handle_t nvs_handle;
    esp_err_t err;
    
    // Open NVS namespace
    err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &nvs_handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to open NVS: %s", esp_err_to_name(err));
        return err;
    }
    
    // Generate unique key name
    char key[32];
    snprintf(key, sizeof(key), "session_%08x", session->session_id);
    
    // Store session data
    err = nvs_set_blob(nvs_handle, key, session, sizeof(eating_session_t));
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to store session: %s", esp_err_to_name(err));
        nvs_close(nvs_handle);
        return err;
    }
    
    // Update session index
    uint32_t session_count = 0;
    nvs_get_u32(nvs_handle, "session_count", &session_count);
    session_count++;
    
    // Limit maximum storage quantity
    if (session_count > MAX_EATING_SESSIONS) {
        // Delete oldest session (simplified handling here)
        // Real applications might need more complex management strategy
        ESP_LOGW(TAG, "Reached maximum storage limit, LRU strategy needed");
        session_count = MAX_EATING_SESSIONS;
    }
    
    nvs_set_u32(nvs_handle, "session_count", session_count);
    nvs_set_u32(nvs_handle, "last_session_id", session->session_id);
    
    // Commit changes
    err = nvs_commit(nvs_handle);
    if (err != ESP_OK) {
        ESP_LOGE(TAG, "Failed to commit NVS changes: %s", esp_err_to_name(err));
    }
    
    nvs_close(nvs_handle);
    return err;
}

esp_err_t weight_load_sessions(eating_session_t *sessions, uint8_t max_count, uint8_t *actual_count) {
    if (!sessions || !actual_count || max_count == 0) return ESP_ERR_INVALID_ARG;
    
    nvs_handle_t nvs_handle;
    esp_err_t err;
    
    *actual_count = 0;
    
    // Open NVS namespace
    err = nvs_open(NVS_NAMESPACE, NVS_READONLY, &nvs_handle);
    if (err != ESP_OK) {
        ESP_LOGW(TAG, "Failed to open NVS for reading: %s", esp_err_to_name(err));
        return err;
    }
    
    // Get total session count
    uint32_t session_count = 0;
    nvs_get_u32(nvs_handle, "session_count", &session_count);
    
    // Load sessions (most recent first)
    // This is a simplified implementation - loads latest sessions
    for (uint32_t i = 0; i < session_count && *actual_count < max_count; i++) {
        char key[32];
        // Load sessions in descending order (newest first)
        uint32_t session_id = session_count - i;
        snprintf(key, sizeof(key), "session_%08" PRIx32, session_id);
        
        size_t size = sizeof(eating_session_t);
        err = nvs_get_blob(nvs_handle, key, &sessions[*actual_count], &size);
        
        if (err == ESP_OK && size == sizeof(eating_session_t)) {
            (*actual_count)++;
        } else if (err == ESP_ERR_NVS_NOT_FOUND) {
            // Session doesn't exist, skip it
            continue;
        }
    }
    
    nvs_close(nvs_handle);
    return ESP_OK;
}

// ==================== Public API Functions ====================
system_state_t weight_sensor_get_state(void) {
    return weight_system.current_state;
}

uint8_t weight_sensor_get_sessions(eating_session_t *sessions, uint8_t count) {
    if (!sessions || count == 0) return 0;
    
    uint8_t actual_count = 0;
    
    if (xSemaphoreTake(weight_system.nvs_mutex, pdMS_TO_TICKS(500)) == pdTRUE) {
        weight_load_sessions(sessions, count, &actual_count);
        xSemaphoreGive(weight_system.nvs_mutex);
    }
    
    return actual_count;
}

esp_err_t weight_sensor_calibrate(float known_weight_g) {
    if (known_weight_g <= 0) return ESP_ERR_INVALID_ARG;
    
    ESP_LOGI(TAG, "Starting calibration, known weight: %.2fg", known_weight_g);
    
    // Get current ADC value (multiple average)
    uint32_t adc_sum = 0;
    for (int i = 0; i < 20; i++) {
        adc_sum += adc1_get_raw(weight_system.adc_channel);
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    
    uint32_t adc_avg = adc_sum / 20;
    
    // Calculate calibration factor
    weight_system.calibration.tare_value = 0;  // Assume already tared
    weight_system.calibration.calibration_factor = known_weight_g / adc_avg;
    weight_system.calibration.adc_ref_weight_g = known_weight_g;
    weight_system.calibration.adc_ref_value = adc_avg;
    weight_system.calibration.is_calibrated = true;
    weight_system.calibration.calibration_time = get_timestamp_ms();
    
    // Save calibration data to NVS
    nvs_handle_t nvs_handle;
    esp_err_t err = nvs_open(NVS_NAMESPACE, NVS_READWRITE, &nvs_handle);
    if (err == ESP_OK) {
        nvs_set_blob(nvs_handle, "calibration", &weight_system.calibration, sizeof(calibration_data_t));
        nvs_commit(nvs_handle);
        nvs_close(nvs_handle);
    }
    
    ESP_LOGI(TAG, "Calibration complete, factor: %.6f", weight_system.calibration.calibration_factor);
    return ESP_OK;
}

esp_err_t weight_sensor_tare(void) {
    ESP_LOGI(TAG, "Performing tare operation");
    
    // Multiple sampling with averaging
    uint32_t adc_sum = 0;
    for (int i = 0; i < 20; i++) {
        adc_sum += adc1_get_raw(weight_system.adc_channel);
        vTaskDelay(pdMS_TO_TICKS(10));
    }
    
    weight_system.calibration.tare_value = (float)(adc_sum / 20);
    ESP_LOGI(TAG, "Tare value set: %.0f", weight_system.calibration.tare_value);
    
    return ESP_OK;
}

void weight_sensor_set_callbacks(
    bird_arrived_cb_t arrived_cb,
    bird_left_cb_t left_cb,
    measurement_cb_t measure_cb,
    error_cb_t error_cb
) {
    weight_system.arrived_cb = arrived_cb;
    weight_system.left_cb = left_cb;
    weight_system.measure_cb = measure_cb;
    weight_system.error_cb = error_cb;
}

// ==================== Utility Functions ====================
uint32_t get_timestamp_ms(void) {
    return (uint32_t)(esp_timer_get_time() / 1000);
}
