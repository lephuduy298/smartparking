# 🚗 Smart Parking System - Hệ thống Bãi Đỗ Xe Thông Minh

Hệ thống quản lý bãi đỗ xe thông minh **HOÀN CHỈNH** sử dụng **Spring Boot** + **ESP8266** với thẻ **RFID**.

## ✨ Tính năng chính (v2.0 - Full Web Integration)

### 🌐 Web Application
- 🏷️ **Quản lý thẻ RFID** - Thêm/xóa/kích hoạt thẻ
- � **Dashboard real-time** - Hiển thị 4 slot đỗ xe
- 📋 **Lịch sử chi tiết** - Thời gian vào/ra, phí đỗ xe
- 🎨 **Giao diện đẹp** - Bootstrap 5, responsive, uniform cards
- 🔌 **REST API** - Đầy đủ endpoints cho ESP8266

### 🔧 ESP8266 Hardware Integration (MỚI!)
- 🌐 **Kết nối WiFi** - Tự động kết nối và ping server
- 📡 **HTTP Communication** - Gửi/nhận JSON với web server
- 🏷️ **RFID RC522** - Đọc UID thẻ và gửi lên server
- � **LCD1602 + I2C** - Hiển thị thông tin real-time
- 🎛️ **PCF8575** - Mở rộng I/O cho 6 IR sensors
- � **2 Servo Motors** - Điều khiển cổng vào/ra
- 👁️ **6 IR Sensors** - Phát hiện xe và slot trống

### 💰 Tính năng nổi bật
- ⏰ **Lưu thời gian tự động** - Server lưu time_in khi vào, time_out khi ra
- � **Tính phí tự động** - Công thức: (Phút / 60) × 5000 VND/giờ
- 📺 **Hiển thị phí khi xe ra** - 3 màn hình LCD:
  - Màn 1: Thông báo xe ra + UID
  - Màn 2: Thời gian đỗ (phút)
  - Màn 3: Phí đỗ xe (VND)
- 🔄 **Real-time sync** - ESP8266 ↔ Web Server qua WiFi

## 🏗️ Kiến trúc hệ thống

```
                        ╔════════════════════════════════════╗
                        ║      SMART PARKING SYSTEM          ║
                        ╚════════════════════════════════════╝

┌─────────────────────────┐           ┌──────────────────────────┐
│   ESP8266 NodeMCU       │           │   Spring Boot Server     │
│   (Hardware Controller) │           │   (Backend API)          │
├─────────────────────────┤           ├──────────────────────────┤
│ • WiFi Connection       │           │ • REST API Endpoints     │
│ • HTTP Client           │◄────WiFi──│ • CORS Configuration    │
│ • JSON Parser           │  Request  │ • Business Logic        │
│ • RFID RC522 (SPI)      │  Response │ • Session Management    │
│ • LCD1602 + I2C (0x27)  │           │ • Fee Calculation       │
│ • PCF8575 (0x20)        │           │ • Time Tracking         │
│ • 2 Servo Motors        │           └──────────┬───────────────┘
│ • 6 IR Sensors          │                      │ JPA/Hibernate
│ • Buzzer (ESP phụ)      │                      │
└─────────────────────────┘                      ▼
                                       ┌──────────────────────────┐
         ┌─────────────────────────────┤   MySQL Database         │
         │                             ├──────────────────────────┤
         │                             │ • rfid_tags             │
         │                             │ • used_sessions         │
         │                             │   - time_in             │
         │                             │   - time_out            │
         │                             │   - duration_minutes    │
         │                             │   - parking_fee         │
         │                             │   - status (ACTIVE/EXIT)│
         │                             └──────────────────────────┘
         │
         │ Thymeleaf
         ▼
┌─────────────────────────┐
│   Web Dashboard (UI)    │
├─────────────────────────┤
│ • Bootstrap 5           │
│ • Real-time Updates     │
│ • RFID Management       │
│ • Parking History       │
│ • 4 Parking Slots View  │
└─────────────────────────┘


LUỒNG XE VÀO:
═══════════════
1. ESP8266: Phát hiện xe (IR=0) → Đợi quét thẻ RFID
2. ESP8266: Đọc UID → POST /api/rfid-scan?code=ABC123
3. Server:  Validate thẻ → Lưu time_in → Tạo session ACTIVE
4. Server:  Response → {success:true, message:"Xe vào OK"}
5. ESP8266: Parse JSON → LCD hiển thị → Mở cổng 3s

LUỒNG XE RA:
════════════
1. ESP8266: Phát hiện xe (IR=0) → Đợi quét thẻ RFID
2. ESP8266: Đọc UID → POST /api/rfid-scan?code=ABC123
3. Server:  Tìm session ACTIVE → Cập nhật time_out
4. Server:  Tính duration = time_out - time_in (phút)
5. Server:  Tính fee = (duration/60) × 5000 VND
6. Server:  Response → {success:true, session:{duration:150, fee:"12500"}}
7. ESP8266: Parse JSON → Hiển thị 3 màn hình LCD:
            - Màn 1 (2s): "Xe ra thanh cong | UID:ABC123"
            - Màn 2 (3s): "Thoi gian do: | 150 phut"
            - Màn 3 (4s): "Phi do xe: | 12500 VND"
8. ESP8266: Mở cổng 3s → Update LCD status
```

## 🚀 Cài đặt và chạy

### Bước 1: Yêu cầu hệ thống
- **Java 17+**
- **Maven 3.6+**
- **MySQL 8.0+**
- **Arduino IDE** (cho ESP8266)
- **ESP8266 NodeMCU**
- **RFID Reader RC522**
- **LCD1602 + I2C**
- **PCF8575 I/O Expander**
- **2× Servo SG90**
- **6× IR Obstacle Sensors**

### Bước 2: Setup Backend (Spring Boot)

#### 2.1. Tạo database
```sql
CREATE DATABASE smart_parking;
CREATE USER 'root'@'localhost' IDENTIFIED BY 'your_password';
GRANT ALL PRIVILEGES ON smart_parking.* TO 'root'@'localhost';
```

#### 2.2. Cấu hình application.properties
```properties
# Server - QUAN TRỌNG: Phải 0.0.0.0 để ESP8266 kết nối được!
server.address=0.0.0.0
server.port=8080

# Database
spring.datasource.url=jdbc:mysql://localhost:3306/smart_parking
spring.datasource.username=root
spring.datasource.password=your_password

# JPA
spring.jpa.hibernate.ddl-auto=update
spring.jpa.show-sql=true

# ESP token auth (bat buoc cho cac API dieu khien)
esp.auth.device-id=ESP32_GATE_01
esp.auth.device-secret=CHANGE_ME_STRONG_SECRET
esp.auth.token-ttl-minutes=30
```

#### 2.3. Đồng bộ thông tin xác thực ESP
Trong file smartparking.ino, cập nhật đúng cặp thông tin giống backend:
```cpp
const char* DEVICE_ID     = "ESP32_GATE_01";
const char* DEVICE_SECRET = "CHANGE_ME_STRONG_SECRET";
```
ESP32 sẽ tự gọi `/api/device/token` để lấy access token và tự refresh trước khi hết hạn.

#### 2.4. Mở Firewall (Windows)
```powershell
# Chạy PowerShell với quyền Admin
New-NetFirewallRule -DisplayName "Spring Boot 8080" `
    -Direction Inbound -LocalPort 8080 -Protocol TCP -Action Allow
```

#### 2.5. Chạy server
```bash
./mvnw spring-boot:run

# Hoặc
mvn spring-boot:run
```

#### 2.6. Kiểm tra
```
http://localhost:8080              → Dashboard
http://localhost:8080/api/ping     → {"status":"OK"}
```

### Bước 3: Setup ESP8266

#### 3.1. Cài đặt Arduino IDE và thư viện
1. Tải Arduino IDE: https://www.arduino.cc/en/software
2. Cài board ESP8266:
   - File → Preferences → Additional Board URLs:
   ```
   http://arduino.esp8266.com/stable/package_esp8266com_index.json
   ```
3. Tools → Manage Libraries, cài:
   - `MFRC522` by GithubCommunity
   - `LiquidCrystal I2C` by Frank de Brabander
   - `ArduinoJson` by Benoit Blanchon (v6+)
   - `PCF8575 library` by Renzo Mischianti

#### 3.2. Tìm IP máy tính
```powershell
ipconfig
# Tìm: IPv4 Address. . . : 192.168.0.100  ← Copy IP này
```

#### 3.3. Cấu hình code ESP8266
Mở file `ESP8266_GUIDE.md`, sửa:
```cpp
// WiFi
const char* ssid = "Tenda";                          // ← Tên WiFi của bạn
const char* password = "33336666";                   // ← Password WiFi

// Server - QUAN TRỌNG: Dùng IP thật, KHÔNG dùng localhost!
const char* serverURL = "http://192.168.0.100:8080"; // ← IP từ bước 3.2
const char* buzzerIP = "192.168.0.118";              // ← IP ESP phụ (nếu có)
```

#### 3.4. Upload code
1. Copy toàn bộ code từ `ESP8266_GUIDE.md` vào Arduino IDE
2. Tools → Board → ESP8266 Boards → **NodeMCU 1.0 (ESP-12E Module)**
3. Tools → Port → Chọn COM port của ESP8266
4. Tools → Upload Speed → **115200**
5. Click **Upload** (→)
6. Đợi: `Hard resetting via RTS pin...`

#### 3.5. Kiểm tra Serial Monitor
```
Tools → Serial Monitor → 115200 baud

Log phải có:
✅ WiFi connected!
IP: 192.168.1.50
✅ Server kết nối thành công!
=== System Ready ===
```

### Bước 4: Kết nối phần cứng

#### Sơ đồ kết nối:
```
ESP8266 NodeMCU:
  - D1 (GPIO5)  → SDA (I2C) → LCD + PCF8575
  - D2 (GPIO4)  → SCL (I2C) → LCD + PCF8575
  - D3 (GPIO0)  → RST (RFID)
  - D4 (GPIO2)  → SS/SDA (RFID)
  - D8 (GPIO15) → Servo Vào
  - D0 (GPIO16) → Servo Ra
  - 3.3V        → VCC (RFID, PCF8575)
  - 5V          → VCC (LCD, Servo)
  - GND         → GND (All)

PCF8575 (I2C Address: 0x20):
  - P0 (Pin 0)  → IR Sensor Vào
  - P1 (Pin 1)  → IR Sensor Ra
  - P2 (Pin 2)  → IR Sensor Slot 1
  - P3 (Pin 3)  → IR Sensor Slot 2
  - P4 (Pin 4)  → IR Sensor Slot 3
  - P5 (Pin 5)  → IR Sensor Slot 4

LCD1602 + I2C (Address: 0x27):
  - SDA → D1
  - SCL → D2
  - VCC → 5V
  - GND → GND
```

📝 **Xem chi tiết:** `ESP8266_COMPLETE_SETUP.md`

### Bước 5: Test hệ thống

#### 5.1. Thêm thẻ RFID
```
http://192.168.0.100:8080/rfid-management
→ Thêm thẻ mới với UID (ví dụ: ABC123DEF)
```

#### 5.2. Test xe VÀO
1. Đưa tay che IR sensor vào
2. LCD: "Xe vao - Quet the"
3. Quét thẻ RFID
4. LCD: "Chao mung!" → Servo mở 3 giây
5. LCD: "Empty: 3 | Used: 1"

#### 5.3. Test xe RA
1. Đưa tay che IR sensor ra
2. LCD: "Xe ra - De thanh toan"
3. Quét thẻ RFID
4. LCD hiển thị 3 màn hình:
   - "Xe ra thanh cong | UID:ABC123"
   - "Thoi gian do: | 150 phut"
   - "Phi do xe: | 12500 VND"
5. Servo mở 3 giây
6. LCD: "Empty: 4 | Used: 0"

#### 5.4. Kiểm tra database
```sql
SELECT * FROM used_sessions ORDER BY id DESC LIMIT 5;
```
Phải thấy: time_in, time_out, duration_minutes, parking_fee
spring.datasource.url=jdbc:mysql://localhost:3306/smartparking
spring.datasource.username=root
spring.datasource.password=your_password
spring.datasource.driver-class-name=com.mysql.cj.jdbc.Driver
spring.jpa.show-sql=true
```

### 4. Chạy ứng dụng
```bash
# Clone repository
git clone <repository-url>
cd smartparking

# Build và chạy
mvn clean install
mvn spring-boot:run

# Hoặc chạy file JAR
java -jar target/smartparking-0.0.1-SNAPSHOT.jar
```

### 5. Truy cập ứng dụng
- **Web Dashboard:** http://localhost:8080
- **API Documentation:** Xem bên dưới

## 🔌 API Reference

### Cho ESP8266

#### POST /api/rfid-scan
Xử lý quét thẻ RFID (vào/ra tự động)
```bash
curl -X POST http://localhost:8080/api/rfid-scan \
  -H "Content-Type: application/x-www-form-urlencoded" \
  -d "code=RFID123456"
```

**Response khi xe vào:**
```json
{
  "success": true,
  "message": "Xe vào bãi thành công! Thời gian: 01/01/2024 10:30:00",
  "session": {
    "id": 1,
    "rfidCode": "RFID123456", 
    "status": "IN",
    "timeIn": "2024-01-01T10:30:00",
    "timeOut": null,
    "durationMinutes": 0,
    "parkingFee": "0"
  }
}
```

**Response khi xe ra:**
```json
{
  "success": true,
  "message": "Xe ra bãi thành công!\nThời gian gửi: 120 phút\nTiền gửi xe: 8000 VND",
  "session": {
    "id": 1,
    "rfidCode": "RFID123456",
    "status": "OUT", 
    "timeIn": "2024-01-01T10:30:00",
    "timeOut": "2024-01-01T12:30:00",
    "durationMinutes": 120,
    "parkingFee": "8000"
  }
}
```

#### GET /api/rfid-check
Kiểm tra thẻ RFID có hợp lệ không
```bash
curl "http://localhost:8080/api/rfid-check?code=RFID123456"
```

#### GET /api/status  
Lấy trạng thái hiện tại của bãi xe
```bash
curl "http://localhost:8080/api/status"
```

### Cho Web Interface

#### POST /add-rfid
Thêm thẻ RFID mới

#### POST /manual-entry  
Xe vào thủ công

## 🖥️ Giao diện Web

### Dashboard chính
- 📊 Thống kê tổng quan (xe trong bãi, tổng RFID, giao dịch)
- 🚗 Danh sách xe đang trong bãi
- ⚡ Thao tác nhanh (thêm RFID, xe vào thủ công)
- 📝 Giao dịch gần đây

### Quản lý RFID
- ➕ Thêm thẻ RFID mới
- 📋 Danh sách tất cả thẻ RFID
- 🔍 Tìm kiếm thẻ
- 🗑️ Xóa thẻ (sẽ triển khai sau)

### Lịch sử giao dịch
- 📊 Thống kê chi tiết
- 🔍 Lọc theo RFID, trạng thái, ngày
- 💰 Tính tổng thu nhập
- 📥 Xuất Excel (sẽ triển khai sau)

## 🔧 Cấu hình ESP8266

Chi tiết cấu hình phần cứng và code Arduino xem file: **[ESP8266_GUIDE.md](ESP8266_GUIDE.md)**

### Kết nối cơ bản:
```
RFID RC522    ESP8266
VCC     -->   3.3V
RST     -->   D3  
GND     -->   GND
MISO    -->   D6
MOSI    -->   D7
SCK     -->   D5
SDA     -->   D8

LED Xanh  -->   D1 (GPIO5)
LED Đỏ    -->   D2 (GPIO4)  
Buzzer    -->   D0 (GPIO16)
```

## 💰 Cách tính tiền gửi xe

- **Giờ đầu tiên:** 5,000 VND
- **Mỗi giờ tiếp theo:** 3,000 VND

**Ví dụ:**
- Gửi 30 phút → 5,000 VND
- Gửi 90 phút → 5,000 + 3,000 = 8,000 VND  
- Gửi 150 phút → 5,000 + 3,000 + 3,000 = 11,000 VND

## 🗂️ Cấu trúc dự án

```
smartparking/
├── src/main/java/com/example/smartparking/
│   ├── SmartparkingApplication.java      # Main class
│   ├── controller/
│   │   └── ParkingController.java        # REST API & Web endpoints
│   ├── service/
│   │   └── ParkingService.java          # Business logic
│   ├── model/
│   │   ├── RfidTag.java                 # Entity thẻ RFID
│   │   └── UsedSession.java             # Entity phiên gửi xe
│   └── repository/
│       ├── RfidTagRepository.java       # JPA Repository
│       └── UsedSessionRepository.java   # JPA Repository
├── src/main/resources/
│   ├── application.properties           # Cấu hình ứng dụng
│   └── templates/                       # Thymeleaf templates
│       ├── dashboard.html               # Trang chủ
│       ├── rfid-management.html         # Quản lý RFID  
│       └── parking-history.html         # Lịch sử giao dịch
├── ESP8266_GUIDE.md                     # Hướng dẫn ESP8266
└── README.md                            # File này
```

## 🚧 Các tính năng sẽ phát triển

- [ ] **Xóa/sửa thẻ RFID**
- [ ] **Xuất báo cáo Excel**  
- [ ] **Thống kê theo ngày/tháng**
- [ ] **Backup/restore database**
- [ ] **Gửi email thông báo** 
- [ ] **Tích hợp camera nhận diện biển số**
- [ ] **Mobile app**
- [ ] **Thanh toán online**

## 🤝 Đóng góp

1. Fork dự án
2. Tạo feature branch (`git checkout -b feature/AmazingFeature`)
3. Commit changes (`git commit -m 'Add some AmazingFeature'`)  
4. Push to branch (`git push origin feature/AmazingFeature`)
5. Tạo Pull Request

## 📞 Liên hệ hỗ trợ

- **Issues:** Tạo issue trên GitHub
- **Email:** your-email@example.com
- **Documentation:** Xem các file .md trong dự án

## 📄 License

Distributed under the MIT License. See `LICENSE` for more information.

---

⭐ **Star** dự án này nếu nó hữu ích cho bạn!