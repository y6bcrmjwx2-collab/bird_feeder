# Bird Feeder Project - Quick Reference Card

## 📋 Essential Commands

```bash
# Initial setup (first time)
cd /Users/maile/bird_feeder
source ~/esp/esp-idf-v5.5.1/export.sh
idf.py set-target esp32s3

# Build
idf.py build

# Flash and monitor (replace port with yours)
idf.py -p /dev/cu.usbserial-0001 flash monitor
```

## 📁 Project Layout

```
bird_feeder/
├── main/                    ← Your main application
│   └── include/bird_feeder_config.h  ← Adjust pins & parameters HERE
├── components/weight_sensor/  ← Core sensor system (don't modify)
└── README.md, BUILD_GUIDE.md, DEVELOPMENT.md  ← Documentation
```

## ⚙️ Key Configuration Parameters

**File**: `main/include/bird_feeder_config.h`

```c
// Hardware pins - ADJUST THESE TO YOUR SETUP
#define WEIGHT_SENSOR_ADC_CHANNEL   ADC_CHANNEL_6  // GPIO34
#define WEIGHT_TRIGGER_GPIO         GPIO_NUM_35    // Your GPIO
#define WEIGHT_SENSOR_POWER_GPIO    GPIO_NUM_36    // Optional

// Trigger thresholds - ADJUST FOR YOUR BIRDS
#define WEIGHT_MIN_THRESHOLD_G      35.0f          // Too light = noise
#define WEIGHT_MAX_THRESHOLD_G      55.0f          // Too heavy = no trigger

// Timing
#define MEASUREMENT_INTERVAL_MS     5000           // 5 seconds between measurements
#define DEEP_SLEEP_TIMEOUT_MS       (30 * 60 * 1000)  // Sleep after 30 min inactive
```

## 🔧 System Architecture (3 Tasks)

```
GPIO Interrupt ──→ Judge Task (Pri 6)
                   ├─ Validates trigger
                   ├─ Manages state
                   └─ Creates sessions
                        ↓
                   Measure Task (Pri 5)
                   ├─ Periodic ADC readings
                   ├─ Tracks consumption
                   └─ Detects bird departure
                        ↓
                   Data Task (Pri 4)
                   ├─ Saves to NVS
                   └─ Manages storage
```

## 📊 Data Flow

```
Bird lands on feeder
    ↓
GPIO interrupt triggered
    ↓
Judge: Validate weight (35-55g range, stability check)
    ↓
Create eating_session_t:
  - session_id: unique ID
  - start_time_ms: when bird arrived
  - initial_weight_g: food weight at start
  - samples[40]: weight history
    ↓
Measure every 5 seconds until bird leaves
    ↓
Save to NVS when bird leaves
    ↓
Calculate consumption = initial - final weight
    ↓
Call on_bird_left() callback
```

## 📝 API Quick Reference

```c
// Initialize and start
weight_sensor_init();
weight_sensor_start();

// Get current state
system_state_t state = weight_sensor_get_state();
// Returns: SYSTEM_IDLE, VALIDATING, MEASURING, STORING, ERROR

// Get stored sessions
eating_session_t sessions[10];
uint8_t count = weight_sensor_get_sessions(sessions, 10);

for (int i = 0; i < count; i++) {
    printf("Bird %d ate %.2fg\n", 
           sessions[i].session_id, 
           sessions[i].consumption_g);
}

// Calibration workflow
weight_sensor_tare();              // Set zero reference
vTaskDelay(pdMS_TO_TICKS(2000));   // Wait 2 sec
weight_sensor_calibrate(50.0f);    // Calibrate with 50g weight
```

## 🔌 Hardware Connection Guide

| Purpose | Pin | Type | Notes |
|---------|-----|------|-------|
| Weight Sensor | GPIO34 | ADC Input | Connect to HX711 amplifier output |
| Trigger Signal | GPIO35 | Digital Input | Pull-up enabled |
| Power Control | GPIO36 | Digital Output | Optional - 3.3V max |

## 🐛 Common Issues & Fixes

### Project Won't Build
```bash
# Clean and rebuild
rm -rf build sdkconfig
idf.py build -v
```

### Can't Find Serial Port
```bash
# List available ports
ls -la /dev/cu.*
# macOS typically shows:
# /dev/cu.usbserial-XXXXX
# /dev/cu.USBSERIAL
```

### False Triggers Being Detected
Increase thresholds in config:
```c
#define STABILITY_THRESHOLD_G       8.0f   // Was 5.0f
#define ANTI_ERROR_SAMPLES          5      // Was 3
```

### System Not Detecting Your Bird
Lower thresholds:
```c
#define WEIGHT_MIN_THRESHOLD_G      25.0f  // Was 35.0f
#define WEIGHT_MAX_THRESHOLD_G      45.0f  // Was 55.0f
```

## 📍 State Diagram

```
            ┌─────────┐
            │  IDLE   │ ← Waiting for bird
            └────┬────┘
                 │ GPIO interrupt + valid trigger
                 ▼
            ┌─────────────┐
            │ VALIDATING  │ ← Anti-error check
            └────┬────────┘
                 │ Validation passed
                 ▼
            ┌─────────────┐
            │ MEASURING   │ ← Recording data
            └────┬────────┘
                 │ Weight drops (bird left)
                 ▼
            ┌─────────────┐
            │  STORING    │ ← Save to NVS
            └────┬────────┘
                 │ Complete
                 ▼
            ┌─────────┐
            │  IDLE   │ ← Ready for next bird
            └─────────┘
```

## 📦 Data Structure Sizes

```c
eating_session_t          // ~1.2 KB per session
├─ session_id             // 4 bytes
├─ timestamps             // 8 bytes
├─ weights                // 12 bytes
├─ samples[40]            // ~1.2 KB (40 × 32 bytes each)
└─ metadata               // ~16 bytes

weight_sample_t           // 32 bytes per sample
├─ time_ms                // 4 bytes
├─ weight_g (float)       // 4 bytes
├─ delta_g (float)        // 4 bytes
├─ quality                // 1 byte
└─ reserved               // 19 bytes
```

## 🔋 Power Optimization Tips

1. **Increase sleep timeout** if birds visit frequently
   ```c
   #define DEEP_SLEEP_TIMEOUT_MS (60 * 60 * 1000)  // 1 hour
   ```

2. **Reduce measurement frequency** if you don't need fast updates
   ```c
   #define MEASUREMENT_INTERVAL_MS  10000  // 10 seconds
   ```

3. **Disable light sleep** if you prefer simpler behavior
   ```c
   #define LIGHT_SLEEP_ENABLED 0
   ```

## 📡 Adding WiFi/MQTT (Advanced)

```c
// Would require:
// 1. Enable WiFi in sdkconfig
// 2. Create WiFi connection task
// 3. Use callbacks to publish data
// See DEVELOPMENT.md for detailed guide
```

## 🧪 Testing Checklist

- [ ] Project builds without errors
- [ ] Device flashes successfully
- [ ] Serial monitor shows "waiting for birds"
- [ ] Trigger GPIO pin causes detection
- [ ] ADC reads stable values
- [ ] Weight threshold detection works
- [ ] Session data is saved
- [ ] System recovers from deep sleep
- [ ] Callbacks are invoked correctly
- [ ] Data persists after power off

## 🔗 Documentation Map

| Document | Purpose |
|----------|---------|
| `README.md` | Overview and features |
| `BUILD_GUIDE.md` | Step-by-step setup |
| `DEVELOPMENT.md` | Architecture and extensions |
| `PROJECT_SUMMARY.md` | Complete file structure |
| `QUICK_REFERENCE.md` | This file - fast lookup |

## 📞 Debug Log Levels

```c
// In main.c, after initialization:
esp_log_level_set("*", ESP_LOG_INFO);           // Default
esp_log_level_set("WeightSensor", ESP_LOG_DEBUG); // Verbose sensor logs
```

Expected output at DEBUG level:
```
I (timestamp) WeightSensor: Initializing weight sensor system
D (timestamp) WeightSensor: Performing anti-error validation
D (timestamp) WeightSensor: Measurement complete: 45.23g, ADC: 2048
D (timestamp) WeightSensor: Sampling unstable, ignored
```

## ⚡ System Timing

```
Interrupt to Validation:  < 50ms (debounce)
Validation:                ~100ms (3 samples × 33ms)
Measurement:              ~50ms per measurement
Session Duration:         Minutes to hours (bird dependent)
Storage Operation:        ~100ms per session
Boot to Ready:            ~1 second
```

## 🎯 Next Steps

1. **Modify pins** in `bird_feeder_config.h` to match your hardware
2. **Adjust thresholds** for your bird species
3. **Build** with `idf.py build`
4. **Flash** to device
5. **Calibrate** sensor with known weight
6. **Test** with actual birds or weights

---

**Version**: 1.0 · **Date**: Feb 9, 2026 · **Target**: ESP32-S3 · **IDF**: v5.5.1
