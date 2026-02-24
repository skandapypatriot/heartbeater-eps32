#include <Arduino.h>
#include <Wire.h>
#include <MAX30105.h>
#include <heartRate.h>
#include <Adafruit_GFX.h>
#include <Adafruit_SSD1306.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <time.h>
#define OLED_X_OFFSET 6   // try 2, 4, or 6 depending on your display
MAX30105 sensor;
TwoWire OLEDWire = TwoWire(1);
Adafruit_SSD1306 display(128, 64, &OLEDWire, -1, 100000UL, 100000UL);

/* --------- WIFI & FIREBASE --------- */
const char* ssid = "test1";
const char* password = "1234567890";
const char* firebase = "https://heartbeat-monitor-53668-default-rtdb.firebaseio.com/device01.json";

/* --------- TIME --------- */
const char* ntpServer = "pool.ntp.org";
const long  gmtOffset_sec = 19800;  // IST = UTC + 5:30 (5.5 hours = 19800 seconds)
const int   daylightOffset_sec = 0;
bool timeSynced = false;

/* --------- THRESHOLDS --------- */
#define BPM_LOW   50
#define BPM_HIGH  120

/* --------- RAM BUFFER --------- */
#define RAM_MAX 50

struct Data {
  unsigned long timestamp;
  int bpm;
  bool emergency;
};

Data ramBuf[RAM_MAX];
int ramCount = 0;
int totalSent = 0;

// --- Heart rate detection ---
// const byte RATE_SIZE = 3; // Removed for EMA
// byte rates[RATE_SIZE]; // Removed for EMA
// byte rateSpot = 0; // Removed for EMA
long lastBeat = 0;
float bpmAvg = 0.0f; // Changed to float for EMA
float emaAlpha = 0.6f; // EMA smoothing factor (increased from 0.3 to 0.5 for higher readings)
int lastValidBpm = 0;  // Store last valid BPM for continuous sending
bool fingerDetected = false;

// --- Scrolling display ---
// int scrollPos = 0;  // Removed - no longer scrolling
// unsigned long lastScrollTime = 0;  // Removed - no longer scrolling
// char scrollText[64] = "";  // Removed - no longer scrolling

// Adaptive filtering
long lastValidDelta = 0;
const float DELTA_TOLERANCE = 0.60;

/* --------- GET UNIX TIMESTAMP --------- */
unsigned long getTimestamp() {
  if (!timeSynced) {
    return millis() / 1000;
  }
  
  struct tm timeinfo;
  if (!getLocalTime(&timeinfo)) {
    return millis() / 1000;
  }
  
  return mktime(&timeinfo);
}

/* --------- SYNC TIME --------- */
void syncTime() {
  Serial.println("\n[TIME] Syncing with NTP server...");
  
  // Configure time with IST timezone
  configTime(gmtOffset_sec, daylightOffset_sec, ntpServer);
  
  struct tm timeinfo;
  int attempts = 0;
  
  Serial.print("[TIME] Waiting for NTP sync");
  while (!getLocalTime(&timeinfo) && attempts < 10) {  // Reduced attempts
    delay(100);
    Serial.print(".");
    attempts++;
  }
  Serial.println();
  
  if (attempts < 10) {
    timeSynced = true;
    
    char timeStr[64];
    strftime(timeStr, sizeof(timeStr), "%Y-%m-%d %H:%M:%S", &timeinfo);
    
    Serial.println("[TIME] ✓ Time synced successfully!");
    Serial.print("[TIME] Current time (IST): ");
    Serial.println(timeStr);
    Serial.print("[TIME] Unix timestamp: ");
    Serial.println(mktime(&timeinfo));
  } else {
    Serial.println("[TIME] ✗ Time sync failed!");
    Serial.println("[TIME] Using millis() as fallback");
    timeSynced = false;
  }
}

/* --------- WIFI --------- */
void connectWiFi() {
  Serial.println("\n[WiFi] Connecting to WiFi...");
  Serial.print("[WiFi] SSID: ");
  Serial.println(ssid);
  
  WiFi.mode(WIFI_STA);
  WiFi.disconnect();
  delay(100);
  
  WiFi.begin(ssid, password);
  
  Serial.print("[WiFi] Connecting");
  int timeout = 10;  // Reduced timeout for faster startup
  while (WiFi.status() != WL_CONNECTED && timeout-- > 0) {
    delay(100);
    Serial.print(".");
  }
  Serial.println();
  
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("[WiFi] ✓ Connected!");
    Serial.print("[WiFi] IP Address: ");
    Serial.println(WiFi.localIP());
    Serial.print("[WiFi] Signal Strength (RSSI): ");
    Serial.print(WiFi.RSSI());
    Serial.println(" dBm");
    
    // Sync time after WiFi connects
    delay(300);  // Give WiFi time to stabilize
    syncTime();
  } else {
    Serial.println("[WiFi] ✗ Connection failed!");
    Serial.print("[WiFi] Status code: ");
    Serial.println(WiFi.status());
    timeSynced = false;
  }
}

/* --------- EMERGENCY CHECK --------- */
bool isEmergency(int bpm) {
  return (bpm < BPM_LOW || bpm > BPM_HIGH);
}

/* --------- RAM STORE --------- */
void saveToRAM(Data d) {
  if (ramCount >= RAM_MAX) {
    Serial.println("[RAM] ⚠ Buffer full! Dropping oldest entry");
    for (int i = 0; i < RAM_MAX - 1; i++) {
      ramBuf[i] = ramBuf[i + 1];
    }
    ramCount = RAM_MAX - 1;
  }
  
  ramBuf[ramCount++] = d;
  Serial.print("[RAM] 💾 Saved (");
  Serial.print(ramCount);
  Serial.print("/");
  Serial.print(RAM_MAX);
  Serial.println(")");
}

/* --------- SEND TO CLOUD --------- */
bool sendData(Data d) {
  if (WiFi.status() != WL_CONNECTED) {
    Serial.println("[Firebase] ✗ WiFi not connected");
    return false;
  }
  
  Serial.println("[Firebase] Preparing to send...");
  
  HTTPClient http;
  http.begin(firebase);
  http.addHeader("Content-Type", "application/json");
  http.setTimeout(10000);  // Increased timeout

  // Format timestamp
  char timeStr[32];
  if (timeSynced) {
    time_t rawtime = d.timestamp;
    struct tm* timeinfo = localtime(&rawtime);
    strftime(timeStr, sizeof(timeStr), "%Y-%m-%d %H:%M:%S", timeinfo);
  } else {
    sprintf(timeStr, "uptime_%lu", d.timestamp);
  }

  // Build JSON
  String json = "{";
  json += "\"timestamp\":" + String(d.timestamp) + ",";
  json += "\"time\":\"" + String(timeStr) + "\",";
  json += "\"bpm\":" + String(d.bpm) + ",";
  json += "\"emergency\":" + String(d.emergency ? "true" : "false") + ",";
  json += "\"device\":\"ESP32_MAX30105\"";
  json += "}";

  Serial.print("[Firebase] JSON: ");
  Serial.println(json);
  Serial.print("[Firebase] Posting to: ");
  Serial.println(firebase);

  int code = http.POST(json);
  String response = http.getString();
  
  Serial.print("[Firebase] Response code: ");
  Serial.println(code);
  Serial.print("[Firebase] Response body: ");
  Serial.println(response);
  
  http.end();

  bool success = (code == 200);
  if (success) {
    Serial.println("[Firebase] ✓ Send successful!");
  } else {
    Serial.println("[Firebase] ✗ Send failed!");
  }
  
  return success;
}

/* --------- FLUSH RAM --------- */
void flushRAM() {
  if (ramCount == 0) return;
  
  Serial.print("[RAM] 📤 Flushing ");
  Serial.print(ramCount);
  Serial.println(" buffered entries...");
  
  int successCount = 0;
  for (int i = 0; i < ramCount; i++) {
    Serial.print("[RAM] Sending entry ");
    Serial.print(i + 1);
    Serial.print("/");
    Serial.println(ramCount);
    
    if (sendData(ramBuf[i])) {
      successCount++;
      delay(200);  // Delay between sends
    } else {
      Serial.print("[RAM] ⚠ Flush stopped at entry ");
      Serial.println(i + 1);
      
      // Shift remaining items to front
      for (int j = i; j < ramCount; j++) {
        ramBuf[j - i] = ramBuf[j];
      }
      ramCount -= i;
      
      Serial.print("[RAM] Kept ");
      Serial.print(ramCount);
      Serial.println(" entries in buffer");
      return;
    }
  }
  
  ramCount = 0;
  totalSent += successCount;
  
  Serial.print("[RAM] ✓ Flushed ");
  Serial.print(successCount);
  Serial.println(" entries");
}

void updateOLED() {
    display.clearDisplay();
    display.setTextColor(SSD1306_WHITE);
    
    // Update status text
    static unsigned long lastTextUpdate = 0;
    static char statusText[17] = "Starting...";  // Initialize with starting message
    
    if (millis() - lastTextUpdate > 900 || lastTextUpdate == 0) {  // Update every 900ms or immediately
        lastTextUpdate = millis();
        
        if (timeSynced) {
            struct tm timeinfo;
            if (getLocalTime(&timeinfo)) {
                char timeStr[9];  // HH:MM:SS format
                strftime(timeStr, sizeof(timeStr), "%H:%M:%S", &timeinfo);
                
                if (WiFi.status() == WL_CONNECTED) {
                    // Show time and SSID (use available space after time)
                    char ssidBuf[33];
                    
                    WiFi.SSID().toCharArray(ssidBuf, sizeof(ssidBuf));
                    const char* ssid = ssidBuf;
                    int timeLen = strlen(timeStr);  // "HH:MM:SS" = 8 chars
                    int availableSpace = 15 - timeLen;  // 16 total - 1 for space = 15, minus time
                    
                    char ssidDisplay[17];  // max possible
                    
                    if (strlen(ssid) <= availableSpace) {
                        // SSID fits completely
                        strcpy(ssidDisplay, ssid);
                    } else {
                        // Need to truncate - show as much as possible
                        int charsToShow = availableSpace - 3;  // leave room for "..."
                        if (charsToShow > 0) {
                            strncpy(ssidDisplay, ssid, charsToShow);
                            ssidDisplay[charsToShow] = '\0';
                            strcat(ssidDisplay, "...");
                        } else {
                            // Not enough space even for "...", just show what we can
                            strncpy(ssidDisplay, ssid, availableSpace);
                            ssidDisplay[availableSpace] = '\0';
                        }
                    }
                    
                    // Create status text with better spacing for short SSIDs
                    int ssidLen = strlen(ssidDisplay);
                    int totalLen = timeLen + 1 + ssidLen;  // time + space + ssid
                    int spacesToAdd = (totalLen < 16) ? (16 - totalLen) : 0;
                    
                    // Build the status text with proper spacing
                    strcpy(statusText, timeStr);
                    strcat(statusText, " ");
                    for (int i = 0; i < spacesToAdd; i++) {
                        strcat(statusText, " ");
                    }
                    strcat(statusText, ssidDisplay);
                } else {
                    // For "No WiFi" case, also add spacing
                    int timeLenLocal = strlen(timeStr);  // Define locally
                    int noWifiLen = strlen("No WiFi");
                    int totalLen = timeLenLocal + 1 + noWifiLen;
                    int spacesToAdd = (totalLen < 16) ? (16 - totalLen) : 0;
                    
                    strcpy(statusText, timeStr);
                    strcat(statusText, " ");
                    for (int i = 0; i < spacesToAdd; i++) {
                        strcat(statusText, " ");
                    }
                    strcat(statusText, "No WiFi");
                }
            }
        } else {
            // For "No Time Sync" case, center it or add spacing
            strcpy(statusText, "No Time Sync");
            int len = strlen(statusText);
            int spacesToAdd = (len < 16) ? (16 - len) : 0;
            for (int i = 0; i < spacesToAdd; i++) {
                strcat(statusText, " ");
            }
        }
        
        // Pad with spaces to meet 16 character requirement
        int len = strlen(statusText);
        while (len < 16) {
            statusText[len++] = ' ';
        }
        statusText[16] = '\0';
    }
    
    // Display static status text
    display.setCursor(0 + OLED_X_OFFSET, 0);
    display.print(statusText);

    if (!fingerDetected) {
        display.setTextSize(1);
        // Center "DISCONNECTED" with spacing
        char disconnectMsg[17] = "  DISCONNECTED  ";  // Pre-spaced for centering
        display.setCursor(0 + OLED_X_OFFSET, 30);
        display.print(disconnectMsg);
    } else if (bpmAvg == 0) {
        display.setTextSize(1);
        // Center "Calculating..." with spacing
        char calcMsg[17] = " Calculating... ";  // Pre-spaced for centering
        display.setCursor(0 + OLED_X_OFFSET, 30);
        display.print(calcMsg);
    } else {
        // BPM display - round to nearest integer for clean display
        int displayBPM = round(bpmAvg);
        
        display.setTextSize(3);
        display.setCursor(20 + OLED_X_OFFSET, 12);  // Moved up from 15 to 12
        // Ensure clean integer display without decimals
        char bpmStr[4];
        sprintf(bpmStr, "%d", displayBPM);
        display.print(bpmStr);
        display.setTextSize(1);
        display.setCursor(90 + OLED_X_OFFSET, 22);  // Adjusted BPM label position
        display.print("BPM");
        
        // Emergency indicator
        if (isEmergency(displayBPM)) {
            display.setTextSize(1);
            // Center "ALERT!" with spacing
            char alertMsg[17] = "    ALERT!     ";  // Pre-spaced for centering
            display.setCursor(0 + OLED_X_OFFSET, 37);
            display.print(alertMsg);
        } else {
            display.fillCircle(110 + OLED_X_OFFSET, 12, 3, SSD1306_WHITE);  // Adjusted circle position
        }
    }

    // Buffer and sent count (bottom) - formatted to fill width
    display.setTextSize(1);
    char bottomLine[17];
    sprintf(bottomLine, "Buf:%d     Sent:%d", ramCount, totalSent);
    
    // Pad to 16 characters if needed
    int bottomLen = strlen(bottomLine);
    while (bottomLen < 16) {
        bottomLine[bottomLen++] = ' ';
    }
    bottomLine[16] = '\0';
    
    display.setCursor(0 + OLED_X_OFFSET, 56);
    display.print(bottomLine);
    
    display.display();
}

void setup() {
    Serial.begin(115200);
    delay(100);  // Reduced from 2000ms to 500ms for faster startup
    
    Serial.println("\n\n================================");
    Serial.println("MAX30105 Heart Rate Monitor");
    Serial.println("with Firebase & Time Sync");
    Serial.println("================================\n");
    
    // Initialize OLED
    Serial.println("[OLED] Initializing display...");
    OLEDWire.begin(25, 26);
    
    if (!display.begin(SSD1306_SWITCHCAPVCC, 0x3C)) {
        Serial.println("[OLED] ✗ Failed to initialize!");
        while (1);
    }
    
    
    Serial.println("[OLED] ✓ Display initialized");
    
    display.clearDisplay();
    display.setTextSize(1);
    display.setTextColor(SSD1306_WHITE);
    display.setCursor(0, 0);
    display.println("Heart Monitor");
    display.println("Starting...");
    display.display();
    
    // Initialize MAX30105
    Serial.println("[Sensor] Initializing MAX30105...");
    Wire.begin(21, 22);
    
    if (!sensor.begin(Wire, 400000)) {
        Serial.println("[Sensor] ✗ MAX30105 not found!");
        display.clearDisplay();
        display.setCursor(0, 0);
        display.println("Sensor Error!");
        display.println("Check wiring:");
        display.println("SDA=21 SCL=22");
        display.display();
        while (1);
    }
    
    Serial.println("[Sensor] ✓ MAX30105 detected");
    sensor.setup(0x2F, 4, 2, 200, 411, 4096);
    
    // Initialize EMA
    bpmAvg = 0.0f;
    
    // Connect WiFi
    connectWiFi();
    
    updateOLED();
    
    Serial.println("\n================================");
    Serial.println("System Ready!");
    Serial.println("Place finger on sensor...");
    Serial.println("================================\n");
}

void loop() {
    static unsigned long lastSendTime = 0;
    static unsigned long lastReconnectAttempt = 0;
    static unsigned long lastOLEDUpdate = 0;
    static int readingsCount = 0;  // Count BPM readings to skip first few
    static int reading_count_Avg = 0;
    int readings[5];
    int reading_count = 0;
    int reading_avg = 75;
    
    long irValue = sensor.getIR();

    // Update OLED every 1000ms
    if (millis() - lastOLEDUpdate >= 900) {
        lastOLEDUpdate = millis();
        updateOLED();
    }

    // Finger detection
    if (irValue < 50000) {
        if (fingerDetected) {
            Serial.println("\n[Sensor] Finger removed");
            fingerDetected = false;
            bpmAvg = 0;
            lastValidBpm = 0;  // Reset last valid BPM
            lastValidDelta = 0;
            readingsCount = 0; // Reset readings counter
       
        }
        
        // Try WiFi reconnect every 30 seconds when disconnected
        if (WiFi.status() != WL_CONNECTED && 
            millis() - lastReconnectAttempt > 3000) {
            lastReconnectAttempt = millis();
            Serial.println("\n[WiFi] Attempting reconnection...");
            connectWiFi();
        }
        
        delay(100);
        return;
    } else {
        if (!fingerDetected) {
            Serial.println("\n[Sensor] Finger detected!");
            Serial.print("[Sensor] IR Value: ");
            Serial.println(irValue);
            fingerDetected = true;
            // updateOLED(); // Removed: OLED now updates every 1000ms
        }
    }

    // Heart beat detection
    if (checkForBeat(irValue)) {
        long delta = millis() - lastBeat;
        lastBeat = millis();

        bool isValid = false;
        
        if (lastValidDelta == 0) {
            if (delta > 300 && delta < 2000) {
                isValid = true;
            }
        } else {
            long minDelta = lastValidDelta * (1.0 - DELTA_TOLERANCE);
            long maxDelta = lastValidDelta * (1.0 + DELTA_TOLERANCE);
            
            if (delta >= minDelta && delta <= maxDelta) {
                isValid = true;
            } else if (delta > 300 && delta < 2000) {
                isValid = true;
            }
        }

        if (isValid) {
            long bpmRaw = 60000 / delta;
            
            // Apply calibration factor for more accurate readings
            bpmRaw = round(bpmRaw * 1.10f); // 55% calibration increase
            Serial.println(bpmRaw);
            if (bpmRaw >= 30 && bpmRaw <= 200) {
                lastValidDelta = delta;
                
                // Exponential Moving Average for stable but responsive BPM
                if (bpmAvg == 0.0f) {
                    // First valid reading - use a more stable alpha for initial readings
                    bpmAvg = (float)bpmRaw;
                    readingsCount = 1;
                } else {
                    // Use higher alpha (more stable) for first few readings
                    float currentAlpha = (readingsCount < 5) ? 0.2f : emaAlpha;
                    // Apply EMA: new_avg = alpha * current + (1-alpha) * previous_avg
                    bpmAvg = currentAlpha * (float)bpmRaw + (1.0f - currentAlpha) * bpmAvg;
                    readingsCount++;
                
                }
                
                // Convert back to int for compatibility
                int bpmAvgInt = round(bpmAvg);
                
                
                    lastValidBpm = bpmAvgInt;  // Update last valid BPM
                    Serial.print("[BPM] Current: ");
                    // if (reading_count < 5){
                    //     readings[reading_count]=lastValidBpm;
                    //     reading_count++;
                    // }
                    // else{
                    //         int total = 0;
                    //         for (int i = 0;i<5;i++){
                    //             total += readings[i];
                    //         }
                    //         int avg = (int) total / 5;
                    //         reading_avg = avg;
                    //         if (lastValidBpm > avg+40){
                    //             lastValidBpm -= lastValidBpm / avg * 100;
                    //         }
                    //     if (lastValidBpm > avg-40){
                    //             lastValidBpm = lastValidBpm / avg * 100;
                    //         }


                    
                    // }
                
                

            }
        }
    }

    // Send to Firebase every 7 seconds if we have a valid BPM (skip first 5 readings)
if (lastValidBpm > 0 && readingsCount >= 5 && millis() - lastSendTime > 7000) {
        lastSendTime = millis();
        
        unsigned long timestamp = getTimestamp();
        bool em = isEmergency(lastValidBpm);
        Data d = { timestamp, lastValidBpm, em };

        Serial.println("\n=== Sending Data to Firebase ===");
        Serial.print("BPM: ");
        Serial.print(lastValidBpm);
        if (em) {
            Serial.print(" 🚨 EMERGENCY");
        }
        Serial.println();

        bool wifiConnected = (WiFi.status() == WL_CONNECTED);

        if (wifiConnected) {
            // Flush buffered data first
            if (ramCount > 0) {
                flushRAM();
            }

            // Send current reading
            if (!sendData(d)) {
                Serial.println("[Firebase] ⚠ Send failed, buffering...");
                saveToRAM(d);
            } else {
                totalSent++;
                Serial.print("[Firebase] 📊 Total sent: ");
                Serial.println(totalSent);
            }
        } else {
            Serial.println("[WiFi] ⚠ Not connected, buffering data");
            saveToRAM(d);
        }
        
        Serial.println("================================\n");
    }
        delay(20);

}