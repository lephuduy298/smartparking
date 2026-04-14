
# Biểu đồ tuần tự — SmartParking

Tài liệu này chứa hai biểu đồ tuần tự mô tả logic khi xe vào và khi xe ra. Tôi cung cấp cả phiên bản Mermaid (dễ xem nhanh trong Markdown) và PlantUML (dễ xuất ảnh bằng extension PlantUML).

---

## 1) Xe vào (Vehicle entry)

Mô tả ngắn: tài xế đưa thẻ (RFID) gần đầu đọc (ESP8266). Đầu đọc gửi mã thẻ tới `ParkingController`. Controller kiểm tra thẻ và chỗ trống qua `ParkingService` / `RfidTagRepository`, tạo `UsedSession` mới nếu hợp lệ, mở barrier và gửi cập nhật lên dashboard qua `WebSocketService`.

Mermaid:

```mermaid
sequenceDiagram
	participant Driver as Tài xế
	participant ESP as RFID/ESP8266
	participant Ctrl as ParkingController
	participant Service as ParkingService
	participant Repo as RfidTagRepository
	participant SessionRepo as UsedSessionRepository
	participant Barrier as Barrier (cổng)
	participant WS as WebSocketService
	participant Dashboard as Dashboard

	Note over Driver,ESP: 1. Tài xế đến cổng, đưa thẻ gần đầu đọc
	Driver->>ESP: 2. Đọc mã thẻ (UID)
	ESP->>Ctrl: 3. Gửi request: /api/parking/entry { tagId }
	Ctrl->>Service: 4. Xác thực thẻ và kiểm tra chỗ trống
	Service->>Repo: 5. Kiểm tra RfidTag (active, allowed)
	Repo-->>Service: 5.1 Trả về thông tin thẻ
	Service->>SessionRepo: 6. Kiểm tra số lượng chỗ còn trống / tạo UsedSession tạm
	alt Thẻ hợp lệ và còn chỗ
		Service-->>Ctrl: 7.1 Trả về success + sessionId
		Ctrl->>Barrier: 8. Mở barrier (openGate)
		Barrier-->>Ctrl: 8.1 Trạng thái: opened
		Ctrl->>WS: 9. Gửi cập nhật trạng thái bãi (vehicleEntered, sessionId)
		WS-->>Dashboard: 9.1 Cập nhật giao diện
		Ctrl-->>ESP: 10. Trả về ACK (mở cổng)
	else Thẻ không hợp lệ hoặc đầy
		Service-->>Ctrl: 7.2 Trả về error (deny)
		Ctrl-->>ESP: 11. Trả về NACK (deny, message)
		Ctrl->>WS: 12. Gửi cảnh báo lên dashboard
	end

	Note over Dashboard: 13. Lưu lịch sử & hiển thị thông tin
```

PlantUML (tùy chọn export):

```plantuml
@startuml
actor "Tài xế" as Driver
participant "RFID/ESP8266" as ESP
participant "ParkingController" as Ctrl
participant "ParkingService" as Service
participant "RfidTagRepository" as Repo
participant "UsedSessionRepository" as SessionRepo
participant "Barrier (cổng)" as Barrier
participant "WebSocketService" as WS
participant "Dashboard" as Dashboard

Driver -> ESP: Đưa thẻ
ESP -> Ctrl: POST /api/parking/entry {tagId}
Ctrl -> Service: validateEntry(tagId)
Service -> Repo: findByTagId(tagId)
Repo --> Service: tag
Service -> SessionRepo: createSessionIfAvailable(tag)
alt success
	Service --> Ctrl: sessionId
	Ctrl -> Barrier: openGate(sessionId)
	Barrier --> Ctrl: opened
	Ctrl -> WS: notify(vehicleEntered, sessionId)
	WS --> Dashboard: update
	Ctrl --> ESP: ACK (open)
else deny
	Service --> Ctrl: deny(reason)
	Ctrl --> ESP: NACK (deny)
	Ctrl -> WS: notify(alert)
end

@enduml
```

---

## 2) Xe ra (Vehicle exit)

Mô tả ngắn: tài xế chạm thẻ khi rời bãi. Hệ thống dò session đang dùng (UsedSession), tính phí, đóng session (mark end time), mở barrier và cập nhật dashboard.

Mermaid:

```mermaid
sequenceDiagram
	participant Driver as Tài xế
	participant ESP as RFID/ESP8266
	participant Ctrl as ParkingController
	participant Service as ParkingService
	participant SessionRepo as UsedSessionRepository
	participant Payment as PaymentService
	participant Barrier as Barrier (cổng)
	participant WS as WebSocketService
	participant Dashboard as Dashboard

	Note over Driver,ESP: 1. Tài xế tới lối ra, đưa thẻ
	Driver->>ESP: 2. Đọc mã thẻ
	ESP->>Ctrl: 3. Gửi request: /api/parking/exit { tagId }
	Ctrl->>Service: 4. Tìm UsedSession đang mở theo tagId
	Service->>SessionRepo: 5. getActiveSession(tagId)
	SessionRepo-->>Service: 5.1 Trả về session
	alt Tồn tại session
		Service->>Payment: 6. Tính phí (từ startTime tới now)
		Payment-->>Service: 6.1 Trả về amount
		Service->>SessionRepo: 7. Đóng session (set endTime, amount)
		Service-->>Ctrl: 8. Trả về success + amount
		Ctrl->>Barrier: 9. Mở barrier
		Barrier-->>Ctrl: 9.1 Opened
		Ctrl->>WS: 10. Gửi cập nhật (vehicleExited, amount)
		WS-->>Dashboard: 10.1 Cập nhật dữ liệu
		Ctrl-->>ESP: 11. ACK (open)
	else Không có session
		Service-->>Ctrl: 12. Trả về error (no active session)
		Ctrl-->>ESP: 13. NACK (deny)
		Ctrl->>WS: 14. Gửi cảnh báo
	end

	Note over Dashboard: 15. Lưu lịch sử & hiển thị doanh thu
```

PlantUML (tùy chọn export):

```plantuml
@startuml
actor "Tài xế" as Driver
participant "RFID/ESP8266" as ESP
participant "ParkingController" as Ctrl
participant "ParkingService" as Service
participant "UsedSessionRepository" as SessionRepo
participant "PaymentService" as Payment
participant "Barrier (cổng)" as Barrier
participant "WebSocketService" as WS
participant "Dashboard" as Dashboard

Driver -> ESP: Đưa thẻ
ESP -> Ctrl: POST /api/parking/exit {tagId}
Ctrl -> Service: findActiveSession(tagId)
Service -> SessionRepo: getActiveSession(tagId)
SessionRepo --> Service: session
alt session exists
	Service -> Payment: calculateFee(session)
	Payment --> Service: amount
	Service -> SessionRepo: closeSession(session, amount)
	Service --> Ctrl: success(amount)
	Ctrl -> Barrier: openGate
	Barrier --> Ctrl: opened
	Ctrl -> WS: notify(vehicleExited, amount)
	WS --> Dashboard: update
	Ctrl --> ESP: ACK (open)
else no session
	Service --> Ctrl: error(no session)
	Ctrl --> ESP: NACK (deny)
	Ctrl -> WS: notify(alert)
end

@enduml
```

---

Ghi chú và cách xuất:
- Mermaid: nhiều trình xem Markdown (VS Code) sẽ render trực tiếp. Nếu không thấy, cài extension hỗ trợ Mermaid.
- PlantUML: dùng extension PlantUML hoặc PlantUML server để xuất PNG/SVG từ khối `@startuml`...`@enduml`.
- Túi ý triển khai: các endpoint REST đề xuất là `/api/parking/entry` và `/api/parking/exit`. Logic xác thực, tạo/đóng session và gửi WebSocket đã được mô tả bên trên.

If you want, tôi có thể: (1) chuyển các mô tả bước thành sequence diagram bằng tiếng Anh; (2) tạo ảnh PNG từ PlantUML và thêm vào repo; (3) cập nhật controller/service với các endpoint tương ứng.

---

## 3) Biểu diễn ASCII-style (dùng '|' và '--' giống ảnh)

Dưới đây là hai biểu đồ tuần tự vẽ bằng ký tự thẳng (ASCII) — sử dụng '|' làm lifeline và '-->' / '---' làm mũi tên. Bạn có thể copy trực tiếp vào tài liệu hoặc terminal để xem nhanh.

Xe vào (Vehicle entry) — Mermaid sequence diagram (chuẩn):

```mermaid
sequenceDiagram
	participant Driver as Tài xế
	participant ESP as RFID/ESP8266
	participant Ctrl as ParkingController
	participant Service as ParkingService
	participant Repo as RfidTagRepository
	participant SessionRepo as UsedSessionRepository
	participant Barrier as Barrier
	participant WS as WebSocketService
	participant Dashboard as Dashboard

	Driver->>ESP: 1. Thẻ (UID)
	ESP->>Ctrl: 2. POST /api/parking/entry { tagId }
	Ctrl->>Service: 3. validateEntry(tagId)
	Service->>Repo: 4. findByTagId(tagId)
	Repo-->>Service: 5. tag details
	Service->>SessionRepo: 6. createSession(tag)
	SessionRepo-->>Service: 7. created session
	Service-->>Ctrl: 8. success(sessionId)
	Ctrl->>Barrier: 9. openGate(sessionId)
	Barrier-->>Ctrl: 10. opened
	Ctrl->>WS: 11. notify(vehicleEntered, sessionId)
	WS-->>Dashboard: 12. update
	Ctrl-->>ESP: 13. ACK (open)
```

PlantUML equivalent:

```plantuml
@startuml
actor "Tài xế" as Driver
participant "RFID/ESP8266" as ESP
participant "ParkingController" as Ctrl
participant "ParkingService" as Service
participant "RfidTagRepository" as Repo
participant "UsedSessionRepository" as SessionRepo
participant "Barrier" as Barrier
participant "WebSocketService" as WS
participant "Dashboard" as Dashboard

Driver -> ESP: Thẻ (UID)
ESP -> Ctrl: POST /api/parking/entry {tagId}
Ctrl -> Service: validateEntry(tagId)
Service -> Repo: findByTagId(tagId)
Repo --> Service: tag details
Service -> SessionRepo: createSession(tag)
SessionRepo --> Service: created session
Service --> Ctrl: success(sessionId)
Ctrl -> Barrier: openGate(sessionId)
Barrier --> Ctrl: opened
Ctrl -> WS: notify(vehicleEntered, sessionId)
WS --> Dashboard: update
Ctrl --> ESP: ACK (open)

@enduml
```

Xe ra (Vehicle exit) — Mermaid sequence diagram (chuẩn):

```mermaid
sequenceDiagram
	participant Driver as Tài xế
	participant ESP as RFID/ESP8266
	participant Ctrl as ParkingController
	participant Service as ParkingService
	participant SessionRepo as UsedSessionRepository
	participant Payment as PaymentService
	participant Barrier as Barrier
	participant WS as WebSocketService
	participant Dashboard as Dashboard

	Driver->>ESP: 1. Thẻ (UID)
	ESP->>Ctrl: 2. POST /api/parking/exit { tagId }
	Ctrl->>Service: 3. findActiveSession(tagId)
	Service->>SessionRepo: 4. getActiveSession(tagId)
	SessionRepo-->>Service: 5. session
	Service->>Payment: 6. calculateFee(session)
	Payment-->>Service: 7. amount
	Service->>SessionRepo: 8. closeSession(session, amount)
	Service-->>Ctrl: 9. success(amount)
	Ctrl->>Barrier: 10. openGate
	Barrier-->>Ctrl: 11. opened
	Ctrl->>WS: 12. notify(vehicleExited, amount)
	WS-->>Dashboard: 13. update
	Ctrl-->>ESP: 14. ACK (open)
```

PlantUML equivalent:

```plantuml
@startuml
actor "Tài xế" as Driver
participant "RFID/ESP8266" as ESP
participant "ParkingController" as Ctrl
participant "ParkingService" as Service
participant "UsedSessionRepository" as SessionRepo
participant "PaymentService" as Payment
participant "Barrier" as Barrier
participant "WebSocketService" as WS
participant "Dashboard" as Dashboard

Driver -> ESP: Thẻ (UID)
ESP -> Ctrl: POST /api/parking/exit {tagId}
Ctrl -> Service: findActiveSession(tagId)
Service -> SessionRepo: getActiveSession(tagId)
SessionRepo --> Service: session
Service -> Payment: calculateFee(session)
Payment --> Service: amount
Service -> SessionRepo: closeSession(session, amount)
Service --> Ctrl: success(amount)
Ctrl -> Barrier: openGate
Barrier --> Ctrl: opened
Ctrl -> WS: notify(vehicleExited, amount)
WS --> Dashboard: update
Ctrl --> ESP: ACK (open)

@enduml
```

Ghi chú: đây là bản minh hoạ nhanh bằng ký tự. Nếu bạn muốn tôi căn chỉnh chính xác khoảng cách giữa các cột, chuyển thành định dạng mã cố định (monospace) với chiều rộng cột cụ thể, hoặc tạo một ảnh ASCII lớn hơn theo kích thước ảnh gốc, tôi sẽ làm tiếp.
