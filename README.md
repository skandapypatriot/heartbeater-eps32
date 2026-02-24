# ESP32 Heart Rate Monitor

A real-time heart rate monitoring system using ESP32 microcontroller that reads pulse data from a MAX30105 sensor and displays it on an OLED screen. Data is transmitted to Firebase Realtime Database via WiFi with local RAM buffering for offline resilience.

---

## 📋 Project Overview

- **Microcontroller**: ESP32 (ESP32-DevKitC)
- **Real-time Monitoring**: Continuous heart rate detection and BPM calculation
- **Cloud Integration**: Firebase Realtime Database connectivity
- **Offline Support**: Local RAM buffer stores up to 50 readings when offline
- **User Display**: 128x64 OLED display showing BPM, status, and WiFi info
- **Emergency Detection**: Automatic alerts for abnormal BPM readings (< 50 or > 120 BPM)

---

## 🔧 Hardware Requirements

### Core Components

| Component | Model | Purpose |
|-----------|-------|---------|
| Microcontroller | ESP32-DevKitC | Main processor |
| Heart Rate Sensor | SparkFun MAX30105 | Pulse detection via IR LEDs |
| Display | SSD1306 OLED | 128x64 I2C display |
| **Expansion Board** | MAX30105 Breakout | Includes heart rate & SpO2 optics |

### Sensors Used

**SparkFun MAX30105 Pulse Oximeter & Heart Rate Sensor**
- Integrated PD + 2× LEDs in one sensor
- Environmental light rejection
- Up to 1 MHz high-frequency ADC sampling
- 5mm optical depth detection
- I2C Interface (0x57 default address)

**Adafruit SSD1306 OLED Display**
- 128×64 pixel monochrome display
- I2C communication
- Low power consumption

---

## ⚡ Wiring Diagram

### I2C Bus Configuration

```
ESP32 Pin        |    Sensor/Module       |  Wire Color
----------------------------------------
GND (Pin GND)    |    GND / GND           |  Black
3V3 (Pin 3V3)    |    VCC / +5V*          |  Red
GPIO 21 (SDA)    |    SDA / SDA           |  Green
GPIO 22 (SCL)    |    SCL / SCL           |  Yellow
```

*Note: The MAX30105 and SSD1306 both operate on same I2C bus (addresses: 0x57 for MAX30105, 0x3C for SSD1306)

### Detailed Wiring

#### MAX30105 Sensor Breakout Board
```
MAX30105 Pin    →    ESP32 Pin
─────────────────────────────
GND             →    GND
VCC             →    3V3
SDA             →    GPIO 21
SCL             →    GPIO 22
INT (optional)  →    Not connected
```

#### SSD1306 OLED Display
```
OLED Pin        →    ESP32 Pin
─────────────────────────────
GND             →    GND
VCC             →    3V3
SDA             →    GPIO 21 (shared I2C)
SCL             →    GPIO 22 (shared I2C)
```

### I2C Bus Details
- **I2C Wire 0**: MAX30105 Sensor (Primary I2C)
  - SDA: GPIO 21
  - SCL: GPIO 22
  - Speed: 400 kHz
  
- **I2C Wire 1**: SSD1306 OLED Display (Secondary I2C)
  - SDA: GPIO 21 (shared)
  - SCL: GPIO 22 (shared)
  - Speed: 100 kHz

---

## 🛠️ Installation & Setup

### Prerequisites
- PlatformIO Core or VS Code with PlatformIO extension installed
- Python 3.x
- USB-to-Serial driver compatible with ESP32
- WiFi credentials and Firebase Realtime Database URL

### Step 1: Clone/Setup Project

```bash
cd esp_dev_board
```

### Step 2: Configure WiFi & Firebase

Edit `src/main.cpp` and update:

```cpp
/* WiFi Configuration */
const char* ssid = "YOUR_WIFI_SSID";
const char* password = "YOUR_WIFI_PASSWORD";

/* Firebase Configuration */
const char* firebase = "https://YOUR_PROJECT.firebaseio.com/device01.json";
```

### Step 3: PlatformIO Build & Upload

```bash
# Install dependencies & build
pio run

# Build and upload to device
pio run -t upload

# Monitor serial output
pio device monitor --baud 115200
```

Or use VS Code:
- Click **Upload** button in PlatformIO sidebar
- Use **Monitor** for serial debugging

### Step 4: Initial Testing
1. Power on ESP32 via USB
2. Check serial output for initialization messages
3. Verify "System Ready!" message
4. Place finger on MAX30105 sensor
5. Monitor BPM reading on OLED display

---

## 🚨 Troubleshooting

### Issue: "MAX30105 not found!" on startup

**Symptoms**: OLED shows "Sensor Error! Check wiring: SDA=21 SCL=22"

**Causes & Solutions**:
- [ ] Check I2C wiring (GPIO 21 = SDA, GPIO 22 = SCL)
- [ ] Verify 3.3V power supply to sensor (use multi-meter)
- [ ] Try different I2C address: Change `Wire.begin(21, 22)` scans
- [ ] Check for loose connections on breadboard
- [ ] Test with PlatformIO I2C scanner

**I2C Scanner Code** (Debug):
```cpp
Wire.begin(21, 22);
for (uint8_t i = 0; i < 128; i++) {
  Wire.beginTransmission(i);
  if (!Wire.endTransmission()) {
    Serial.print("Device found at 0x");
    Serial.println(i, HEX);
  }
}
```

---

### Issue: No BPM reading (sensor detects finger but no BPM value)

**Symptoms**: "Finger detected!" prints but BPM stays 0

**Causes & Solutions**:
- [ ] Hold finger steadily on sensor for 2-3 seconds
- [ ] Ensure finger completely covers sensor lens
- [ ] Check finger placement (should press lightly, not hard)
- [ ] Replace batteries if powered externally
- [ ] Verify sensor.setup() parameters in code
- [ ] Check serial monitor for delta time errors

---

### Issue: WiFi connects but Firebase data not received

**Symptoms**: Serial shows "Connected" but no data in Firebase console

**Causes & Solutions**:
- [ ] Verify Firebase URL is correct and accessible
- [ ] Check WiFi signal strength (RSSI shown in serial monitor)
- [ ] Verify WiFi has internet access (not captive portal)
- [ ] Check Firebase authentication rules allow writes
- [ ] Monitor serial output for HTTP response codes
- [ ] Verify device01.json path exists in Firebase

**Test WiFi Connection**:
```bash
pio device monitor  # Look for "[WiFi] ✓ Connected!" and IP address
```

---

### Issue: OLED display shows nothing or partial text

**Symptoms**: Black screen or garbled characters on OLED

**Causes & Solutions**:
- [ ] Verify I2C connection (GPIO 21 SDA, GPIO 22 SCL)
- [ ] Check for pull-up resistors (should be on breakout board)
- [ ] Ensure 3.3V power to display module
- [ ] Try rotating display 180°: Add `display.setRotation(2);`
- [ ] Verify display I2C address is 0x3C (run I2C scanner)
- [ ] Check for conflicting I2C devices

---

### Issue: Finger detection inconsistent

**Symptoms**: Frequent "Finger removed" messages despite finger on sensor

**Causes & Solutions**:
- [ ] Clean sensor lens (use dry cloth gently)
- [ ] Ensure stable finger contact (not tapping)
- [ ] Verify LED brightness (check sensor setup parameters)
- [ ] Reduce `irValue < 50000` threshold in code for sensitive sensors
- [ ] Check for ambient light (cover sensor area)

---

### Issue: Sketchy/unreliable BPM readings

**Symptoms**: BPM values fluctuate wildly or show impossible values

**Causes & Solutions**:
- [ ] Check physical sensor contact quality
- [ ] Verify I2C bus speed (400 kHz for sensor, 100 kHz for display)
- [ ] Adjust EMA smoothing factor: `float emaAlpha = 0.6f;`
  - Lower value (0.3) = more smoothing but delayed
  - Higher value (0.8) = faster response but noisier
- [ ] Verify BPM thresholds (currently 50-120 BPM)
- [ ] Check power supply stability (use separate USB hub if weak)

---

## 📊 PlatformIO Configuration & Testing

### Platform Specifications

```ini
[env:esp32dev]
platform = espressif32
board = esp32dev
framework = arduino
monitor_speed = 115200
upload_speed = 921600
```

### Serial Monitor Output Example

```
[Sensor] ✓ MAX30105 detected
[WiFi] ✓ Connected!
[WiFi] IP Address: 192.168.1.100
[TIME] ✓ Time synced successfully!
[Sensor] Finger detected!
[Sensor] IR Value: 125000
[BPM] Heart Rate: 72
[Firebase] ✓ Data sent successfully
```

### Testing Procedures

#### 1. Hardware Verification
```bash
pio run --target clean
pio run
pio run -t upload
pio device monitor
```

#### 2. Serial Debugging
- Default baud rate: **115200**
- Look for initialization messages prefixed with `[Sensor]`, `[WiFi]`, `[Firebase]`

#### 3. Upload Speed Tuning
```bash
# For stable uploads, use lower speed if needed:
pio run -t upload --upload-speed=460800
```

#### 4. Library Management
```bash
# Update all libraries to latest compatible versions
pio lib update

# Install specific versions if needed
pio lib install "sparkfun/SparkFun MAX3010x Pulse and Proximity Sensor Library@1.1.1"
```

### Memory Usage Tips
- RAM Buffer: 50 entries × ~12 bytes = ~600 bytes
- Monitor free heap: `Serial.print(ESP.getFreeHeap());`

---

## 📡 Expansion Board Specifications

### MAX30105 Breakout Board Features

- **Integrated Optics**:
  - 2× Red LEDs (660 nm wavelength)
  - 1× Infrared LED (880 nm wavelength)  
  - 1× Photodiode detector
  
- **Power Requirements**:
  - Operating voltage: 1.8V - 5.5V
  - ESP32 typically provides 3.3V via 3V3 pin
  - Typical current: 10-20 mA during operation

- **Communication**:
  - I2C interface (two-wire protocol)
  - Default I2C address: 0x57
  - Configurable address via ADDR pin: 0x57 (default) or 0x56

- **Sampling**:
  - ADC Resolution: 18-bit or 16-bit selectable
  - Sampling rates: 50 Hz to 1000 Hz
  - Current PlatformIO config: 400 kHz I2C bus speed

---

## 📝 Key Software Features

### BPM Calculation Algorithm
- **Exponential Moving Average (EMA)** for smoothing
- **Delta tolerance filtering** to reject noise
- **Configurable thresholds**: 50-120 BPM normal range
- Emergency flag triggers outside this range

### Data Storage
- **Local RAM Buffer**: Stores 50 readings (timestamp, BPM, emergency status)
- **Automatic flush**: Sends buffered data when WiFi reconnects
- **Fallback**: Uses `millis()` uptime if NTP sync fails

### Network Features
- **WiFi reconnection**: Automatic retry every 30 seconds when disconnected
- **Timezone support**: IST (UTC+5:30) currently configured
- **Cloud sync**: HTTPS POST to Firebase Realtime Database

---

## 📚 Dependencies

All dependencies managed via PlatformIO `platformio.ini`:

```ini
lib_deps =
    sparkfun/SparkFun MAX3010x Pulse and Proximity Sensor Library
    adafruit/Adafruit SSD1306
    adafruit/Adafruit GFX Library
    WifiManager
```

---

## ⚙️ Performance Notes

- **Sensor Reading Rate**: ~100 readings/second from MAX30105
- **BPM Update Rate**: Every heartbeat detected
- **OLED Refresh Rate**: 900ms update interval
- **Firebase Upload Rate**: Every 5 seconds or when emergency state changes
- **Power Consumption**: ~80-150 mA during active operation

---

## 📞 Support & Debugging

**Common Serial Tags in Output**:
- `[Sensor]` - Heart rate sensor operations
- `[WiFi]` - WiFi connection status  
- `[Firebase]` - Cloud database operations
- `[TIME]` - NTP synchronization
- `[RAM]` - Local buffer management
- `[BPM]` - Heart rate calculations

Use these tags to filter serial monitor output for specific subsystem debugging.

---

**Last Updated**: 2026-02-24  
**Firmware Version**: 1.0  
**Compatible ESP32 Variants**: ESP32-DevKitC, ESP32-WROOM
