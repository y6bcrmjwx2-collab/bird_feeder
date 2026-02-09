# Bird Feeder IoT Project

## Project Overview
This is an ESP-IDF v5.5.1 based project for an intelligent bird feeder system using ESP32-S3 microcontroller. The system monitors bird feeding activity using weight sensors, records data, and operates in low-power mode between feedings.

## Project Features

### 1. Low-Power Design
- **Light Sleep**: System enters light sleep when idle for more than 5 seconds
- **Deep Sleep**: System enters deep sleep after 30 minutes of inactivity
- **GPIO Interrupt Wakeup**: System wakes up when birds land on the feeder

### 2. Anti-Error Detection
- **Weight Threshold**: Detection range 35-55 grams (adjustable for different bird species)
- **Stability Check**: Multiple sampling to verify the trigger signal
- **Debounce Logic**: 50ms hardware debounce to prevent false triggers

### 3. Precise Measurement
- **ADC Sampling**: 10-sample averaging for accurate weight measurement
- **Continuous Monitoring**: 5-second interval measurements during bird presence
- **Change Tracking**: Records weight changes to detect when bird leaves

### 4. Data Storage
- **NVS Storage**: Persistent storage of eating session records
- **Session Tracking**: Complete record with timestamp, initial weight, final weight, and consumption
- **Sample History**: Up to 40 samples per session stored

### 5. System Architecture
- **Three-Task Design**:
  - **Judge Task** (Priority 6): Event validation and state management
  - **Measure Task** (Priority 5): Periodic weight measurement during sessions
  - **Data Task** (Priority 4): Non-volatile storage operations
- **Queue-Based Communication**: Event-driven using FreeRTOS queues

## File Structure

```
bird_feeder/
├── CMakeLists.txt                    # Root CMake configuration
├── sdkconfig.defaults                # ESP-IDF default configuration
├── main/
│   ├── CMakeLists.txt               # Main component CMake
│   ├── main.c                        # Application entry point
│   └── include/
│       └── bird_feeder_config.h     # System configuration definitions
├── components/
│   └── weight_sensor/
│       ├── CMakeLists.txt           # Component CMake
│       ├── weight_sensor.c          # Component implementation
│       ├── weight_sensor_priv.h     # Internal header
│       └── include/
│           └── weight_sensor.h      # Public API header
└── README.md                         # This file
```

## Configuration Parameters

Edit `main/include/bird_feeder_config.h` to customize:

- **WEIGHT_MIN_THRESHOLD_G**: Minimum weight to trigger (default: 35g)
- **WEIGHT_MAX_THRESHOLD_G**: Maximum weight to trigger (default: 55g)
- **MEASUREMENT_INTERVAL_MS**: Time between measurements (default: 5000ms)
- **DEEP_SLEEP_TIMEOUT_MS**: Idle time before deep sleep (default: 30 minutes)
- **Hardware Pins**: ADC channel, GPIO pins for trigger and power control

## Building and Flashing

### Prerequisites
- ESP-IDF v5.5.1 installed
- ESP32-S3 development board
- Serial connection to the board

### Build Commands

```bash
# Set target chip
idf.py set-target esp32s3

# Configure project (optional)
idf.py menuconfig

# Build project
idf.py build

# Flash to device and monitor
idf.py -p /dev/ttyUSB0 flash monitor

# Or on macOS
idf.py -p /dev/cu.usbserial-* flash monitor
```

## Hardware Connection

| Function | GPIO | ADC Channel | Notes |
|----------|------|-------------|-------|
| Weight Sensor | 34 | ADC1_CH6 | Analog input from load cell amplifier |
| Trigger Interrupt | 35 | - | Digital input, pull-up enabled |
| Sensor Power Control | 36 | - | Optional power control pin |

## Usage Examples

### Basic Calibration
```c
// Enter this in your calibration routine
weight_sensor_tare();  // Set empty weight reference
vTaskDelay(pdMS_TO_TICKS(2000));
weight_sensor_calibrate(50.0f);  // Calibrate with known weight
```

### Reading Stored Sessions
```c
eating_session_t sessions[10];
uint8_t count = weight_sensor_get_sessions(sessions, 10);

for (int i = 0; i < count; i++) {
    ESP_LOGI(TAG, "Session %u: consumed %.2fg", 
             sessions[i].session_id, 
             sessions[i].consumption_g);
}
```

### Monitoring System State
```c
system_state_t state = weight_sensor_get_state();
```

## Callback Functions

The system provides callbacks for application integration:

- `on_bird_arrived(session_id, initial_weight)`: Called when bird arrives
- `on_bird_left(session_id, consumption)`: Called when bird leaves
- `on_measurement(session_id, sample)`: Called for each measurement
- `on_error(error_msg)`: Called on system errors

## API Reference

### Initialization
- `esp_err_t weight_sensor_init()`: Initialize system
- `esp_err_t weight_sensor_start()`: Start monitoring

### State Management
- `system_state_t weight_sensor_get_state()`: Get current state
- `uint8_t weight_sensor_get_sessions()`: Retrieve stored sessions

### Calibration
- `esp_err_t weight_sensor_tare()`: Set zero reference
- `esp_err_t weight_sensor_calibrate(float known_weight)`: Calibrate

### Configuration
- `void weight_sensor_set_callbacks()`: Set callback functions

## Debugging

Enable debug logging by setting log level to DEBUG in menuconfig:
```
Component config -> Log output -> Default log verbosity -> Debug
```

## Power Consumption

- **Active Measurement**: ~120-150 mA
- **Idle (Light Sleep)**: ~10-15 mA
- **Deep Sleep**: ~1-2 mA

## Troubleshooting

### Frequent False Triggers
- Increase `STABILITY_THRESHOLD_G`
- Increase `ANTI_ERROR_SAMPLES`
- Check trigger GPIO pull-up resistor

### Inaccurate Measurements
- Perform sensor calibration with known weight
- Check ADC attenuation setting
- Ensure stable power supply

### Storage Issues
- Check NVS partition size in sdkconfig
- Verify `MAX_EATING_SESSIONS` capacity
- Implement LRU (Least Recently Used) strategy if needed

## Future Enhancements

- WiFi connectivity for cloud data sync
- MQTT integration for IoT platforms
- Real-time bird species detection
- Environmental monitoring (temperature, humidity)
- Mobile app integration
- Machine learning for behavior analysis

## License

[To be defined]

## Author

[Your Name/Organization]
