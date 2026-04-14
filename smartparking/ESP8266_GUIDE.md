#include <Wire.h>
#include <PCF8575.h>
#include <MFRC522.h>
#include <LiquidCrystal_I2C.h>
#include <Servo.h>
#include <ESP8266WiFi.h>
#include <ESP8266HTTPClient.h>
#include <ArduinoJson.h>

// ===== CẤU HÌNH CHÂN =====
#define RST_PIN D3
#define SS_PIN  D4
#define SERVO_VAO D8
#define SERVO_RA  D0
#define PIN_IR_VAO  2
#define PIN_IR_RA   1
#define PIN_SLOT1   3
#define PIN_SLOT2   4
#define PIN_SLOT3   5
#define PIN_SLOT4   6

// ===== WIFI VÀ SERVER =====
const char* ssid = "Galaxy A55";
const char* password = "lephuduy";
const char* serverURL = "http://10.174.130.44:8080";  // ⚠️ THAY ĐỔI IP MÁY TÍNH CỦA BẠN

// ===== THIẾT BỊ =====
PCF8575 pcf(0x20);
MFRC522 rfid(SS_PIN, RST_PIN);
LiquidCrystal_I2C lcd(0x27, 16, 2);
Servo servoVao, servoRa;

// ===== BIẾN =====
bool slotState[4] = {false, false, false, false};
int totalSlots = 4;
int lastOccupied = -1;

// ===== HÀM GỬI REQUEST ĐẾN WEB SERVER =====
String sendHttpRequest(String endpoint, String method, String payload = "") {
  WiFiClient wifiClient;
  HTTPClient http;
  
  String url = String(serverURL) + endpoint;
  Serial.println("🌐 Gửi " + method + " đến: " + url);
  if (payload.length() > 0) {
    Serial.println("📦 Payload: " + payload);
  }
  
  http.begin(wifiClient, url);
  http.addHeader("Content-Type", "application/x-www-form-urlencoded");
  
  int httpCode = 0;
  String response = "";
  
  if (method == "POST") {
    httpCode = http.POST(payload);
  } else {
    httpCode = http.GET();
  }
  
  if (httpCode > 0) {
    response = http.getString();
    Serial.println("✅ HTTP Code: " + String(httpCode));
    Serial.println("📩 Response: " + response);
  } else {
    Serial.println("❌ Lỗi HTTP: " + String(httpCode));
  }
  
  http.end();
  return response;
}

// ===== KIỂM TRA TRẠNG THÁI SERVER =====
bool checkServerConnection() {
  String response = sendHttpRequest("/api/ping", "GET");
  return response.indexOf("\"status\":\"OK\"") > 0;
}

// ===== GỬI TRẠNG THÁI CẢM BIẾN LÊN SERVER =====
void sendSensorStatusToServer() {
  // Đọc trạng thái 4 cảm biến vật cản
  int s1 = pcf.read(PIN_SLOT1);
  int s2 = pcf.read(PIN_SLOT2);
  int s3 = pcf.read(PIN_SLOT3);
  int s4 = pcf.read(PIN_SLOT4);
  int irVao = pcf.read(PIN_IR_VAO);
  int irRa = pcf.read(PIN_IR_RA);
  
  // Tạo payload
  // 0 = có xe, 1 = trống (đảo ngược logic)
  String payload = "parking1=" + String(s1 == 0 ? "true" : "false") +
                   "&parking2=" + String(s2 == 0 ? "true" : "false") +
                   "&parking3=" + String(s3 == 0 ? "true" : "false") +
                   "&parking4=" + String(s4 == 0 ? "true" : "false") +
                   "&gateEntry=" + String(irVao == 0 ? "true" : "false") +
                   "&gateExit=" + String(irRa == 0 ? "true" : "false");
  
  Serial.println("📡 Gửi trạng thái cảm biến:");
  Serial.printf("  Chỗ 1:%s | Chỗ 2:%s | Chỗ 3:%s | Chỗ 4:%s\n", 
                s1 == 0 ? "Có xe" : "Trống",
                s2 == 0 ? "Có xe" : "Trống",
                s3 == 0 ? "Có xe" : "Trống",
                s4 == 0 ? "Có xe" : "Trống");
  
  sendHttpRequest("/api/sensor-update", "POST", payload);
}

// ===== GỬI RFID ĐẾN SERVER VÀ XỬ LÝ PHẢN HỒI =====
bool processRfidWithServer(String uid, bool isEntry) {
  String payload = "code=" + uid;
  String response = sendHttpRequest("/api/rfid-scan", "POST", payload);
  
  Serial.println("━━━━━━━━━━━━━━━━━━━━━━━━━━━━");
  Serial.println("📥 PHẢN HỒI TỪ SERVER:");
  Serial.println(response);
  Serial.println("━━━━━━━━━━━━━━━━━━━━━━━━━━━━");
  
  if (response.length() == 0) {
    updateLCD("Loi ket noi!", "Server khong hoi");
    delay(2000);
    return false;
  }
  
  // Parse JSON response
  StaticJsonDocument<1024> doc;
  DeserializationError error = deserializeJson(doc, response);
  
  if (error) {
    Serial.println("❌ Lỗi parse JSON: " + String(error.c_str()));
    updateLCD("Loi du lieu!", error.c_str());
    delay(3000);
    return false;
  }
  
  bool success = doc["success"];
  const char* message = doc["message"];
  
  Serial.println("━━━━━━━━━━━━━━━━━━━━━━━━━━━━");
  Serial.println("📊 Success: " + String(success));
  Serial.println("💬 Message: " + String(message));
  Serial.println("━━━━━━━━━━━━━━━━━━━━━━━━━━━━");
  
  if (!success) {
    // Rút ngắn message cho LCD 16x2
    String shortMsg = String(message);
    if (shortMsg.length() > 16) shortMsg = shortMsg.substring(0, 16);
    
    updateLCD("Loi!", shortMsg);
    delay(3000);
    return false;
  }
  
  // Nếu xe RA và có thông tin phí
  if (!isEntry && doc.containsKey("session")) {
    JsonObject session = doc["session"];
    
    String rfidCode = session["rfidCode"].as<String>();
    int durationMinutes = session["durationMinutes"];
    String parkingFee = session["parkingFee"].as<String>();
    
    Serial.println("━━━━━━━━━━━━━━━━━━━━━━━━━━━━");
    Serial.println("🚗 XE RA:");
    Serial.println("  RFID: " + rfidCode);
    Serial.println("  Thời gian: " + String(durationMinutes) + " phút");
    Serial.println("  Phí: " + parkingFee + " VND");
    Serial.println("━━━━━━━━━━━━━━━━━━━━━━━━━━━━");
    
    // CHỈ HIỂN THỊ THÔNG BÁO - KHÔNG HIỂN THỊ TIỀN
    updateLCD("Xe ra thanh cong");
    delay(2000);
    
    return true;
  }
  
  // Nếu xe VÀO
  if (isEntry) {
    Serial.println("━━━━━━━━━━━━━━━━━━━━━━━━━━━━");
    Serial.println("🚗 XE VÀO THÀNH CÔNG!");
    Serial.println("  RFID: " + uid);
    Serial.println("  Message: " + String(message));
    Serial.println("━━━━━━━━━━━━━━━━━━━━━━━━━━━━");
    
    // Message từ server đã ngắn gọn: "Chao mung!"
    updateLCD(String(message), "UID:" + uid.substring(0, 10));
    delay(2000);
    return true;
  }
  
  Serial.println("⚠️ CẢNH BÁO: Không xác định được loại xe (vào/ra)");
  return true;
}

// ===== KIỂM TRA LỆNH MỞ CỔNG TỪ WEB =====
void checkGateCommandFromWeb() {
  String response = sendHttpRequest("/api/gate-command", "GET");
  
  if (response.length() == 0) {
    return; // Không có response, bỏ qua
  }
  
  // Parse JSON response
  StaticJsonDocument<512> doc;
  DeserializationError error = deserializeJson(doc, response);
  
  if (error) {
    Serial.println("⚠️ Lỗi parse JSON gate command: " + String(error.c_str()));
    return;
  }
  
  const char* command = doc["command"];
  
  if (String(command) == "ENTRY") {
    Serial.println("🌐 WEB YÊU CẦU: Mở cổng VÀO");
    updateLCD("Web: Mo cong vao", "");
    openServo(servoVao);
    delay(5000); // Mở 5 giây
    closeServo(servoVao);
    showParkingStatus();
  } else if (String(command) == "EXIT") {
    Serial.println("🌐 WEB YÊU CẦU: Mở cổng RA");
    updateLCD("Mo cong ra", "Da thanh toan");
    openServo(servoRa);
    delay(5000); // Mở 5 giây
    closeServo(servoRa);
    showParkingStatus();
  }
  // Nếu command = "NONE" thì không làm gì
}

// ===== ĐỌC RFID =====
String readRFID() {
  if (rfid.PICC_IsNewCardPresent() && rfid.PICC_ReadCardSerial()) {
    String uidString = "";
    
    // Hiển thị thông tin chi tiết về thẻ
    Serial.println("━━━━━━━━━━━━━━━━━━━━━━━━━━━━");
    Serial.println("🏷️  PHÁT HIỆN THẺ RFID!");
    Serial.println("━━━━━━━━━━━━━━━━━━━━━━━━━━━━");
    Serial.print("📌 Card UID: ");
    
    // Đọc và hiển thị từng byte của UID
    for (byte i = 0; i < rfid.uid.size; i++) {
      if (rfid.uid.uidByte[i] < 0x10) {
        Serial.print("0");
        uidString += "0";
      }
      Serial.print(rfid.uid.uidByte[i], HEX);
      uidString += String(rfid.uid.uidByte[i], HEX);
      
      if (i < rfid.uid.size - 1) {
        Serial.print(":");  // Thêm dấu : giữa các byte
      }
    }
    Serial.println();  // Xuống dòng
    
    uidString.toUpperCase();
    
    // Hiển thị UID dạng chuỗi liền
    Serial.println("🔑 UID String: " + uidString);
    Serial.print("📏 UID Length: ");
    Serial.println(uidString.length());
    Serial.print("🔢 Byte Count: ");
    Serial.println(rfid.uid.size);
    Serial.println("━━━━━━━━━━━━━━━━━━━━━━━━━━━━");
    
    rfid.PICC_HaltA();
    return uidString;
  }
  return "";
}

// ===== LCD =====
void updateLCD(String l1, String l2) {
  lcd.clear();
  lcd.setCursor(0, 0); lcd.print(l1);
  lcd.setCursor(0, 1); lcd.print(l2);
}

// ===== ĐẾM SLOT =====
int countOccupied() {
  slotState[0] = (pcf.read(PIN_SLOT1) == 0);
  slotState[1] = (pcf.read(PIN_SLOT2) == 0);
  slotState[2] = (pcf.read(PIN_SLOT3) == 0);
  slotState[3] = (pcf.read(PIN_SLOT4) == 0);
  int count = 0;
  for (int i = 0; i < 4; i++) if (slotState[i]) count++;
  return count;
}

// ===== SERVO =====
void openServo(Servo &s) { s.write(0); }
void closeServo(Servo &s) { s.write(90); }

// ===== HIỂN THỊ TRẠNG THÁI =====
void showParkingStatus() {
  int occupied = countOccupied();
  int empty = totalSlots - occupied;
  updateLCD("Empty:" + String(empty), "Used:" + String(occupied));
  Serial.printf("LCD cập nhật: Empty=%d | Used=%d\n", empty, occupied);
}

void setup() {
  Serial.begin(115200);
  Wire.begin(D2, D1);
  pcf.begin();
  lcd.init();
  lcd.backlight();
  updateLCD("Khoi dong...", "Smart Parking");
  delay(1500);
  lcd.clear();
  rfid.PCD_Init();

  servoVao.attach(SERVO_VAO);
  servoRa.attach(SERVO_RA);
  closeServo(servoVao);
  closeServo(servoRa);

  // ===== WIFI =====
  WiFi.begin(ssid, password);
  Serial.print("Dang ket noi WiFi");
  updateLCD("Ket noi WiFi...", "");
  
  int attempts = 0;
  while (WiFi.status() != WL_CONNECTED && attempts < 20) {
    delay(500);
    Serial.print(".");
    attempts++;
  }
  
  if (WiFi.status() == WL_CONNECTED) {
    Serial.println("\n✅ Da ket noi WiFi!");
    Serial.print("IP ESP chinh: ");
    Serial.println(WiFi.localIP());
    updateLCD("WiFi OK!", WiFi.localIP().toString());
    delay(2000);
    
    // Kiểm tra kết nối server
    updateLCD("Kiem tra server", "...");
    if (checkServerConnection()) {
      Serial.println("✅ Server kết nối thành công!");
      updateLCD("Server OK!", "He thong san sang");
      delay(2000);
    } else {
      Serial.println("⚠️ Không kết nối được server!");
      updateLCD("Loi server!", "Kiem tra IP");
      delay(3000);
    }
  } else {
    Serial.println("\n❌ Không kết nối được WiFi!");
    updateLCD("Loi WiFi!", "Kiem tra mat khau");
    delay(3000);
  }

  server.begin();
  showParkingStatus();
  Serial.println("✅ He thong san sang!");
}

// ===== LOOP =====
void loop() {
  // ===== 1. GỬI TRẠNG THÁI CẢM BIẾN LÊN SERVER (mỗi 2 giây) =====
  static unsigned long lastSensorUpdate = 0;
  if (millis() - lastSensorUpdate > 2000) {
    sendSensorStatusToServer();
    lastSensorUpdate = millis();
  }

  // ===== 2. KIỂM TRA LỆNH MỞ CỔNG TỪ WEB (mỗi 1 giây) =====
  static unsigned long lastGateCheck = 0;
  if (millis() - lastGateCheck > 1000) {
    checkGateCommandFromWeb();
    lastGateCheck = millis();
  }

  // ===== 3. DEBUG ĐỌC CẢM BIẾN (ĐÃ TẮT - Bỏ comment nếu cần debug) =====
  // static unsigned long lastDebug = 0;
  // if (millis() - lastDebug > 1000) {
  //   int irVao = pcf.read(PIN_IR_VAO);
  //   int irRa = pcf.read(PIN_IR_RA);
  //   int s1 = pcf.read(PIN_SLOT1);
  //   int s2 = pcf.read(PIN_SLOT2);
  //   int s3 = pcf.read(PIN_SLOT3);
  //   int s4 = pcf.read(PIN_SLOT4);
  //
  //   Serial.println("=== TRẠNG THÁI CẢM BIẾN ===");
  //   Serial.printf("IR VÀO: %d | IR RA: %d\n", irVao, irRa);
  //   Serial.printf("SLOT1:%d SLOT2:%d SLOT3:%d SLOT4:%d\n", s1, s2, s3, s4);
  //   Serial.println("============================\n");
  //
  //   lastDebug = millis();
  // }

  // ===== 4. CẬP NHẬT LCD NẾU TRẠNG THÁI SLOT THAY ĐỔI =====
  int currentOccupied = countOccupied();
  if (currentOccupied != lastOccupied) {
    showParkingStatus();
    lastOccupied = currentOccupied;
  }

  // ===== 5. ĐỌC VÀ XỬ LÝ XE =====
  int irVao = pcf.read(PIN_IR_VAO);
  int irRa = pcf.read(PIN_IR_RA);
  int occupied = countOccupied();
  int empty = totalSlots - occupied;

  // === XE VÀO ===
  if (irVao == 0) {
    if (empty > 0) {
      updateLCD("Xe vao - Quet the", "Slot con: " + String(empty));
      Serial.println("🚗 Phát hiện xe vào, đợi quét thẻ...");
      
      String uid = "";
      unsigned long start = millis();
      while (millis() - start < 7000) {
        uid = readRFID();
        if (uid != "") break;
        delay(50);
      }
      
      if (uid != "") {
        Serial.println("✅ Đọc được thẻ: " + uid);
        updateLCD("Dang xu ly...", "Vui long doi");
        
        // Gửi lên server và xử lý
        bool success = processRfidWithServer(uid, true); // true = xe vào
        
        if (success) {
          updateLCD("Chao mung!", "Dang mo cong...");
          // TỰ ĐỘNG MỞ CỔNG VÀO
          openServo(servoVao);
          delay(5000);
          closeServo(servoVao);
          showParkingStatus();
        }
      } else {
        updateLCD("Khong co the!", "Thu lai");
        delay(2000);
        showParkingStatus();
      }
    } else {
      updateLCD("Bai da day!", "Vui long quay lai");
      delay(3000);
      showParkingStatus();
    }
  }

  // === XE RA ===
  if (irRa == 0) {
    updateLCD("Xe ra - Quet the", "De thanh toan");
    Serial.println("🚗 Phát hiện xe ra, đợi quét thẻ...");
    
    String uid = "";
    unsigned long start = millis();
    while (millis() - start < 7000) {
      uid = readRFID();
      if (uid != "") break;
      delay(50);
    }
    
    if (uid != "") {
      Serial.println("✅ Đọc được thẻ: " + uid);
      updateLCD("Dang tinh phi...", "Vui long doi");
      
      // Gửi lên server và xử lý (hiển thị phí trên web, không trên LCD)
      bool success = processRfidWithServer(uid, false); // false = xe ra
      
      if (success) {
        updateLCD("Tam biet!", "Vui long cho mo cong");
        // KHÔNG TỰ ĐỘNG MỞ - Chờ lệnh từ web
        showParkingStatus();
      }
    } else {
      updateLCD("Khong co the!", "Thu lai");
      delay(2000);
      showParkingStatus();
    }
  }

  delay(100);
}
