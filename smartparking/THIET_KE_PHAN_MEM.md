# Thiết Kế Phần Mềm Dự Án Smart Parking

## 1. Mục tiêu tài liệu
Tài liệu này mô tả thiết kế phần mềm của hệ thống Smart Parking, bao gồm:
- Phần web (Spring Boot + giao diện web)
- Phần firmware ESP32 trong file smartparking.ino

Trong đó, trọng tâm là kiến trúc FreeRTOS trên ESP32: task, queue, mutex, event group, và luồng dữ liệu thời gian thực.

## 2. Tổng quan kiến trúc hệ thống
Hệ thống gồm 2 khối chính:
- Khối Backend/Web:
  - Spring Boot xử lý API, nghiệp vụ gửi xe, tính phí, đồng bộ trạng thái.
  - Web dashboard (Thymeleaf + JS + WebSocket) hiển thị realtime.
- Khối Edge Device (ESP32):
  - Đọc cảm biến IR, đọc RFID, điều khiển servo cổng, hiển thị LCD.
  - Truyền thông HTTP đến backend và nhận lệnh điều khiển.
  - Vận hành đa nhiệm bằng FreeRTOS dual-core.

Mục tiêu thiết kế là tách rõ I/O phần cứng và mạng để hệ thống ổn định, phản hồi nhanh, không block.

## 3. Thiết kế phần web (tóm tắt)
### 3.1 Các thành phần backend
- Controller:
  - ParkingController xử lý API và route giao diện.
  - EspAuthController cấp token cho thiết bị ESP.
- Service:
  - ParkingService xử lý nghiệp vụ vào/ra, session, phí gửi xe.
  - WebSocketService broadcast dữ liệu realtime.
- Config:
  - WebConfig: CORS + interceptor xác thực endpoint nhạy cảm của ESP.
  - WebSocketConfig: endpoint socket cho dashboard và endpoint riêng cho ESP.
- Security:
  - EspTokenService quản lý token cấp phát và hạn sử dụng.
  - EspAuthInterceptor xác thực token cho API ESP.

### 3.2 Dữ liệu và realtime
- Dữ liệu session và RFID lưu bằng JPA (MySQL).
- Khi có sự kiện xe vào/ra, backend đẩy sự kiện qua WebSocket đến dashboard.
- Dashboard cập nhật số lượng xe, danh sách xe trong bãi, giao dịch gần đây theo realtime.

## 4. Thiết kế firmware ESP32 (trọng tâm)
File firmware: [smartparking.ino](smartparking.ino)

## 4.1 Lý do dùng FreeRTOS
ESP32 cần xử lý đồng thời:
- Đọc cảm biến liên tục
- Chờ quét RFID có timeout
- Điều khiển servo theo sự kiện
- Cập nhật LCD
- Gửi HTTP và poll lệnh web
- Nhận cảnh báo gas qua TCP

Nếu dùng một vòng loop tuần tự sẽ dễ bị block. FreeRTOS giúp tách các luồng công việc thành task độc lập, có ưu tiên và có cơ chế đồng bộ.

## 4.2 Phân bố task theo core
Thiết kế dùng xTaskCreatePinnedToCore để gán task vào core cụ thể:
- Core 1 (I/O phần cứng):
  - taskSensorRead
  - taskRfidRead
  - taskGateControl
  - taskLcdUpdate
- Core 0 (mạng):
  - taskNetworkComm
  - taskGasMonitor

Tác dụng:
- Mạng không bị ảnh hưởng bởi thao tác SPI/I2C.
- I/O cảm biến và servo không bị trễ bởi HTTP retry.

## 4.3 Setup hệ thống (hàm setup)
Trong setup, firmware thực hiện các bước khởi tạo theo thứ tự:
1. Khởi tạo Serial để debug.
2. Khởi tạo I2C (LCD + PCF8575), khởi tạo LCD.
3. Khởi tạo PCF8575 và RFID (SPI).
4. Khởi tạo servo và đưa về trạng thái đóng cổng mặc định.
5. Kết nối WiFi và kiểm tra backend qua /api/ping.
6. Bật watchdog task.
7. Tạo đối tượng FreeRTOS:
   - Mutex: xMutexI2C, xMutexSPI, xMutexSerial
   - Queue: xQueueLcd, xQueueRfid, xQueueGate, xQueueSensor
   - Event Group: xEventGroup
8. Tạo task và pin core.

Điểm quan trọng:
- xQueueSensor được tạo kích thước 1 phần tử để luôn giữ mẫu sensor mới nhất.
- Nếu tạo đối tượng RTOS thất bại, hệ thống vào vòng dừng an toàn.

## 4.4 Queue trong dự án
### 4.4.1 xQueueSend và xQueueReceive
- xQueueSend:
  - Đẩy sự kiện RFID vào xQueueRfid để taskNetworkComm gửi backend.
  - Đẩy lệnh mở/đóng cổng vào xQueueGate để taskGateControl xử lý.
  - Đẩy message LCD vào xQueueLcd qua helper lcdSend.
- xQueueReceive:
  - taskGateControl nhận lệnh từ xQueueGate.
  - taskLcdUpdate nhận thông điệp hiển thị từ xQueueLcd.
  - taskNetworkComm nhận sự kiện RFID từ xQueueRfid.

Ý nghĩa:
- Tách producer/consumer rõ ràng.
- Giảm phụ thuộc trực tiếp giữa các task.

### 4.4.2 xQueueOverwrite (được nhấn mạnh)
Được dùng trong taskSensorRead:
- xQueueOverwrite(xQueueSensor, &current)

Lý do chọn:
- Dữ liệu sensor là stream liên tục, backend chỉ cần trạng thái mới nhất.
- Nếu dùng queue đẩy bình thường, dữ liệu cũ có thể tồn đọng và gây trễ.
- Overwrite giữ queue chỉ có 1 bản ghi mới nhất, phù hợp cho telemetry realtime.

### 4.4.3 xQueuePeek (được nhấn mạnh)
Được dùng trong taskNetworkComm:
- xQueuePeek(xQueueSensor, &sData, 0)

Lý do chọn:
- Peek đọc dữ liệu hiện tại nhưng KHÔNG pop khỏi queue.
- Các lần upload tiếp theo vẫn có thể lấy lại mẫu mới nhất nếu chưa có update mới.
- Kết hợp với overwrite tạo mẫu hình 1-slot cache rất hiệu quả:
  - Sensor task luôn ghi đè mẫu mới.
  - Network task đọc không phá dữ liệu.

## 4.5 Mutex trong dự án (được nhấn mạnh)
### 4.5.1 xMutexI2C
Mục đích:
- Bảo vệ bus I2C dùng chung giữa LCD và PCF8575.

Ví dụ:
- readSensors lấy xMutexI2C trước khi đọc PCF8575.
- taskLcdUpdate lấy xMutexI2C trước khi ghi LCD.

Lợi ích:
- Tránh xung đột truy cập I2C từ nhiều task.
- Tránh lỗi hiển thị LCD và đọc cảm biến sai.

### 4.5.2 xMutexSPI
Mục đích:
- Bảo vệ giao tiếp SPI với module RFID RC522.

Ví dụ:
- readRfidUid lấy xMutexSPI trước khi PICC_IsNewCardPresent/PICC_ReadCardSerial.

### 4.5.3 xMutexSerial
Mục đích:
- Đồng bộ log Serial để tránh chèn ký tự từ nhiều task.

Ví dụ:
- Macro LOG lấy mutex trước khi Serial.printf.

Kết quả tổng quát:
- Giữ tính toàn vẹn dữ liệu khi có đa task cùng truy cập tài nguyên dùng chung.

## 4.6 Event Group trong dự án (được nhấn mạnh)
Event bits được định nghĩa:
- EVT_GAS_ALERT
- EVT_WIFI_CONNECTED
- EVT_SERVER_OK
- EVT_ENTRY_DETECTED
- EVT_EXIT_DETECTED
- EVT_SENSOR_CHANGED
- EVT_RFID_PROCESSED

### 4.6.1 xEventGroupSetBits
Dùng để phát sự kiện:
- taskSensorRead set EVT_ENTRY_DETECTED / EVT_EXIT_DETECTED khi IR ổn định qua debounce.
- taskNetworkComm set EVT_WIFI_CONNECTED khi reconnect thành công.
- taskNetworkComm set EVT_RFID_PROCESSED sau khi xử lý request RFID.
- taskGasMonitor set EVT_GAS_ALERT khi nhận GAS_ALERT.

### 4.6.2 xEventGroupWaitBits
Dùng để chờ sự kiện:
- taskRfidRead wait EVT_ENTRY_DETECTED hoặc EVT_EXIT_DETECTED.
- taskRfidRead wait EVT_RFID_PROCESSED (khi xe ra) để đồng bộ với backend.

### 4.6.3 xEventGroupClearBits
Dùng để reset trạng thái sự kiện:
- Xóa event vào/ra stale sau khi kết thúc một chu kỳ xử lý.
- Xóa EVT_GAS_ALERT khi nhận GAS_SAFE.
- Xóa EVT_WIFI_CONNECTED khi mất mạng.

Nhận xét thiết kế:
- Event Group rất hợp cho cơ chế signal nhanh giữa task.
- Queue dùng cho payload; Event Group dùng cho có/không (signal) là sự phân tách đúng chuẩn.

## 4.7 Luồng nghiệp vụ chính trên ESP32
### 4.7.1 Luồng xe vào
1. taskSensorRead phát hiện IR vào (debounce) và set EVT_ENTRY_DETECTED.
2. taskRfidRead nhận event, hiển thị yêu cầu quét thẻ.
3. Quét RFID thành công -> đẩy evt vào xQueueRfid và mở cổng vào qua xQueueGate.
4. taskNetworkComm lấy evt từ xQueueRfid, gọi API /api/rfid-scan.
5. Sau xử lý, taskNetworkComm set EVT_RFID_PROCESSED.
6. LCD cập nhật trạng thái bãi theo map slot mới.

### 4.7.2 Luồng xe ra
1. taskSensorRead set EVT_EXIT_DETECTED.
2. taskRfidRead chờ quét thẻ, gửi evt vào xQueueRfid.
3. taskNetworkComm gọi /api/rfid-scan, nhận thông tin thanh toán.
4. taskRfidRead chờ EVT_RFID_PROCESSED để đảm bảo đồng bộ.
5. taskNetworkComm poll /api/gate-command, nếu có lệnh EXIT thì mở cổng ra.

### 4.7.3 Luồng đồng bộ sensor
1. taskSensorRead đọc slot mỗi 200ms.
2. update queue sensor bằng xQueueOverwrite (mẫu mới nhất).
3. taskNetworkComm mỗi 2s xQueuePeek mẫu hiện tại và gọi /api/sensor-update.

## 4.8 Xử lý đồng thời và an toàn hệ thống
- Debounce cảm biến bằng bộ đếm liên tiếp để giảm false trigger.
- Watchdog cho từng task để phát hiện treo.
- Retry HTTP và reconnect WiFi trong taskNetworkComm.
- Cơ chế gas alert ưu tiên cao, chặn mở cổng khi nguy hiểm.

## 5. Đánh giá ưu điểm thiết kế hiện tại
### Ưu điểm
- Tách lớp rõ ràng giữa web backend và firmware edge.
- FreeRTOS design đúng hướng producer-consumer.
- Cơ chế queue + event group + mutex được dùng đúng vai trò.
- Đáp ứng realtime và đảm bảo tính ổn định khi tải tăng.

### Giới hạn
- LCD 16x2 hạn chế độ dài thông tin, cần tối ưu thông điệp ngắn.
- Polling gate command theo chu kỳ (1s), chưa là push realtime thuần từ backend.
- Chưa có persistent queue khi mất mạng lâu.

## 6. Hướng mở rộng để đưa vào báo cáo
- Chuyển một phần polling sang WebSocket/MQTT cho ESP để giảm độ trễ.
- Thêm FSM trạng thái cổng để xử lý edge-case rõ hơn.
- Thêm metric heap/stack theo task để đánh giá hiệu năng trong quá trình demo.
- Lưu local cache sự kiện quan trọng khi mất mạng để đồng bộ lại sau.

## 7. Kết luận
Thiết kế phần mềm của dự án đạt được sự cân bằng giữa:
- Tính thực tiễn để demo môn học
- Tính kỹ thuật trong hệ thống nhúng (FreeRTOS)
- Khả năng mở rộng cho sản phẩm thực tế

Phần firmware ESP32 là trọng tâm kỹ thuật, với kiến trúc task dual-core và cơ chế đồng bộ (Queue, Mutex, Event Group) được áp dụng rõ ràng, đúng mục đích, giúp hệ thống vận hành ổn định trong các tình huống vào/ra xe liên tục và cập nhật realtime.

## 8. Đối chiếu biểu đồ và luồng chuẩn theo mã nguồn
### 8.1 Nhận xét biểu đồ hiện tại
Biểu đồ bạn vẽ đúng phần khung nghiệp vụ chính: quét thẻ, kiểm tra thẻ, tạo phiên gửi xe, mở rào, cập nhật trạng thái bãi.

Tuy nhiên có 3 điểm cần chỉnh để khớp dự án hiện tại:
1. Kênh gọi nghiệp vụ chính là HTTP API, không phải socket.
  - ESP32 đang gọi POST /api/rfid-scan.
  - Socket chủ yếu để backend đẩy realtime cho dashboard.
2. Cần bổ sung bước xác thực ESP hợp lệ trước khi xử lý thẻ.
  - API /api/rfid-scan, /api/sensor-update, /api/gate-command đều yêu cầu token hợp lệ.
3. Cần bổ sung nhánh token hết hạn hoặc không hợp lệ.
  - ESP32 phải xin lại token qua /api/device/token rồi mới gọi lại API nghiệp vụ.

### 8.2 Sơ đồ luồng chuẩn: xử lý quét thẻ có kiểm tra ESP hợp lệ
Bắt đầu
-> ESP32 quét RFID
-> Kiểm tra token cục bộ còn hạn?
  -> Không
    -> Gọi API cấp token: POST /api/device/token với deviceId + deviceSecret
    -> Cấp token thành công?
      -> Không
        -> Hiển thị lỗi xác thực thiết bị
        -> Kết thúc
      -> Có
        -> Lưu token mới
  -> Có
    -> Tiếp tục
-> Gọi POST /api/rfid-scan kèm Authorization Bearer token
-> Backend interceptor kiểm tra token hợp lệ?
  -> Không
    -> Trả 401 Unauthorized
    -> ESP32 chuyển sang luồng xin lại token
  -> Có
    -> ParkingService xử lý RFID
    -> Thẻ hợp lệ?
      -> Không
        -> Trả success=false, message=Thẻ không hợp lệ
        -> ESP32 hiển thị thông báo lỗi
        -> Kết thúc
      -> Có
        -> Xác định xe vào hay xe ra
        -> Nếu xe vào: tạo phiên IN
        -> Nếu xe ra: cập nhật OUT, tính thời gian và phí
        -> Backend broadcast realtime (vehicle event, active vehicles, parking overview)
        -> ESP32 xử lý mở/đóng rào theo luồng điều khiển
        -> Cập nhật trạng thái chỗ đỗ
        -> Kết thúc

### 8.3 Sơ đồ luồng xin cấp lại token khi hết hạn
Bắt đầu gọi API nghiệp vụ (rfid-scan hoặc sensor-update hoặc gate-command)
-> ESP32 gửi request với Bearer token
-> Server trả về mã 2xx?
  -> Có
    -> Xử lý bình thường
    -> Kết thúc
  -> Không
    -> Mã lỗi có phải 401?
      -> Không
        -> Retry theo cơ chế mạng hiện tại
        -> Nếu vẫn lỗi: báo lỗi kết nối
        -> Kết thúc
      -> Có
        -> Xóa token cũ trên ESP32
        -> Gọi POST /api/device/token để lấy token mới
        -> Lấy token mới thành công?
          -> Không
            -> Báo lỗi xác thực thiết bị
            -> Kết thúc
          -> Có
            -> Gửi lại request nghiệp vụ ban đầu với token mới
            -> Thành công?
              -> Có
                -> Tiếp tục luồng nghiệp vụ
                -> Kết thúc
              -> Không
                -> Báo lỗi và dừng vòng xử lý hiện tại
                -> Kết thúc

### 8.4 Gợi ý chỉnh sửa trực tiếp trên biểu đồ cũ
1. Đổi nút Socket server đầu luồng thành API rfid-scan.
2. Chèn cụm trước khi tìm thông tin thẻ:
  - Kiểm tra token
  - Token hợp lệ?
  - Không hợp lệ thì xin token mới.
3. Thêm nhánh 401 Unauthorized từ server quay về bước xin token.
4. Giữ phần tạo phiên, mở rào, xe vào bãi, cập nhật chỗ trống như hiện tại.

### 8.5 Sơ đồ luồng thêm thẻ bằng cách quẹt RFID (đề xuất mở rộng)
Lưu ý: hiện tại dự án đang thêm thẻ chủ yếu qua form web /add-rfid. Luồng dưới đây là luồng đề xuất để bổ sung chức năng thêm thẻ bằng quẹt RFID, đồng thời vẫn giữ kiểm tra bảo mật thiết bị ESP.

```text
 ______________________________________________________________________
|                               BẮT ĐẦU                                |
|______________________________________________________________________|
                    |
                    v
 ______________________________________________________________________
| Admin bật chế độ "Đăng ký thẻ mới" trên web                           |
|______________________________________________________________________|
                    |
                    v
 ______________________________________________________________________
| Backend gọi đến ESP: bắt đầu quét RFID để đăng ký thẻ mới             |
|______________________________________________________________________|
                    |
                    v
 ______________________________________________________________________
| Người dùng quẹt thẻ RFID tại đầu đọc                                  |
|______________________________________________________________________|
                    |
                    v
 ______________________________________________________________________
| ESP32 kiểm tra token còn hạn?                                          |
|______________________________________________________________________|
         |Có                                              |Không
         v                                                v
 ______________________________________________________________________   ______________________________________________________________________
| Gửi UID thẻ lên API đăng ký (kèm Bearer token)                         | | Gọi /api/device/token để xin token mới                              |
|______________________________________________________________________| |______________________________________________________________________|
         |                                                |
         v                                                v
 ______________________________________________________________________   ______________________________________________________________________
| Interceptor xác thực token ESP hợp lệ?                                 | | Xin token thành công?                                                 |
|______________________________________________________________________| |______________________________________________________________________|
      |Có                           |Không                                |Có                           |Không
      v                             v                                     v                             v
 ______________________________________________________________________   ______________________________________________________________________   ______________________________________________________________________
| Kiểm tra UID đã tồn tại trong bảng RFID?                               | | Trả 401 -> ESP báo lỗi xác thực, kết thúc                            | | ESP báo lỗi thiết bị không hợp lệ, kết thúc                           |
|______________________________________________________________________| |______________________________________________________________________| |______________________________________________________________________|
      |Không                        |Có
      v                             v
 ______________________________________________________________________   ______________________________________________________________________
| Lưu thẻ mới vào DB, trả success + thông báo                            | | Trả thông báo "Thẻ đã tồn tại"                                       |
|______________________________________________________________________| |______________________________________________________________________|
      |                             |
      v                             v
 ______________________________________________________________________   ______________________________________________________________________
| Web cập nhật danh sách thẻ realtime                                    | | Web hiển thị cảnh báo trùng thẻ                                       |
|______________________________________________________________________| |______________________________________________________________________|
                    |                         
                    v
 ______________________________________________________________________
|                               KẾT THÚC                                |
|______________________________________________________________________|
```

### 8.6 Gợi ý endpoint để hiện thực luồng 8.5
1. POST /api/rfid-enroll/start
  - Vai trò: Admin bật phiên đăng ký thẻ trong thời gian ngắn (ví dụ 30-60 giây).
2. POST /api/rfid-enroll/scan
  - Vai trò: ESP gửi UID thẻ vừa quẹt kèm Bearer token.
  - Xử lý: kiểm tra phiên enroll đang mở, kiểm tra trùng, lưu DB nếu hợp lệ.
3. POST /api/rfid-enroll/stop
  - Vai trò: Admin kết thúc phiên đăng ký thủ công.