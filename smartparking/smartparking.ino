/*******************************************************************************
 * SMART PARKING SYSTEM - ESP32 FreeRTOS Edition
 * ==============================================================================
 * Platform:    ESP32 Dev Module (38-pin)
 * Framework:   Arduino Core for ESP32 + FreeRTOS
 * Description: Hệ thống bãi đỗ xe thông minh sử dụng RFID, servo, IR sensors,
 *              LCD I2C, PCF8575 I/O expander, WiFi HTTP client/server.
 *              Tận dụng dual-core ESP32 với FreeRTOS tasks chuyên biệt.
 *
 * Core Assignment:
 *   Core 0: Network tasks (WiFi, HTTP, TCP) - tránh block WiFi stack
 *   Core 1: Hardware I/O tasks (Sensor, RFID, Servo, LCD)
 *
 * Libraries Required:
 *   - MFRC522 (by GithubCommunity)
 *   - LiquidCrystal_I2C (by Frank de Brabander)
 *   - PCF8575 (by xreef)
 *   - ESP32Servo (by Kevin Harrington)
 *   - ArduinoJson (by Benoit Blanchon, v6.x)
 *
 * Author:      Smart Parking Team
 * Version:     2.0.0
 * Date:        2026-04-03
 ******************************************************************************/

#include <Arduino.h>
#include <Wire.h>
#include <SPI.h>
#include <WiFi.h>
#include <HTTPClient.h>
#include <ArduinoJson.h>
#include <MFRC522.h>
#include <LiquidCrystal_I2C.h>
#include <PCF8575.h>
#include <ESP32Servo.h>
#include "esp_task_wdt.h"

/* =============================================================================
 * PIN DEFINITIONS - ESP32 38-pin Dev Module
 * ===========================================================================*/

// --- SPI: RFID RC522 ---
#define PIN_RFID_SS     5     // SDA/SS
#define PIN_RFID_RST    4     // RST
#define PIN_RFID_SCK    18    // SCK  (VSPI default)
#define PIN_RFID_MOSI   23    // MOSI (VSPI default)
#define PIN_RFID_MISO   19    // MISO (VSPI default)

// --- I2C: LCD + PCF8575 (shared bus) ---
#define PIN_I2C_SDA     21
#define PIN_I2C_SCL     22

// --- Servo PWM ---
#define PIN_SERVO_ENTRY 25    // Servo cổng vào
#define PIN_SERVO_EXIT  26    // Servo cổng ra

// --- PCF8575 Pin Map (P0-P15) ---
#define PCF_IR_ENTRY    2     // P2 - IR cổng vào (theo code gốc PIN_IR_VAO=2)
#define PCF_IR_EXIT     1     // P1 - IR cổng ra
#define PCF_SLOT1       3     // P3 - Slot 1
#define PCF_SLOT2       4     // P4 - Slot 2
#define PCF_SLOT3       5     // P5 - Slot 3
#define PCF_SLOT4       6     // P6 - Slot 4

// --- I2C Addresses ---
#define LCD_ADDR        0x27
#define PCF_ADDR        0x24

/* =============================================================================
 * SYSTEM CONSTANTS
 * ===========================================================================*/
#define TOTAL_SLOTS         4
#define WIFI_CONNECT_TIMEOUT_MS   10000
#define HTTP_TIMEOUT_MS           5000
#define HTTP_MAX_RETRIES          3
#define RFID_SCAN_TIMEOUT_MS      7000
#define GATE_OPEN_DURATION_MS     3000
#define SENSOR_READ_INTERVAL_MS   200
#define SENSOR_UPLOAD_INTERVAL_MS 2000
#define GATE_CMD_POLL_INTERVAL_MS 1000
#define WATCHDOG_TIMEOUT_S        30
#define I2C_MUTEX_TIMEOUT_MS      200
#define SERVO_OPEN_ANGLE          0
#define SERVO_CLOSE_ANGLE         90

// --- Task Stack Sizes (bytes) ---
#define STACK_SENSOR        3072
#define STACK_RFID          4096
#define STACK_GATE          3072
#define STACK_LCD           3072
#define STACK_NETWORK       8192
#define STACK_GAS_MONITOR   4096

// --- Task Priorities (higher = more important) ---
#define PRIO_SENSOR         4
#define PRIO_RFID           3
#define PRIO_GATE           5
#define PRIO_LCD            2
#define PRIO_NETWORK        3
#define PRIO_GAS_MONITOR    5

// --- Queue Sizes ---
#define QUEUE_LCD_SIZE      8
#define QUEUE_RFID_SIZE     4
#define QUEUE_GATE_SIZE     4
#define QUEUE_SENSOR_SIZE   4

// --- Event Group Bits ---
#define EVT_GAS_ALERT       (1 << 0)
#define EVT_WIFI_CONNECTED  (1 << 1)
#define EVT_SERVER_OK       (1 << 2)
#define EVT_ENTRY_DETECTED  (1 << 3)
#define EVT_EXIT_DETECTED   (1 << 4)
#define EVT_SENSOR_CHANGED  (1 << 5)
#define EVT_RFID_PROCESSED  (1 << 6)
#define EVT_RFID_SCAN_REQ   (1 << 7)   // Yêu cầu quét thẻ đăng ký từ Web

/* =============================================================================
 * WIFI & SERVER CONFIGURATION
 * ===========================================================================*/
const char* WIFI_SSID     = "Galaxy A55";
const char* WIFI_PASSWORD = "lephuduy";
const char* SERVER_URL    = "http://10.120.196.44:8080";
const char* DEVICE_ID     = "ESP32_GATE_01";
const char* DEVICE_SECRET = "CHANGE_ME_STRONG_SECRET";
const char* BUZZER_IP     = "192.168.0.118";
const uint16_t BUZZER_PORT = 8080;
const uint16_t GAS_SERVER_PORT = 8081;

/* =============================================================================
 * ENUMS & STRUCTS
 * ===========================================================================*/

// Loại lệnh điều khiển cổng
typedef enum {
  GATE_CMD_NONE = 0,
  GATE_CMD_OPEN_ENTRY,
  GATE_CMD_CLOSE_ENTRY,
  GATE_CMD_OPEN_EXIT,
  GATE_CMD_CLOSE_EXIT
} GateCommand_t;

// Thông điệp hiển thị LCD
typedef struct {
  char line1[17];   // 16 chars + null
  char line2[17];
  uint8_t priority; // 0=normal, 1=high (gas alert)
} LcdMessage_t;

// Dữ liệu cảm biến
typedef struct {
  bool slots[TOTAL_SLOTS];  // true = có xe (occupied)
  bool irEntry;             // true = có vật cản
  bool irExit;
  int  occupiedCount;
} SensorData_t;

// Kết quả quét RFID
typedef struct {
  char uid[21];     // Max 20 chars UID + null
  bool isEntry;     // true = xe vào, false = xe ra
  bool isRegister;  // true = quét để đăng ký thẻ mới từ Web
} RfidEvent_t;

// Lệnh buzzer
typedef enum {
  BUZZER_SUCCESS = 0,
  BUZZER_ERROR,
  BUZZER_FULL
} BuzzerCmd_t;

/* =============================================================================
 * HARDWARE OBJECTS
 * ===========================================================================*/
MFRC522          rfid(PIN_RFID_SS, PIN_RFID_RST);
LiquidCrystal_I2C lcd(LCD_ADDR, 16, 2);
PCF8575          pcf(PCF_ADDR);
Servo            servoEntry;
Servo            servoExit;
WiFiServer       gasServer(GAS_SERVER_PORT);

/* =============================================================================
 * FREERTOS HANDLES
 * ===========================================================================*/

// Task handles
TaskHandle_t hTaskSensor     = NULL;
TaskHandle_t hTaskRfid       = NULL;
TaskHandle_t hTaskGate       = NULL;
TaskHandle_t hTaskLcd        = NULL;
TaskHandle_t hTaskNetwork    = NULL;
TaskHandle_t hTaskGasMonitor = NULL;

// Queue handles
QueueHandle_t xQueueLcd      = NULL;
QueueHandle_t xQueueRfid     = NULL;
QueueHandle_t xQueueGate     = NULL;
QueueHandle_t xQueueSensor   = NULL;

// Mutex handles
SemaphoreHandle_t xMutexI2C    = NULL;
SemaphoreHandle_t xMutexSPI    = NULL;
SemaphoreHandle_t xMutexSerial = NULL;

// Event Group
EventGroupHandle_t xEventGroup = NULL;

// Software Timers
TimerHandle_t xTimerSensorUpload = NULL;
TimerHandle_t xTimerGateCheck    = NULL;

/* =============================================================================
 * SHARED STATE (protected by mutexes/queues)
 * ===========================================================================*/
static volatile SensorData_t g_sensorData;
static volatile bool g_gasAlert = false;
static String g_accessToken = "";
static unsigned long g_tokenExpiryMs = 0;

/* RFID validation result from network task */
static volatile bool g_rfidValid = false;       // true if server says card is valid
static volatile bool g_rfidIsExit = false;       // true if server says this is an exit event

/* Critical section spinlock for shared sensor data */
static portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;

/* =============================================================================
 * THREAD-SAFE LOGGING
 * ===========================================================================*/
#define LOG(fmt, ...) do { \
  if (xSemaphoreTake(xMutexSerial, pdMS_TO_TICKS(50))) { \
    Serial.printf("[%lu][C%d] " fmt "\n", millis(), xPortGetCoreID(), ##__VA_ARGS__); \
    xSemaphoreGive(xMutexSerial); \
  } \
} while(0)

/* =============================================================================
 * HELPER: LCD Update (thread-safe via queue)
 * ===========================================================================*/
void lcdSend(const char* l1, const char* l2, uint8_t priority = 0) {
  LcdMessage_t msg;
  memset(&msg, 0, sizeof(msg));
  strncpy(msg.line1, l1, 16);
  strncpy(msg.line2, l2, 16);
  msg.priority = priority;

  if (priority > 0) {
    // High priority: send to front of queue
    xQueueSendToFront(xQueueLcd, &msg, pdMS_TO_TICKS(100));
  } else {
    xQueueSend(xQueueLcd, &msg, pdMS_TO_TICKS(100));
  }
}

/* =============================================================================
 * HELPER: Direct LCD Write (must hold I2C mutex)
 * ===========================================================================*/
void lcdWriteDirect(const char* l1, const char* l2) {
  if (xSemaphoreTake(xMutexI2C, pdMS_TO_TICKS(I2C_MUTEX_TIMEOUT_MS))) {
    lcd.clear();
    lcd.setCursor(0, 0);
    lcd.print(l1);
    lcd.setCursor(0, 1);
    lcd.print(l2);
    xSemaphoreGive(xMutexI2C);
  }
}

/* =============================================================================
 * HELPER: HTTP Request with Retry & Error Handling
 * ===========================================================================*/
bool requestNewAccessToken() {
  EventBits_t bits = xEventGroupGetBits(xEventGroup);
  if (!(bits & EVT_WIFI_CONNECTED)) {
    return false;
  }

  WiFiClient wifiClient;
  HTTPClient http;
  String url = String(SERVER_URL) + "/api/device/token";
  String payload = "deviceId=" + String(DEVICE_ID) + "&deviceSecret=" + String(DEVICE_SECRET);

  http.begin(wifiClient, url);
  http.setTimeout(HTTP_TIMEOUT_MS);
  http.addHeader("Content-Type", "application/x-www-form-urlencoded");

  int httpCode = http.POST(payload);
  if (httpCode <= 0) {
    LOG("AUTH: Cannot fetch token (code %d)", httpCode);
    http.end();
    return false;
  }

  String response = http.getString();
  http.end();

  StaticJsonDocument<768> doc;
  DeserializationError err = deserializeJson(doc, response);
  if (err) {
    LOG("AUTH: Token JSON parse failed: %s", err.c_str());
    return false;
  }

  bool success = doc["success"] | false;
  if (!success) {
    LOG("AUTH: Invalid device credentials");
    return false;
  }

  const char* token = doc["token"];
  long expiresInSeconds = doc["expiresInSeconds"] | 0;
  if (token == nullptr || expiresInSeconds <= 0) {
    LOG("AUTH: Missing token or expiry");
    return false;
  }

  g_accessToken = String(token);
  // Refresh early by 60s to avoid using token near expiry.
  unsigned long ttlMs = (unsigned long)expiresInSeconds * 1000UL;
  g_tokenExpiryMs = millis() + (ttlMs > 60000UL ? ttlMs - 60000UL : ttlMs / 2);

  LOG("AUTH: Token received, valid for %ld seconds", expiresInSeconds);
  return true;
}

bool ensureAccessToken(bool forceRefresh = false) {
  if (!forceRefresh && g_accessToken.length() > 0 && millis() < g_tokenExpiryMs) {
    return true;
  }

  for (int i = 0; i < 2; i++) {
    if (requestNewAccessToken()) {
      return true;
    }
    vTaskDelay(pdMS_TO_TICKS(300));
  }

  return false;
}

String httpRequest(const char* endpoint, const char* method, const String& payload = "", bool requireAuth = true) {
  // Check WiFi first
  EventBits_t bits = xEventGroupGetBits(xEventGroup);
  if (!(bits & EVT_WIFI_CONNECTED)) {
    LOG("HTTP: WiFi not connected, skipping request");
    return "";
  }

  if (requireAuth && !ensureAccessToken()) {
    LOG("HTTP: Missing valid token for %s", endpoint);
    return "";
  }

  String url = String(SERVER_URL) + endpoint;
  String response = "";

  for (int attempt = 1; attempt <= HTTP_MAX_RETRIES; attempt++) {
    WiFiClient wifiClient;
    HTTPClient http;

    http.begin(wifiClient, url);
    http.setTimeout(HTTP_TIMEOUT_MS);
    http.addHeader("Content-Type", "application/x-www-form-urlencoded");
    if (requireAuth) {
      http.addHeader("Authorization", "Bearer " + g_accessToken);
    }

    int httpCode = 0;

    if (strcmp(method, "POST") == 0) {
      httpCode = http.POST(payload);
    } else {
      httpCode = http.GET();
    }

    if (httpCode > 0) {
      response = http.getString();

      if (httpCode == 401 && requireAuth) {
        LOG("HTTP: Token expired or invalid, refreshing...");
        g_accessToken = "";
        g_tokenExpiryMs = 0;
        http.end();
        if (ensureAccessToken(true)) {
          continue;
        }
      }

      if (httpCode >= 200 && httpCode < 300) {
        LOG("HTTP OK [%d]: %s %s", httpCode, method, endpoint);
        http.end();
        return response;
      }

      LOG("HTTP FAIL [%d]: %s %s, body=%s", httpCode, method, endpoint, response.c_str());
      http.end();
    } else {
      LOG("HTTP FAIL attempt %d/%d: %s (code %d)", attempt, HTTP_MAX_RETRIES, endpoint, httpCode);
      http.end();
    }

    if (attempt < HTTP_MAX_RETRIES) {
      vTaskDelay(pdMS_TO_TICKS(500 * attempt)); // Exponential backoff
    }
  }

  LOG("HTTP: All retries exhausted for %s", endpoint);
  return "";
}

/* =============================================================================
 * HELPER: Send Command to Buzzer ESP
 * ===========================================================================*/
void sendBuzzerCommand(BuzzerCmd_t cmd) {
  const char* cmdStr;
  switch (cmd) {
    case BUZZER_SUCCESS: cmdStr = "SUCCESS"; break;
    case BUZZER_ERROR:   cmdStr = "ERROR";   break;
    case BUZZER_FULL:    cmdStr = "FULL";    break;
    default: return;
  }

  WiFiClient tempClient;
  if (tempClient.connect(BUZZER_IP, BUZZER_PORT)) {
    tempClient.println(cmdStr);
    tempClient.stop();
    LOG("Buzzer: Sent %s", cmdStr);
  } else {
    LOG("Buzzer: Connection failed!");
  }
}

/* =============================================================================
 * HELPER: Read PCF8575 Sensors (must hold I2C mutex)
 * ===========================================================================*/
bool readSensors(SensorData_t* data) {
  if (xSemaphoreTake(xMutexI2C, pdMS_TO_TICKS(I2C_MUTEX_TIMEOUT_MS))) {
    data->irEntry  = (pcf.read(PCF_IR_ENTRY) == 0);
    data->irExit   = (pcf.read(PCF_IR_EXIT)  == 0);
    data->slots[0] = (pcf.read(PCF_SLOT1) == 0);
    data->slots[1] = (pcf.read(PCF_SLOT2) == 0);
    data->slots[2] = (pcf.read(PCF_SLOT3) == 0);
    data->slots[3] = (pcf.read(PCF_SLOT4) == 0);
    xSemaphoreGive(xMutexI2C);

    data->occupiedCount = 0;
    for (int i = 0; i < TOTAL_SLOTS; i++) {
      if (data->slots[i]) data->occupiedCount++;
    }
    return true;
  }
  return false;
}

/* =============================================================================
 * HELPER: Build slot list text for LCD (e.g. S1,S3 or Khong)
 * ===========================================================================*/
void buildSlotListText(const bool slots[], bool occupied, char* out, size_t outLen) {
  if (outLen == 0) return;

  out[0] = '\0';
  bool hasMatch = false;

  for (int i = 0; i < TOTAL_SLOTS; i++) {
    if (slots[i] == occupied) {
      char slotText[4];
      snprintf(slotText, sizeof(slotText), "S%d", i + 1);

      if (hasMatch) {
        strncat(out, ",", outLen - strlen(out) - 1);
      }
      strncat(out, slotText, outLen - strlen(out) - 1);
      hasMatch = true;
    }
  }

  if (!hasMatch) {
    strncpy(out, "Khong", outLen - 1);
    out[outLen - 1] = '\0';
  }
}

/* =============================================================================
 * HELPER: Build 2 LCD lines with exact occupied/empty slot positions
 * ===========================================================================*/
void buildParkingStatusLines(const SensorData_t* data, char* line1, size_t line1Len, char* line2, size_t line2Len) {
  char occupiedSlots[17] = {0};
  char emptySlots[17] = {0};

  buildSlotListText(data->slots, true, occupiedSlots, sizeof(occupiedSlots));
  buildSlotListText(data->slots, false, emptySlots, sizeof(emptySlots));

  snprintf(line1, line1Len, "Co xe:%s", occupiedSlots);
  snprintf(line2, line2Len, "Trong:%s", emptySlots);
}

/* =============================================================================
 * HELPER: Read RFID UID (must hold SPI mutex)
 * ===========================================================================*/
bool readRfidUid(char* uidBuf, size_t bufLen) {
  if (!xSemaphoreTake(xMutexSPI, pdMS_TO_TICKS(100))) return false;

  bool found = false;
  if (rfid.PICC_IsNewCardPresent() && rfid.PICC_ReadCardSerial()) {
    String uidStr = "";
    for (byte i = 0; i < rfid.uid.size; i++) {
      if (rfid.uid.uidByte[i] < 0x10) uidStr += "0";
      uidStr += String(rfid.uid.uidByte[i], HEX);
    }
    uidStr.toUpperCase();
    strncpy(uidBuf, uidStr.c_str(), bufLen - 1);
    uidBuf[bufLen - 1] = '\0';

    LOG("RFID: Card detected UID=%s", uidBuf);
    rfid.PICC_HaltA();
    rfid.PCD_StopCrypto1();
    found = true;
  }

  xSemaphoreGive(xMutexSPI);
  return found;
}

/* =============================================================================
 * HELPER: Servo Control
 * ===========================================================================*/
void servoOpen(Servo& s)  { s.write(SERVO_OPEN_ANGLE);  }
void servoClose(Servo& s) { s.write(SERVO_CLOSE_ANGLE); }

/* =============================================================================
 * SOFTWARE TIMER CALLBACKS
 * ===========================================================================*/

// Timer: Trigger sensor upload every 2s
void timerSensorUploadCb(TimerHandle_t xTimer) {
  xEventGroupSetBits(xEventGroup, EVT_SENSOR_CHANGED);
}

// Timer: Trigger gate command polling every 1s
void timerGateCheckCb(TimerHandle_t xTimer) {
  // Notify network task to check gate commands
  if (hTaskNetwork != NULL) {
    xTaskNotify(hTaskNetwork, 0x01, eSetBits);
  }
}

/* =============================================================================
 * TASK 1: SENSOR READ (Core 1, Priority 4)
 * Đọc cảm biến IR và slot từ PCF8575 mỗi 200ms.
 * Phát hiện thay đổi → gửi event + cập nhật LCD.
 * ===========================================================================*/
void taskSensorRead(void* pvParam) {
  LOG("Task SensorRead started on Core %d", xPortGetCoreID());
  esp_task_wdt_add(NULL);

  SensorData_t current, previous;
  memset(&previous, 0, sizeof(previous));
  int lastOccupied = -1;

  // Debounce counters: require DEBOUNCE_THRESHOLD consecutive reads
  // before triggering an event (filters electrical noise/glitches)
  const int DEBOUNCE_THRESHOLD = 3;  // 3 reads x 200ms = 600ms debounce
  int entryDebounceCount = 0;
  int exitDebounceCount  = 0;
  bool lastIrEntryStable = false;  // Debounced stable state
  bool lastIrExitStable  = false;

  for (;;) {
    esp_task_wdt_reset();

    if (g_gasAlert) {
      vTaskDelay(pdMS_TO_TICKS(500));
      continue;
    }

    if (readSensors(&current)) {
      // Copy to global shared state
      taskENTER_CRITICAL(&mux);
      memcpy((void*)&g_sensorData, &current, sizeof(SensorData_t));
      taskEXIT_CRITICAL(&mux);

      // Detect any slot position change (not just count) → update LCD with exact locations
      bool slotMapChanged = (memcmp(current.slots, previous.slots, sizeof(current.slots)) != 0);
      if (slotMapChanged || current.occupiedCount != lastOccupied) {
        char l1[17], l2[17];
        buildParkingStatusLines(&current, l1, sizeof(l1), l2, sizeof(l2));
        lcdSend(l1, l2);
        lastOccupied = current.occupiedCount;
        memcpy((void*)&previous, (void*)&current, sizeof(SensorData_t));
        LOG("Slots map updated: %s | %s", l1, l2);
      }

      // --- Debounced IR Entry Detection ---
      if (current.irEntry) {
        entryDebounceCount++;
      } else {
        entryDebounceCount = 0;
      }
      // Rising edge: sensor just became stable-active
      if (entryDebounceCount >= DEBOUNCE_THRESHOLD && !lastIrEntryStable) {
        lastIrEntryStable = true;
        xEventGroupSetBits(xEventGroup, EVT_ENTRY_DETECTED);
        LOG("IR Entry: Vehicle detected (debounced)");
      } else if (entryDebounceCount == 0) {
        lastIrEntryStable = false;
      }

      // --- Debounced IR Exit Detection ---
      if (current.irExit) {
        exitDebounceCount++;
      } else {
        exitDebounceCount = 0;
      }
      if (exitDebounceCount >= DEBOUNCE_THRESHOLD && !lastIrExitStable) {
        lastIrExitStable = true;
        xEventGroupSetBits(xEventGroup, EVT_EXIT_DETECTED);
        LOG("IR Exit: Vehicle detected (debounced)");
      } else if (exitDebounceCount == 0) {
        lastIrExitStable = false;
      }

      // Send sensor data to queue for network upload
      xQueueOverwrite(xQueueSensor, &current);
    }

    vTaskDelay(pdMS_TO_TICKS(SENSOR_READ_INTERVAL_MS));
  }
}

/* =============================================================================
 * TASK 2: RFID READ (Core 1, Priority 3)
 * Theo dõi sự kiện IR entry/exit → chờ quét thẻ RFID → xử lý vào/ra.
 * ===========================================================================*/
void taskRfidRead(void* pvParam) {
  LOG("Task RfidRead started on Core %d", xPortGetCoreID());
  esp_task_wdt_add(NULL);

  char uid[21];

  for (;;) {
    esp_task_wdt_reset();

    if (g_gasAlert) {
      vTaskDelay(pdMS_TO_TICKS(500));
      continue;
    }

    EventBits_t bits = xEventGroupWaitBits(
      xEventGroup,
      EVT_ENTRY_DETECTED | EVT_EXIT_DETECTED | EVT_RFID_SCAN_REQ,
      pdTRUE,   // Clear bits on exit
      pdFALSE,  // Wait for ANY bit
      pdMS_TO_TICKS(500)
    );

    bool isEntry    = (bits & EVT_ENTRY_DETECTED)  != 0;
    bool isExit     = (bits & EVT_EXIT_DETECTED)   != 0;
    bool isScanReq  = (bits & EVT_RFID_SCAN_REQ)   != 0;

    if (!isEntry && !isExit && !isScanReq) continue;

    // === ĐĂNG KÝ THẺ TỪ WEB === (ưu tiên xử lý trước xe vào/ra)
    if (isScanReq && !isEntry && !isExit) {
      lcdSend("Quet the dang ky", "Cho quet the...");
      LOG("Register: Waiting for RFID scan (from Web)...");

      bool cardRead = false;
      unsigned long startTime = millis();
      while (millis() - startTime < RFID_SCAN_TIMEOUT_MS) {
        if (readRfidUid(uid, sizeof(uid))) {
          cardRead = true;
          break;
        }
        vTaskDelay(pdMS_TO_TICKS(50));
      }

      if (cardRead) {
        LOG("Register: Card scanned UID=%s", uid);
        lcdSend("Da quet the!", "Dang luu...");

        // Gửi RFID event với flag isRegister = true
        RfidEvent_t evt;
        memset(&evt, 0, sizeof(evt));
        strncpy(evt.uid, uid, sizeof(evt.uid));
        evt.isEntry = false;
        evt.isRegister = true;
        xQueueSend(xQueueRfid, &evt, pdMS_TO_TICKS(100));

        // Chờ server xử lý
        xEventGroupWaitBits(xEventGroup, EVT_RFID_PROCESSED,
                            pdTRUE, pdFALSE, pdMS_TO_TICKS(10000));
      } else {
        lcdSend("Het thoi gian!", "Thu lai sau");
        sendBuzzerCommand(BUZZER_ERROR);
        vTaskDelay(pdMS_TO_TICKS(2000));
      }

      // Clear stale events
      xEventGroupClearBits(xEventGroup, EVT_ENTRY_DETECTED | EVT_EXIT_DETECTED | EVT_RFID_SCAN_REQ);
      LOG("Register: Processing complete");
      continue;
    }

    // Nếu có scan request đồng thời với xe vào/ra, bỏ qua scan request
    if (isScanReq) {
      xEventGroupClearBits(xEventGroup, EVT_RFID_SCAN_REQ);
      LOG("Register: Skipped due to vehicle entry/exit event");
    }

    // Get current sensor data
    SensorData_t sData;
    taskENTER_CRITICAL(&mux);
    memcpy(&sData, (void*)&g_sensorData, sizeof(SensorData_t));
    taskEXIT_CRITICAL(&mux);

    int emptySlots = TOTAL_SLOTS - sData.occupiedCount;

    // === XE VÀO === (else if: mutual exclusion with exit)
    if (isEntry && !isExit) {
      if (emptySlots <= 0) {
        lcdSend("Bai da day!", "");
        sendBuzzerCommand(BUZZER_FULL);
        vTaskDelay(pdMS_TO_TICKS(3000));
        // Clear any stale events accumulated during delay
        xEventGroupClearBits(xEventGroup, EVT_ENTRY_DETECTED | EVT_EXIT_DETECTED);
        continue;
      }

      char slotMsg[17];
      snprintf(slotMsg, sizeof(slotMsg), "Slot con: %d", emptySlots);
      lcdSend("Xe vao-Quet the", slotMsg);
      LOG("Entry: Waiting for RFID scan...");

      // Wait for RFID scan with timeout
      bool cardRead = false;
      unsigned long startTime = millis();
      while (millis() - startTime < RFID_SCAN_TIMEOUT_MS) {
        if (readRfidUid(uid, sizeof(uid))) {
          cardRead = true;
          break;
        }
        vTaskDelay(pdMS_TO_TICKS(50));
      }

      if (cardRead) {
        LOG("Entry: Card scanned UID=%s", uid);
        lcdSend("Dang kiem tra...", "Vui long doi");

        // Send RFID to server via queue (DON'T open gate yet)
        g_rfidValid = false;  // Reset validation flag
        RfidEvent_t evt;
        memset(&evt, 0, sizeof(evt));
        strncpy(evt.uid, uid, sizeof(evt.uid));
        evt.isEntry = true;
        evt.isRegister = false;
        xQueueSend(xQueueRfid, &evt, pdMS_TO_TICKS(100));

        // Wait for server processing result
        xEventGroupWaitBits(xEventGroup, EVT_RFID_PROCESSED,
                            pdTRUE, pdFALSE, pdMS_TO_TICKS(10000));

        // Check if server validated the card
        if (g_rfidValid) {
          lcdSend("Chao mung!", "Dang mo cong...");
          sendBuzzerCommand(BUZZER_SUCCESS);
          GateCommand_t cmd = GATE_CMD_OPEN_ENTRY;
          xQueueSend(xQueueGate, &cmd, pdMS_TO_TICKS(100));
          vTaskDelay(pdMS_TO_TICKS(GATE_OPEN_DURATION_MS));
          cmd = GATE_CMD_CLOSE_ENTRY;
          xQueueSend(xQueueGate, &cmd, pdMS_TO_TICKS(100));
        } else {
          lcdSend("The khong hop le", "Tu choi truy cap");
          sendBuzzerCommand(BUZZER_ERROR);
          LOG("Entry: INVALID CARD UID=%s - gate NOT opened", uid);
          vTaskDelay(pdMS_TO_TICKS(3000));
        }
      } else {
        lcdSend("Khong co the!", "Thu lai");
        sendBuzzerCommand(BUZZER_ERROR);
        vTaskDelay(pdMS_TO_TICKS(2000));
      }

      // === POST-PROCESSING COOLDOWN ===
      // Clear any stale events that accumulated during the long processing
      vTaskDelay(pdMS_TO_TICKS(1000));
      xEventGroupClearBits(xEventGroup, EVT_ENTRY_DETECTED | EVT_EXIT_DETECTED);
      LOG("Entry: Processing complete, stale events cleared");

    // === XE RA === (else if: mutual exclusion with entry)
    } else if (isExit) {
      // If both entry and exit triggered simultaneously, prioritize exit
      // and clear the entry event to prevent false entry after exit
      if (isEntry) {
        xEventGroupClearBits(xEventGroup, EVT_ENTRY_DETECTED);
        LOG("Exit: Cleared simultaneous entry event");
      }

      lcdSend("Xe ra-Quet the", "De thanh toan");
      LOG("Exit: Waiting for RFID scan...");

      bool cardRead = false;
      unsigned long startTime = millis();
      while (millis() - startTime < RFID_SCAN_TIMEOUT_MS) {
        if (readRfidUid(uid, sizeof(uid))) {
          cardRead = true;
          break;
        }
        vTaskDelay(pdMS_TO_TICKS(50));
      }

      if (cardRead) {
        LOG("Exit: Card scanned UID=%s", uid);
        lcdSend("Dang kiem tra...", "Vui long doi");

        g_rfidValid = false;  // Reset validation flag
        RfidEvent_t evt;
        memset(&evt, 0, sizeof(evt));
        strncpy(evt.uid, uid, sizeof(evt.uid));
        evt.isEntry = false;
        evt.isRegister = false;
        xQueueSend(xQueueRfid, &evt, pdMS_TO_TICKS(100));

        // Wait for server to process
        xEventGroupWaitBits(xEventGroup, EVT_RFID_PROCESSED,
                            pdTRUE, pdFALSE, pdMS_TO_TICKS(10000));

        // Check if server validated the card
        if (g_rfidValid) {
          // Thẻ hợp lệ → hiển thị thông tin, KHÔNG mở cổng
          // Chờ lệnh mở cổng từ Web (nhân viên ấn nút mở cổng ra)
          lcdSend("Cho thanh toan", "Doi mo cong...");
          sendBuzzerCommand(BUZZER_SUCCESS);
          LOG("Exit: Card valid UID=%s - waiting for web gate command", uid);
          // Cổng ra sẽ được mở bởi lệnh EXIT từ /api/gate-command (web)
        } else {
          lcdSend("The khong hop le", "Tu choi truy cap");
          sendBuzzerCommand(BUZZER_ERROR);
          LOG("Exit: INVALID CARD UID=%s - gate NOT opened", uid);
          vTaskDelay(pdMS_TO_TICKS(3000));
        }
      } else {
        lcdSend("Khong co the!", "Thu lai");
        sendBuzzerCommand(BUZZER_ERROR);
        vTaskDelay(pdMS_TO_TICKS(2000));
      }

      // === POST-PROCESSING COOLDOWN ===
      // Clear any stale events that accumulated during the long processing
      vTaskDelay(pdMS_TO_TICKS(1000));
      xEventGroupClearBits(xEventGroup, EVT_ENTRY_DETECTED | EVT_EXIT_DETECTED);
      LOG("Exit: Processing complete, stale events cleared");
    }
  }
}

/* =============================================================================
 * TASK 3: GATE CONTROL (Core 1, Priority 5)
 * Nhận lệnh từ queue → điều khiển servo cổng vào/ra.
 * ===========================================================================*/
void taskGateControl(void* pvParam) {
  LOG("Task GateControl started on Core %d", xPortGetCoreID());
  esp_task_wdt_add(NULL);

  GateCommand_t cmd;

  for (;;) {
    esp_task_wdt_reset();

    if (xQueueReceive(xQueueGate, &cmd, pdMS_TO_TICKS(500))) {
      if (g_gasAlert && (cmd == GATE_CMD_OPEN_ENTRY || cmd == GATE_CMD_OPEN_EXIT)) {
        LOG("Gate: BLOCKED by gas alert!");
        continue;
      }

      switch (cmd) {
        case GATE_CMD_OPEN_ENTRY:
          servoOpen(servoEntry);
          LOG("Gate: Entry OPENED");
          break;
        case GATE_CMD_CLOSE_ENTRY:
          servoClose(servoEntry);
          LOG("Gate: Entry CLOSED");
          break;
        case GATE_CMD_OPEN_EXIT:
          servoOpen(servoExit);
          LOG("Gate: Exit OPENED");
          break;
        case GATE_CMD_CLOSE_EXIT:
          servoClose(servoExit);
          LOG("Gate: Exit CLOSED");
          break;
        default:
          break;
      }
    }
  }
}

/* =============================================================================
 * TASK 4: LCD UPDATE (Core 1, Priority 2)
 * Nhận message từ queue → hiển thị lên LCD I2C.
 * ===========================================================================*/
void taskLcdUpdate(void* pvParam) {
  LOG("Task LcdUpdate started on Core %d", xPortGetCoreID());
  esp_task_wdt_add(NULL);

  LcdMessage_t msg;

  for (;;) {
    esp_task_wdt_reset();

    if (xQueueReceive(xQueueLcd, &msg, pdMS_TO_TICKS(500))) {
      if (xSemaphoreTake(xMutexI2C, pdMS_TO_TICKS(I2C_MUTEX_TIMEOUT_MS))) {
        lcd.clear();
        lcd.setCursor(0, 0);
        lcd.print(msg.line1);
        lcd.setCursor(0, 1);
        lcd.print(msg.line2);
        xSemaphoreGive(xMutexI2C);
      } else {
        LOG("LCD: I2C mutex timeout!");
      }
    }
  }
}

/* =============================================================================
 * TASK 5: NETWORK COMMUNICATION (Core 0, Priority 3)
 * Xử lý tất cả HTTP: upload sensor, RFID scan, gate command, WiFi reconnect.
 * ===========================================================================*/
void taskNetworkComm(void* pvParam) {
  LOG("Task NetworkComm started on Core %d", xPortGetCoreID());
  esp_task_wdt_add(NULL);

  unsigned long lastSensorUpload = 0;
  unsigned long lastGateCheck = 0;

  for (;;) {
    esp_task_wdt_reset();

    // --- WiFi Reconnect ---
    if (WiFi.status() != WL_CONNECTED) {
      xEventGroupClearBits(xEventGroup, EVT_WIFI_CONNECTED | EVT_SERVER_OK);
      LOG("WiFi: Disconnected! Reconnecting...");
      WiFi.reconnect();
      int retries = 0;
      while (WiFi.status() != WL_CONNECTED && retries < 20) {
        vTaskDelay(pdMS_TO_TICKS(500));
        retries++;
      }
      if (WiFi.status() == WL_CONNECTED) {
        xEventGroupSetBits(xEventGroup, EVT_WIFI_CONNECTED);
        LOG("WiFi: Reconnected! IP=%s", WiFi.localIP().toString().c_str());
      } else {
        LOG("WiFi: Reconnect failed, will retry...");
        vTaskDelay(pdMS_TO_TICKS(5000));
        continue;
      }
    }

    // --- Process RFID Events from Queue ---
    RfidEvent_t rfidEvt;
    if (xQueueReceive(xQueueRfid, &rfidEvt, 0)) {

      // === ĐĂNG KÝ THẺ MỚI (từ Web) ===
      if (rfidEvt.isRegister) {
        String payload = "code=" + String(rfidEvt.uid);
        String response = httpRequest("/api/rfid-register", "POST", payload);

        if (response.length() == 0) {
          lcdSend("Loi ket noi!", "Server timeout");
          sendBuzzerCommand(BUZZER_ERROR);
          vTaskDelay(pdMS_TO_TICKS(2000));
          xEventGroupSetBits(xEventGroup, EVT_RFID_PROCESSED);
          continue;
        }

        StaticJsonDocument<512> doc;
        DeserializationError err = deserializeJson(doc, response);
        if (err) {
          lcdSend("Loi du lieu!", "JSON error");
          sendBuzzerCommand(BUZZER_ERROR);
          vTaskDelay(pdMS_TO_TICKS(2000));
          xEventGroupSetBits(xEventGroup, EVT_RFID_PROCESSED);
          continue;
        }

        bool success = doc["success"];
        const char* message = doc["message"];

        if (success) {
          char uidShort[17];
          snprintf(uidShort, sizeof(uidShort), "UID:%s", rfidEvt.uid);
          lcdSend("Luu the OK!", uidShort);
          sendBuzzerCommand(BUZZER_SUCCESS);
          LOG("Register: Card saved UID=%s", rfidEvt.uid);
        } else {
          char shortMsg[17];
          strncpy(shortMsg, message, 16);
          shortMsg[16] = '\0';
          lcdSend("Loi dang ky!", shortMsg);
          sendBuzzerCommand(BUZZER_ERROR);
          LOG("Register: Failed UID=%s - %s", rfidEvt.uid, message);
        }
        vTaskDelay(pdMS_TO_TICKS(3000));
        xEventGroupSetBits(xEventGroup, EVT_RFID_PROCESSED);
        continue;
      }

      // === XỬ LÝ XE VÀO/RA (logic gốc) ===
      String payload = "code=" + String(rfidEvt.uid);
      String response = httpRequest("/api/rfid-scan", "POST", payload);

      if (response.length() == 0) {
        g_rfidValid = false;
        lcdSend("Loi ket noi!", "Server timeout");
        vTaskDelay(pdMS_TO_TICKS(2000));
        xEventGroupSetBits(xEventGroup, EVT_RFID_PROCESSED);
        continue;
      }

      StaticJsonDocument<1024> doc;
      DeserializationError err = deserializeJson(doc, response);

      if (err) {
        LOG("JSON parse error: %s", err.c_str());
        g_rfidValid = false;
        lcdSend("Loi du lieu!", "JSON error");
        vTaskDelay(pdMS_TO_TICKS(2000));
        xEventGroupSetBits(xEventGroup, EVT_RFID_PROCESSED);
        continue;
      }

      bool success = doc["success"];
      const char* message = doc["message"];

      if (!success) {
        g_rfidValid = false;
        g_rfidIsExit = false;
        LOG("RFID: Card rejected UID=%s - %s", rfidEvt.uid, message);
        // Don't show LCD/buzzer here - RFID task handles UI for invalid cards
        xEventGroupSetBits(xEventGroup, EVT_RFID_PROCESSED);
        continue;
      }

      // Card is valid - set flag so RFID task opens the gate
      g_rfidValid = true;

      // Xe RA: ghi log thông tin phí
      if (!rfidEvt.isEntry && doc.containsKey("session")) {
        g_rfidIsExit = true;
        JsonObject session = doc["session"];
        int duration = session["durationMinutes"];
        const char* fee = session["parkingFee"];
        LOG("Exit: Duration=%d min, Fee=%s VND", duration, fee);
      } else {
        g_rfidIsExit = false;
      }

      // Xe VÀO: ghi log
      if (rfidEvt.isEntry) {
        LOG("Entry: Card valid UID=%s", rfidEvt.uid);
      }

      xEventGroupSetBits(xEventGroup, EVT_RFID_PROCESSED);
    }

    // --- Upload Sensor Data (every 2s) ---
    if (millis() - lastSensorUpload >= SENSOR_UPLOAD_INTERVAL_MS) {
      SensorData_t sData;
      if (xQueuePeek(xQueueSensor, &sData, 0)) {
        String payload = "parking1=" + String(sData.slots[0] ? "true" : "false") +
                         "&parking2=" + String(sData.slots[1] ? "true" : "false") +
                         "&parking3=" + String(sData.slots[2] ? "true" : "false") +
                         "&parking4=" + String(sData.slots[3] ? "true" : "false") +
                         "&gateEntry=" + String(sData.irEntry ? "true" : "false") +
                         "&gateExit=" + String(sData.irExit ? "true" : "false");
        httpRequest("/api/sensor-update", "POST", payload);
      }
      lastSensorUpload = millis();
    }

    // --- Check Gate Commands from Web (every 1s) ---
    if (millis() - lastGateCheck >= GATE_CMD_POLL_INTERVAL_MS) {
      String response = httpRequest("/api/gate-command", "GET");
      if (response.length() > 0) {
        StaticJsonDocument<512> doc;
        if (!deserializeJson(doc, response)) {
          const char* command = doc["command"];
          if (strcmp(command, "ENTRY") == 0) {
            LOG("Web: Gate ENTRY command");
            lcdSend("Mo cong vao", "");
            sendBuzzerCommand(BUZZER_SUCCESS);
            GateCommand_t cmd = GATE_CMD_OPEN_ENTRY;
            xQueueSend(xQueueGate, &cmd, pdMS_TO_TICKS(100));
            vTaskDelay(pdMS_TO_TICKS(GATE_OPEN_DURATION_MS));
            cmd = GATE_CMD_CLOSE_ENTRY;
            xQueueSend(xQueueGate, &cmd, pdMS_TO_TICKS(100));
          } else if (strcmp(command, "EXIT") == 0) {
            LOG("Web: Gate EXIT command");
            lcdSend("Da thanh toan", "Goodbye!!!");
            sendBuzzerCommand(BUZZER_SUCCESS);
            GateCommand_t cmd = GATE_CMD_OPEN_EXIT;
            xQueueSend(xQueueGate, &cmd, pdMS_TO_TICKS(100));
            vTaskDelay(pdMS_TO_TICKS(GATE_OPEN_DURATION_MS));
            cmd = GATE_CMD_CLOSE_EXIT;
            xQueueSend(xQueueGate, &cmd, pdMS_TO_TICKS(100));
          } else if (strcmp(command, "RFID_SCAN") == 0) {
            LOG("Web: RFID_SCAN command - entering register mode");
            xEventGroupSetBits(xEventGroup, EVT_RFID_SCAN_REQ);
          }
        }
      }
      lastGateCheck = millis();
    }

    vTaskDelay(pdMS_TO_TICKS(50));
  }
}

/* =============================================================================
 * TASK 6: GAS MONITOR (Core 0, Priority 5)
 * Lắng nghe TCP server port 8081 cho tín hiệu GAS_ALERT/GAS_SAFE từ ESP phụ.
 * ===========================================================================*/
void taskGasMonitor(void* pvParam) {
  LOG("Task GasMonitor started on Core %d", xPortGetCoreID());
  esp_task_wdt_add(NULL);

  for (;;) {
    esp_task_wdt_reset();

    WiFiClient alertClient = gasServer.available();
    if (alertClient) {
      String msg = "";
      unsigned long startTime = millis();

      while (millis() - startTime < 1000) {
        while (alertClient.available()) {
          char c = alertClient.read();
          if (c == '\n' || c == '\r') break;
          msg += c;
        }
        if (msg.length() > 0) break;
        vTaskDelay(pdMS_TO_TICKS(10));
      }

      msg.trim();

      if (msg.length() > 0) {
        LOG("Gas Monitor: Received [%s]", msg.c_str());

        if (msg == "GAS_ALERT") {
          g_gasAlert = true;
          xEventGroupSetBits(xEventGroup, EVT_GAS_ALERT);
          lcdSend("CANH BAO GAS!", "KIEM TRA NGAY!", 1);
          sendBuzzerCommand(BUZZER_FULL);
          LOG("!!! GAS ALERT ACTIVATED !!!");
        } else if (msg == "GAS_SAFE") {
          g_gasAlert = false;
          xEventGroupClearBits(xEventGroup, EVT_GAS_ALERT);
          sendBuzzerCommand(BUZZER_SUCCESS);
          LOG("Gas alert cleared - SAFE");
          // LCD will be updated by sensor task showing parking status
        }
      }

      alertClient.stop();
    }

    vTaskDelay(pdMS_TO_TICKS(100));
  }
}

/* =============================================================================
 * SETUP
 * ===========================================================================*/
void setup() {
  // --- Serial ---
  Serial.begin(115200);
  while (!Serial) { delay(10); }
  Serial.println("\n========================================");
  Serial.println("  SMART PARKING SYSTEM v2.0 - ESP32");
  Serial.println("  FreeRTOS Dual-Core Architecture");
  Serial.println("========================================\n");

  // --- I2C Init ---
  Wire.begin(PIN_I2C_SDA, PIN_I2C_SCL);
  Wire.setClock(100000);  // 100kHz for stability with multiple devices

  // --- LCD Init ---
  lcd.init();
  lcd.backlight();
  lcd.clear();
  lcd.setCursor(0, 0); lcd.print("Khoi dong...");
  lcd.setCursor(0, 1); lcd.print("Smart Parking v2");
  delay(1500);

  // --- PCF8575 Init ---
  if (!pcf.begin()) {
    Serial.println("ERROR: PCF8575 not found at 0x20!");
    lcd.clear();
    lcd.setCursor(0, 0); lcd.print("Loi PCF8575!");
    while (1) { delay(1000); }
  }
  Serial.println("PCF8575: OK");

  // --- SPI & RFID Init ---
  SPI.begin(PIN_RFID_SCK, PIN_RFID_MISO, PIN_RFID_MOSI, PIN_RFID_SS);
  rfid.PCD_Init();
  delay(100);
  byte v = rfid.PCD_ReadRegister(MFRC522::VersionReg);
  if (v == 0x00 || v == 0xFF) {
    Serial.println("WARNING: MFRC522 may not be connected!");
  } else {
    Serial.printf("MFRC522: OK (firmware v%d.0)\n", (v & 0x0F));
  }

  // --- Servo Init ---
  servoEntry.attach(PIN_SERVO_ENTRY);
  servoExit.attach(PIN_SERVO_EXIT);
  servoClose(servoEntry);
  servoClose(servoExit);
  Serial.println("Servos: OK (closed)");

  // --- WiFi Init ---
  lcd.clear();
  lcd.setCursor(0, 0); lcd.print("Ket noi WiFi...");
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  WiFi.begin(WIFI_SSID, WIFI_PASSWORD);

  Serial.print("WiFi: Connecting");
  unsigned long wifiStart = millis();
  while (WiFi.status() != WL_CONNECTED && (millis() - wifiStart) < WIFI_CONNECT_TIMEOUT_MS) {
    delay(500);
    Serial.print(".");
  }
  Serial.println();

  if (WiFi.status() == WL_CONNECTED) {
    Serial.printf("WiFi: Connected! IP=%s\n", WiFi.localIP().toString().c_str());
    lcd.clear();
    lcd.setCursor(0, 0); lcd.print("WiFi OK!");
    lcd.setCursor(0, 1); lcd.print(WiFi.localIP().toString().c_str());
    delay(2000);
  } else {
    Serial.println("WiFi: Connection failed! Will retry in task.");
    lcd.clear();
    lcd.setCursor(0, 0); lcd.print("Loi WiFi!");
    lcd.setCursor(0, 1); lcd.print("Se thu lai...");
    delay(2000);
  }

  // --- Gas Server Init ---
  gasServer.begin();
  Serial.printf("Gas Server: Listening on port %d\n", GAS_SERVER_PORT);

  // --- Check Web Server ---
  lcd.clear();
  lcd.setCursor(0, 0); lcd.print("Kiem tra server");
  if (WiFi.status() == WL_CONNECTED) {
    WiFiClient wc;
    HTTPClient http;
    http.begin(wc, String(SERVER_URL) + "/api/ping");
    http.setTimeout(3000);
    int code = http.GET();
    if (code > 0) {
      String resp = http.getString();
      if (resp.indexOf("\"status\":\"OK\"") > 0) {
        Serial.println("Server: OK");
        lcd.clear();
        lcd.setCursor(0, 0); lcd.print("Server OK!");
        lcd.setCursor(0, 1); lcd.print("He thong OK");
        delay(1500);
      }
    } else {
      Serial.println("Server: Not reachable");
      lcd.clear();
      lcd.setCursor(0, 0); lcd.print("Loi server!");
      lcd.setCursor(0, 1); lcd.print("Kiem tra IP");
      delay(2000);
    }
    http.end();
  }

  // --- Enable Task Watchdog (ESP-IDF v5.x API) ---
  esp_task_wdt_deinit();  // Remove default TWDT config first
  esp_task_wdt_config_t twdt_config = {
    .timeout_ms = WATCHDOG_TIMEOUT_S * 1000,
    .idle_core_mask = 0,       // Don't monitor idle tasks
    .trigger_panic = true      // Reboot on timeout
  };
  esp_task_wdt_init(&twdt_config);
  Serial.printf("Watchdog: %ds timeout\n", WATCHDOG_TIMEOUT_S);

  // ===================================================================
  // CREATE FREERTOS OBJECTS
  // ===================================================================

  // Mutexes
  xMutexI2C    = xSemaphoreCreateMutex();
  xMutexSPI    = xSemaphoreCreateMutex();
  xMutexSerial = xSemaphoreCreateMutex();

  // Queues
  xQueueLcd    = xQueueCreate(QUEUE_LCD_SIZE,    sizeof(LcdMessage_t));
  xQueueRfid   = xQueueCreate(QUEUE_RFID_SIZE,   sizeof(RfidEvent_t));
  xQueueGate   = xQueueCreate(QUEUE_GATE_SIZE,   sizeof(GateCommand_t));
  xQueueSensor = xQueueCreate(1, sizeof(SensorData_t)); // Overwrite queue (latest only)

  // Event Group
  xEventGroup = xEventGroupCreate();
  if (WiFi.status() == WL_CONNECTED) {
    xEventGroupSetBits(xEventGroup, EVT_WIFI_CONNECTED);
  }

  // Verify all objects created
  if (!xMutexI2C || !xMutexSPI || !xMutexSerial ||
      !xQueueLcd || !xQueueRfid || !xQueueGate || !xQueueSensor ||
      !xEventGroup) {
    Serial.println("FATAL: Failed to create FreeRTOS objects!");
    while (1) { delay(1000); }
  }
  Serial.println("FreeRTOS objects: OK");

  // ===================================================================
  // CREATE TASKS
  // ===================================================================

  // Core 1: Hardware I/O tasks
  xTaskCreatePinnedToCore(taskSensorRead,  "SensorRead",  STACK_SENSOR,      NULL, PRIO_SENSOR,      &hTaskSensor,     1);
  xTaskCreatePinnedToCore(taskRfidRead,    "RfidRead",    STACK_RFID,        NULL, PRIO_RFID,        &hTaskRfid,       1);
  xTaskCreatePinnedToCore(taskGateControl, "GateControl", STACK_GATE,        NULL, PRIO_GATE,        &hTaskGate,       1);
  xTaskCreatePinnedToCore(taskLcdUpdate,   "LcdUpdate",   STACK_LCD,         NULL, PRIO_LCD,         &hTaskLcd,        1);

  // Core 0: Network tasks
  xTaskCreatePinnedToCore(taskNetworkComm, "NetworkComm", STACK_NETWORK,     NULL, PRIO_NETWORK,     &hTaskNetwork,    0);
  xTaskCreatePinnedToCore(taskGasMonitor,  "GasMonitor",  STACK_GAS_MONITOR, NULL, PRIO_GAS_MONITOR, &hTaskGasMonitor, 0);

  Serial.println("\n========================================");
  Serial.println("  All tasks created successfully!");
  Serial.println("  System is RUNNING");
  Serial.println("========================================\n");

  // Show initial parking status
  lcdSend("He thong OK", "Dang hoat dong");
}

/* =============================================================================
 * LOOP - Empty (all logic in FreeRTOS tasks)
 * ===========================================================================*/
void loop() {
  // Arduino loop task runs on Core 1
  // All functionality delegated to FreeRTOS tasks
  vTaskDelay(pdMS_TO_TICKS(10000));
}
