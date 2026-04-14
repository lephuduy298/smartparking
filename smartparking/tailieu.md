# TÀI LIỆU KỸ THUẬT HỆ THỐNG BÃI ĐỖ XE THÔNG MINH
**Smart Parking System - Technical Documentation**
---

## 1. TỔNG QUAN HỆ THỐNG

### 1.1. Giới thiệu
Hệ thống Smart Parking là giải pháp quản lý bãi đỗ xe tự động, kết hợp giữa phần cứng (ESP8266, cảm biến) và phần mềm (Web Application) để giám sát, điều khiển và quản lý bãi đỗ xe theo thời gian thực.

### 1.2. Mục tiêu
- Tự động hóa quy trình xe vào/ra
- Quản lý thẻ RFID truy cập
- Giám sát trạng thái bãi xe real-time
- Tính toán phí đỗ xe tự động
- Lưu trữ lịch sử giao dịch

### 1.3. Phạm vi
- **Sức chứa:** 4 vị trí đỗ xe
- **Kiểm soát:** 2 cổng (vào/ra) với servo motor
- **Cảm biến:** 6 cảm biến hồng ngoại (2 cổng + 4 slot)
- **Nhận diện:** RFID RC522
- **Hiển thị:** LCD 1602 I2C

---

## 2. KIẾN TRÚC HỆ THỐNG

### 2.1. Sơ đồ tổng quan

```
┌─────────────────────────────────────────────────────────────────┐
│                        HỆ THỐNG TỔNG THỂ                        │
└─────────────────────────────────────────────────────────────────┘

┌──────────────────────┐           ┌──────────────────────┐
│   NGƯỜI DÙNG/        │           │   QUẢN TRỊ VIÊN      │
│   CHỦ XE             │           │   (Web Dashboard)    │
└──────┬───────────────┘           └──────┬───────────────┘
       │                                  │
       │ Quét thẻ RFID                    │ Quản lý/Giám sát
       │                                  │
       ▼                                  ▼
┌──────────────────────────────────────────────────────────┐
│              ESP8266 HARDWARE LAYER                      │
│  ┌──────────┐  ┌──────────┐  ┌──────────┐                │
│  │  RFID    │  │   LCD    │  │  Servo   │                │
│  │  RC522   │  │  1602    │  │  Motors  │                │
│  └──────────┘  └──────────┘  └──────────┘                │
│  ┌──────────┐  ┌──────────┐                              │
│  │   IR     │  │  PCF8575 │                              │
│  │ Sensors  │  │ Expander │                              │
│  └──────────┘  └──────────┘                              │
└─────────────────┬────────────────────────────────────────┘
                  │
                  │ HTTP/JSON over WiFi
                  │
┌─────────────────▼────────────────────────────────────────┐
│         WEB APPLICATION LAYER (Spring Boot)              │
│  ┌──────────────────────────────────────────────────┐    │
│  │         REST API Controllers                     │    │
│  │  /api/rfid-scan | /api/sensor-update | /api/*    │    │ 
│  └──────────────┬───────────────────────────────────┘    │
│                 │                                        │
│  ┌──────────────▼───────────────────────────────────┐    │
│  │         Business Logic (Services)                │    │
│  │  ParkingService | WebSocketService               │    │
│  └──────────────┬───────────────────────────────────┘    │
│                 │                                        │
│  ┌──────────────▼───────────────────────────────────┐    │
│  │         Data Access Layer (JPA/Hibernate)        │    │
│  │  RfidTagRepository | UsedSessionRepository       │    │
│  └──────────────┬───────────────────────────────────┘    │
└─────────────────┼────────────────────────────────────────┘
                  │
                  ▼
          ┌──────────────┐
          │    MySQL     │
          │   Database   │
          └──────────────┘
                  │
                  │ Real-time Updates
                  ▼
          ┌──────────────┐
          │   WebSocket  │
          │   (STOMP)    │
          └──────────────┘
```

### 2.2. Các thành phần chính

#### **Tầng Phần cứng (Hardware Layer)**
- ESP8266 NodeMCU: Bộ điều khiển chính
- RFID RC522: Đọc thẻ RFID
- PCF8575: Mở rộng I/O cho 6 cảm biến
- LCD 1602 + I2C: Hiển thị thông tin
- 2 Servo Motor: Điều khiển cổng vào/ra
- 6 IR Sensors: Phát hiện xe

#### **Tầng Ứng dụng (Application Layer)**
- Spring Boot 3.5.6
- Java 17
- MySQL Database
- WebSocket (STOMP protocol)
- Thymeleaf Template Engine

---

## 3. PHÂN TÍCH WEB APPLICATION

| Endpoint | Method | Mô tả |
|----------|--------|-------|
| `/api/rfid-scan` | POST | Xử lý quét thẻ RFID (xe vào/ra) |
| `/api/sensor-update` | POST | Nhận trạng thái cảm biến từ ESP8266 |
| `/api/ping` | GET | Health check |
| `/api/status` | GET | Lấy trạng thái hiện tại |
| `/api/gate-command` | GET | ESP8266 lấy lệnh mở cổng |
| `/api/open-gate` | POST | Web gửi lệnh mở cổng |
| `/api/recent-sessions` | GET | Lấy 10 giao dịch gần nhất |

#### **B. Service Layer**

**ParkingService - Xử lý logic nghiệp vụ:**
- Quản lý luồng xe vào/ra
- Validate thẻ RFID
- Tính toán phí đỗ xe
- Quản lý session

**WebSocketService - Real-time communication:**
- Broadcast trạng thái cảm biến
- Thông báo xe vào/ra
- Cập nhật danh sách xe trong bãi
- Điều khiển cổng từ xa

### 3.4. Giao diện Web

#### **Dashboard (Trang chủ)**
**Chức năng:**
- Hiển thị thống kê tổng quan (xe trong bãi, chỗ trống, tổng RFID)
- Sơ đồ trực quan 4 vị trí đỗ xe
- Danh sách xe đang trong bãi
- 10 giao dịch gần nhất
- Thêm thẻ RFID/xe vào thủ công

**Tính năng Real-time:**
- Cập nhật trạng thái chỗ đỗ khi cảm biến thay đổi
- Popup thông báo khi xe vào/ra
- Hiển thị thời gian và phí đỗ xe

#### **RFID Management**
**Chức năng:**
- Thêm/xóa/sửa thẻ RFID
- Tìm kiếm thẻ
- Xem lịch sử sử dụng thẻ
- Thống kê số lượng thẻ

#### **Parking History**
**Chức năng:**
- Xem toàn bộ lịch sử giao dịch
- Lọc theo: RFID, trạng thái, khoảng thời gian
- Tính tổng doanh thu
- Xuất báo cáo (tính năng mở rộng)

---

## 4. PHÂN TÍCH ESP8266 CONTROLLER (PCF)

### 4.1. Vai trò và chức năng

ESP8266 đóng vai trò là **Gateway Controller** kết nối giữa phần cứng (sensors, actuators) và phần mềm (Web Server).

**Nhiệm vụ chính:**
1. Đọc dữ liệu từ cảm biến
2. Xử lý thẻ RFID
3. Gửi request HTTP lên server
4. Nhận phản hồi và điều khiển thiết bị
5. Hiển thị thông tin trên LCD

### 4.2. Cấu hình phần cứng

### 4.4. Cơ chế hoạt động

#### **Loop chính (main loop):**

```
Mỗi chu kỳ (100ms):
├─ [1] Gửi trạng thái cảm biến lên server (mỗi 2s)
├─ [2] Kiểm tra lệnh mở cổng từ web (mỗi 1s)
├─ [3] Cập nhật LCD nếu slot thay đổi
├─ [4] Nhận tín hiệu từ ESP phụ (gas alert)
├─ [5] Xử lý xe VÀO
│   └─ IR Vào = 0
│       ├─ Kiểm tra chỗ trống
│       ├─ Đợi quét RFID (7s)
│       ├─ Gửi UID lên server
│       ├─ Parse JSON response
│       ├─ MỞ CỔNG NGAY (không đợi server)
│       └─ Hiển thị thông báo LCD
└─ [6] Xử lý xe RA
    └─ IR Ra = 0
        ├─ Đợi quét RFID (7s)
        ├─ Gửi UID lên server
        ├─ Parse JSON response
        ├─ Hiển thị thông báo (không hiển thị tiền)
        └─ Chờ lệnh mở cổng từ web
```

## 6. SỞ ĐỒ USE CASE

### 6.1. Actors (Tác nhân)

1. **Chủ xe (Vehicle Owner)**
2. **Quản trị viên (Admin)**
3. **Hệ thống ESP8266 (System)**

### 6.2. Use Case Diagram

```
                          SMART PARKING SYSTEM

┌────────────────────────────────────────────────────────────────┐
│                                                                │
│  ┌──────────┐                                                  │
│  │  Chủ xe  │                                                  │
│  └─────┬────┘                                                  │
│        │                                                       │
│        │    ┌──────────────────────────────────────────┐       │
│        ├───>│  UC-01: Xe vào bãi                       │       │
│        │    │  - Phát hiện xe tại cổng vào             │       │
│        │    │  - Quét thẻ RFID                         │       │
│        │    │  - Xác thực thẻ                          │       │
│        │    │  - Mở cổng tự động                       │       │
│        │    └──────────────────────────────────────────┘       │
│        │                                                       │
│        │    ┌──────────────────────────────────────────┐       │
│        └───>│  UC-02: Xe ra khỏi bãi                   │       │
│             │  - Phát hiện xe tại cổng ra              │       │
│             │  - Quét thẻ RFID                         │       │
│             │  - Tính phí đỗ xe                        │       │
│             │  - Hiển thị thông tin thanh toán         │       │
│             │  - Chờ xác nhận mở cổng từ web           │       │
│             └──────────────────────────────────────────┘       │
│                                                                │
│  ┌──────────────┐                                              │
│  │  Quản trị    │                                              │
│  │    viên      │                                              │
│  └──────┬───────┘                                              │
│         │                                                      │
│         │    ┌─────────────────────────────────────────┐       │
│         ├───>│  UC-03: Quản lý thẻ RFID                │       │
│         │    │  - Thêm thẻ mới                         │       │
│         │    │  - Xóa thẻ                              │       │
│         │    │  - Tìm kiếm thẻ                         │       │
│         │    │  - Xem lịch sử sử dụng thẻ             │        │
│         │    └─────────────────────────────────────────┘       │
│         │                                                      │
│         │    ┌─────────────────────────────────────────┐       │
│         ├───>│  UC-04: Giám sát bãi xe                 │       │
│         │    │  - Xem trạng thái real-time             │       │
│         │    │  - Theo dõi xe trong bãi                │       │
│         │    │  - Xem sơ đồ 4 vị trí đỗ               │        │
│         │    └─────────────────────────────────────────┘       │
│         │                                                      │
│         │    ┌─────────────────────────────────────────┐       │
│         ├───>│  UC-05: Xem lịch sử giao dịch           │       │
│         │    │  - Lọc theo thời gian/RFID/trạng thái   │       │
│         │    │  - Xem chi tiết từng giao dịch          │       │
│         │    │  - Tính tổng doanh thu                  │       │
│         │    └─────────────────────────────────────────┘       │
│         │                                                      │
│         │    ┌─────────────────────────────────────────┐       │
│         └───>│  UC-06: Điều khiển cổng từ xa           │       │
│              │  - Mở cổng vào thủ công                 │       │
│              │  - Mở cổng ra (sau thanh toán)          │       │
│              └─────────────────────────────────────────┘       │
│                                                                │
│  ┌──────────────┐                                              │
│  │  Hệ thống    │                                              │
│  │  ESP8266     │                                              │
│  └──────┬───────┘                                              │
│         │                                                      │
│         │    ┌─────────────────────────────────────────┐       │
│         ├───>│  UC-07: Giám sát cảm biến               │       │
│         │    │  - Đọc 6 IR sensors                     │       │
│         │    │  - Gửi trạng thái lên server (2s/lần)   │       │
│         │    │  - Cập nhật LCD                         │       │
│         │    └─────────────────────────────────────────┘       │
│         │                                                      │
│         │    ┌─────────────────────────────────────────┐       │
│         └───>│  UC-08: Cảnh báo khí gas                │       │
│              │  - Nhận tín hiệu từ ESP phụ             │       │
│              │  - Hiển thị cảnh báo LCD                │       │
│              │  - Kích hoạt buzzer                     │       │
│              └─────────────────────────────────────────┘       │
│                                                                │
└────────────────────────────────────────────────────────────────┘
```

### 6.3. Chi tiết Use Cases

#### **UC-01: Xe vào bãi**

**Điều kiện tiên quyết:** 
- Bãi xe còn chỗ trống
- Thẻ RFID hợp lệ

**Luồng chính:**
1. Cảm biến IR cổng vào phát hiện xe (IR = 0)
2. LCD hiển thị "Xe vao - Quet the"
3. Chủ xe quét thẻ RFID
4. ESP8266 đọc UID và gửi POST request lên server
5. Server kiểm tra thẻ RFID trong database
6. Server tạo session mới với status = "IN", lưu time_in
7. Server response success = true
8. ESP8266 MỞ CỔNG VÀO NGAY LẬP TỨC (không đợi response)
9. LCD hiển thị "Chao mung!"
10. Servo giữ mở 5 giây, sau đó đóng
11. Server broadcast event qua WebSocket
12. Web UI hiển thị popup "Xe vào" và cập nhật danh sách

**Luồng thay thế:**
- 5a. Thẻ không hợp lệ → Hiển thị lỗi, không mở cổng
- 1a. Bãi đầy → LCD "Bai da day!", kích buzzer FULL

#### **UC-02: Xe ra khỏi bãi**

**Điều kiện tiên quyết:** 
- Xe đang trong bãi (có session ACTIVE)

**Luồng chính:**
1. Cảm biến IR cổng ra phát hiện xe
2. LCD hiển thị "Xe ra - Quet the"
3. Chủ xe quét thẻ RFID
4. ESP8266 gửi UID lên server
5. Server tìm session với RFID và status = "IN"
6. Server cập nhật time_out = now
7. Server tính duration_minutes = time_out - time_in
8. Server tính parking_fee theo công thức
9. Server cập nhật status = "OUT"
10. Server response với session đầy đủ (fee, duration)
11. ESP8266 hiển thị LCD "Xe ra thanh cong"
12. Server broadcast event qua WebSocket
13. Web UI hiển thị popup với thông tin:
    - Thời gian đỗ: X phút
    - Phí đỗ xe: Y VND
    - Nút "Mở cổng ra"
14. Admin click "Mở cổng ra"
15. Web gửi POST /api/open-gate?gate=exit
16. Server lưu command = "EXIT"
17. ESP8266 poll /api/gate-command, nhận "EXIT"
18. ESP8266 mở cổng ra, giữ 5 giây
19. LCD hiển thị "Tam biet!"

---

## 7. THUẬT TOÁN VÀ LUỒNG XỬ LÝ

### 7.1. Thuật toán tính phí đỗ xe

**Công thức:**
```
Phí tối thiểu (0-1 phút): 5,000 VND
Từ phút thứ 2 trở đi: 5,000 + (phút - 1) × 1,000 VND

Ví dụ:
- 0 phút:   5,000 VND
- 1 phút:   5,000 VND
- 2 phút:   6,000 VND
- 30 phút: 34,000 VND
- 60 phút: 64,000 VND
```

### 7.2. Thuật toán xử lý RFID Scan

**Flowchart:**

```
                 START
                   │
                   ▼
        ┌──────────────────────┐
        │ Nhận RFID code       │
        └──────────┬───────────┘
                   │
                   ▼
        ┌──────────────────────┐
        │ Kiểm tra thẻ hợp lệ? │
        └─────┬────────────┬───┘
              │ NO         │ YES
              ▼            │
        ┌─────────┐        │
        │ Return  │        │
        │ Error   │        │
        └─────────┘        │
                           ▼
                ┌──────────────────────┐
                │ Tìm session ACTIVE   │
                │ với RFID này?        │
                └─────┬────────────┬───┘
                      │            │
                  Có  │            │ Không
                      ▼            ▼
              ┌─────────────┐  ┌─────────────┐
              │  XE RA      │  │  XE VÀO     │
              └──────┬──────┘  └──────┬──────┘
                     │                │
                     ▼                ▼
          ┌──────────────────┐ ┌──────────────────┐
          │ Cập nhật:        │ │ Tạo session mới: │
          │ - time_out       │ │ - rfid_code      │
          │ - status = OUT   │ │ - time_in        │
          │ - duration       │ │ - status = IN    │
          │ - parking_fee    │ └──────┬───────────┘
          └──────┬───────────┘        │
                 │                    │
                 ▼                    ▼
          ┌──────────────────┐ ┌──────────────────┐
          │ Response:        │ │ Response:        │
          │ - success=true   │ │ - success=true   │
          │ - session data   │ │ - message        │
          │ - duration       │ └──────────────────┘
          │ - fee            │
          └──────────────────┘
                 │
                 ▼
          ┌──────────────────┐
          │ Broadcast        │
          │ WebSocket event  │
          └──────────────────┘
                 │
                 ▼
                END
```

### 7.3. Thuật toán cập nhật trạng thái cảm biến

**Luồng xử lý:**

```
ESP8266 (Mỗi 2 giây):
│
├─ Đọc 6 cảm biến từ PCF8575
│  ├─ IR Vào (pin 0)
│  ├─ IR Ra (pin 1)
│  ├─ Slot 1 (pin 2)
│  ├─ Slot 2 (pin 3)
│  ├─ Slot 3 (pin 4)
│  └─ Slot 4 (pin 5)
│
├─ Tạo payload:
│  "parking1=true&parking2=false&parking3=true&parking4=false
│   &gateEntry=false&gateExit=false"
│
├─ POST /api/sensor-update
│
└─ Server nhận và xử lý:
   ├─ Parse parameters
   ├─ Tạo ParkingStatus object
   ├─ Broadcast qua WebSocket
   │  └─ /topic/sensor-status
   │
   └─ Web UI nhận và cập nhật:
      ├─ Cập nhật màu sắc 4 slots
      ├─ Cập nhật badge (Trống/Có xe)
      └─ Cập nhật số liệu thống kê
```

## 8. CƠ SỞ DỮ LIỆU

### 8.1. Sơ đồ ERD

```
┌─────────────────────────────────┐
│         rfid_tags               │
├─────────────────────────────────┤
│ id (PK)         BIGINT          │
│ rfid_code       VARCHAR(255)    │
└─────────────────────────────────┘
                │
                │ 1
                │
                │ *
                ▼
┌─────────────────────────────────┐
│      used_sessions              │
├─────────────────────────────────┤
│ id (PK)              BIGINT     │
│ rfid_code            VARCHAR    │
│ time_in              DATETIME   │
│ time_out             DATETIME   │
│ status               VARCHAR    │
│ duration_minutes     BIGINT     │
│ parking_fee          DECIMAL    │
└─────────────────────────────────┘
```

### 8.2. Bảng rfid_tags

| Cột | Kiểu | Ràng buộc | Mô tả |
|-----|------|-----------|-------|
| id | BIGINT | PRIMARY KEY, AUTO_INCREMENT | ID tự tăng |
| rfid_code | VARCHAR(255) | NOT NULL, UNIQUE | Mã thẻ RFID |

### 8.3. Bảng used_sessions

| Cột | Kiểu | Ràng buộc | Mô tả |
|-----|------|-----------|-------|
| id | BIGINT | PRIMARY KEY, AUTO_INCREMENT | ID session |
| rfid_code | VARCHAR(255) | NOT NULL | Mã thẻ RFID |
| time_in | DATETIME | NOT NULL | Thời gian vào |
| time_out | DATETIME | NULL | Thời gian ra |
| status | VARCHAR(10) | NOT NULL | "IN" hoặc "OUT" |
| duration_minutes | BIGINT | NULL | Thời gian đỗ (phút) |
| parking_fee | DECIMAL(10,2) | NULL | Phí đỗ xe (VND) |

