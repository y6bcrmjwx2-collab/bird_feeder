# Bird Feeder Project - Build and Setup Guide

## Quick Start Guide

### 1. Prerequisites

Ensure you have ESP-IDF v5.5.1 installed. If not, install it:

```bash
# Clone and setup ESP-IDF v5.5.1
mkdir -p ~/esp
cd ~/esp
git clone -b v5.5.1 --depth 1 https://github.com/espressif/esp-idf.git esp-idf-v5.5.1
cd esp-idf-v5.5.1
./install.sh esp32s3
```

### 2. Setup Environment

Before building, source the ESP-IDF environment:

```bash
# macOS/Linux
source ~/esp/esp-idf-v5.5.1/export.sh

# Or if using bash specifically
. ~/esp/esp-idf-v5.5.1/export.sh
```

### 3. Navigate to Project

```bash
cd /Users/maile/bird_feeder
```

### 4. Set Target Chip

```bash
idf.py set-target esp32s3
```

### 5. Build the Project

```bash
# Standard build
idf.py build

# Or with verbose output for debugging
idf.py build -v
```

### 6. Flash to Device

Find your serial port first:

```bash
# On macOS, list available ports
ls -la /dev/cu.*

# Typical ports:
# /dev/cu.usbserial-0001
# /dev/cu.USBSERIAL
# /dev/cu.usbmodem*
```

Flash the project:

```bash
# Flash and monitor (replace with your port)
idf.py -p /dev/cu.usbserial-0001 flash monitor

# Or just flash without monitoring
idf.py -p /dev/cu.usbserial-0001 flash

# Just monitor (if already flashed)
idf.py -p /dev/cu.usbserial-0001 monitor
```

### 7. Expected Output

When the system starts, you should see:

```
I (0) cpu_start: Starting scheduler on APP CPU.
I (332) Main: Bird feeder system starting
I (332) Main: ESP32-S3 Chip Revision: X
I (332) Main: XXMB Embedded Flash
I (342) WeightSensor: Initializing weight sensor system
I (342) WeightSensor: Using eFuse calibration for ADC (or similar)
I (352) WeightSensor: Weight sensor initialization complete
I (357) WeightSensor: Starting weight sensor system
I (362) WeightSensor: System startup complete, waiting for interrupt trigger
I (372) Main: System initialization complete, waiting for birds...
```

## Configuration Guide

### Adjusting Hardware Pins

Edit `main/include/bird_feeder_config.h`:

```c
// Change these to match your wiring
#define WEIGHT_SENSOR_ADC_CHANNEL   ADC_CHANNEL_6  // GPIO34
#define WEIGHT_TRIGGER_GPIO         GPIO_NUM_35    // Your trigger pin
#define WEIGHT_SENSOR_POWER_GPIO    GPIO_NUM_36    // Optional
```

### Adjusting Weight Thresholds

For different bird species, adjust in config:

```c
// For smaller birds (sparrows, finches)
#define WEIGHT_MIN_THRESHOLD_G      20.0f
#define WEIGHT_MAX_THRESHOLD_G      35.0f

// For medium birds (robins, jays)
#define WEIGHT_MIN_THRESHOLD_G      35.0f
#define WEIGHT_MAX_THRESHOLD_G      55.0f

// For larger birds (pigeons, crows)
#define WEIGHT_MIN_THRESHOLD_G      55.0f
#define WEIGHT_MAX_THRESHOLD_G      85.0f
```

### Adjusting Measurement Interval

```c
// Faster measurements (for energetic birds)
#define MEASUREMENT_INTERVAL_MS     2000   // 2 seconds

// Standard measurement
#define MEASUREMENT_INTERVAL_MS     5000   // 5 seconds

// Slower measurements (save power)
#define MEASUREMENT_INTERVAL_MS     10000  // 10 seconds
```

### Adjusting Power Timeout

```c
// Wake up quickly if bird is near
#define DEEP_SLEEP_TIMEOUT_MS       (5 * 60 * 1000)  // 5 minutes

// Standard timeout
#define DEEP_SLEEP_TIMEOUT_MS       (30 * 60 * 1000) // 30 minutes

// Very long timeout
#define DEEP_SLEEP_TIMEOUT_MS       (2 * 60 * 60 * 1000) // 2 hours
```

## Advanced Configuration

### Using menuconfig

For more detailed configuration:

```bash
idf.py menuconfig
```

Navigate to:
- **Component config → Log output**: Adjust logging level
- **Component config → FreeRTOS**: Adjust task scheduler
- **Component config → ADC**: Fine-tune ADC settings
- **Component config → Power Management**: Configure power saving

### Important menuconfig Options to Check

```
Component config → Log output → Default log verbosity → Info/Debug
Component config → power Management → Enable power management → ON
Component config → FreeRTOS → Enable tickless idle → ON
```

## Debugging

### Increase Log Output

Modify `main/main.c` after initialization:

```c
// Set log levels
esp_log_level_set("*", ESP_LOG_DEBUG);
esp_log_level_set(TAG, ESP_LOG_DEBUG);
esp_log_level_set("WeightSensor", ESP_LOG_DEBUG);
```

### Monitor Serial Output

While monitoring, press:
- `Ctrl+]` to exit monitor
- `Ctrl+T` then `A` to reset board
- `Ctrl+T` then `H` for help

### Generate Build Report

```bash
# Show build size information
idf.py size

# Show detailed memory usage
idf.py size-components

# Show what's in the binary
idf.py size-files
```

## Troubleshooting Build Issues

### "ESP-IDF environment not found"

```bash
# Make sure to source esp-idf
source ~/esp/esp-idf-v5.5.1/export.sh

# Or add to ~/.zshrc or ~/.bash_profile
echo 'source ~/esp/esp-idf-v5.5.1/export.sh' >> ~/.zshrc
```

### "Target not set"

```bash
idf.py set-target esp32s3
```

### Clean Build

```bash
# Remove build directory and rebuild
rm -rf build sdkconfig
idf.py build
```

### Get Full Build Output

```bash
idf.py build -v --log-level=DEBUG
```

## First Time Setup Checklist

- [ ] ESP-IDF v5.5.1 installed
- [ ] Project target set to esp32s3
- [ ] Project builds successfully
- [ ] Serial port identified
- [ ] Project flashed to device
- [ ] Serial monitor showing boot messages
- [ ] Weight sensor initialized without errors
- [ ] System waiting for triggers

## File Organization for Daily Development

```bash
# Quick aliases for development
alias biof='cd /Users/maile/bird_feeder'
alias biobuild='idf.py build'
alias bioflash='idf.py -p /dev/cu.usbserial-0001 flash'
alias biomonitor='idf.py -p /dev/cu.usbserial-0001 monitor'
alias biofm='idf.py -p /dev/cu.usbserial-0001 flash monitor'
```

Add to `~/.zshrc`:

```bash
alias biof='cd /Users/maile/bird_feeder'
alias biobuild='idf.py build'
alias bioflash='idf.py -p /dev/cu.usbserial-0001 flash'
alias biomonitor='idf.py -p /dev/cu.usbserial-0001 monitor'
alias biofm='idf.py -p /dev/cu.usbserial-0001 flash monitor'
```

## Next Steps After Build

1. **Calibrate the Sensor**:
   - Empty the feeder (set tare)
   - Place known weight (e.g., 50g)
   - Run calibration routine

2. **Test Edge Cases**:
   - Test false trigger prevention
   - Monitor power consumption
   - Verify deep sleep behavior

3. **Integrate with Application**:
   - Implement MQTT/WiFi communication
   - Add cloud data logging
   - Create mobile app interface

## Performance Tips

### Optimize Build Time

```bash
# Use parallel compilation
idf.py -j4 build  # 4 parallel jobs
```

### Reduce Binary Size

```bash
# Strip unnecessary components
idf.py menuconfig
# Navigate to: Component config → Component → [Disable unused components]
```

### Monitor Resource Usage

```bash
# Check memory usage
idf.py size-components
```

## Support and Documentation

- [ESP-IDF Documentation](https://docs.espressif.com/projects/esp-idf/en/v5.5.1/esp32s3/)
- [ESP32-S3 Datasheet](https://www.espressif.com/sites/default/files/documentation/esp32-s3_datasheet_en.pdf)
- [ESP-IDF API Reference](https://docs.espressif.com/projects/esp-idf/en/v5.5.1/esp32s3/api-reference/index.html)
