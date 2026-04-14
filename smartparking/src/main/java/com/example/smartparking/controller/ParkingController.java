package com.example.smartparking.controller;

import java.util.HashMap;
import java.util.List;
import java.util.Map;

import org.springframework.beans.factory.annotation.Autowired;
import org.springframework.http.ResponseEntity;
import org.springframework.stereotype.Controller;
import org.springframework.ui.Model;
import org.springframework.web.bind.annotation.GetMapping;
import org.springframework.web.bind.annotation.PostMapping;
import org.springframework.web.bind.annotation.RequestParam;
import org.springframework.web.bind.annotation.ResponseBody;

import com.example.smartparking.model.RfidTag;
import com.example.smartparking.model.UsedSession;
import com.example.smartparking.model.ParkingStatus;
import com.example.smartparking.service.ParkingService;
import com.example.smartparking.service.WebSocketService;

@Controller
public class ParkingController {

    @Autowired
    private ParkingService parkingService;

    @Autowired
    private WebSocketService webSocketService;

    /**
     * Trang chủ - Giao diện quản lý
     */
    @GetMapping("/")
    public String dashboard(Model model) {
        model.addAttribute("activeVehicles", parkingService.getActiveVehicles());
        model.addAttribute("activeCount", parkingService.getActiveVehicleCount());
        model.addAttribute("availableSpaces", parkingService.getAvailableSpaces());
        model.addAttribute("totalSpaces", parkingService.getTotalParkingSpaces());
        model.addAttribute("todaySessions", parkingService.getTodaySessions());
        model.addAttribute("rfidTags", parkingService.getAllRfidTags());
        return "dashboard";
    }

    /**
     * API cho ESP8266 - Xử lý quét thẻ RFID
     * URL: /api/rfid-scan?code=ABC123
     */
    @PostMapping("/api/rfid-scan")
    @ResponseBody
    public ResponseEntity<Map<String, Object>> handleRfidScan(@RequestParam String code) {
        Map<String, Object> response = new HashMap<>();

        try {
            ParkingService.ParkingResult result = parkingService.processRfidScan(code);

            response.put("success", result.isSuccess());
            response.put("message", result.getMessage());

            // CHỈ gửi session info khi xe RA (có đầy đủ thông tin)
            if (result.getSession() != null && "OUT".equals(result.getSession().getStatus())) {
                response.put("session", Map.of(
                        "id", result.getSession().getId(),
                        "rfidCode", result.getSession().getRfidCode(),
                        "status", result.getSession().getStatus(),
                        "timeIn", result.getSession().getTimeIn().toString(),
                        "timeOut",
                        result.getSession().getTimeOut() != null ? result.getSession().getTimeOut().toString() : null,
                        "durationMinutes",
                        result.getSession().getDurationMinutes() != null ? result.getSession().getDurationMinutes() : 0,
                        "parkingFee",
                        result.getSession().getParkingFee() != null ? result.getSession().getParkingFee().toString()
                                : "0"));
            }

            // Gửi real-time update qua WebSocket
            if (result.isSuccess() && result.getSession() != null) {
                String eventType = result.getSession().getStatus().equals("IN") ? "ENTRY" : "EXIT";

                // Nếu là xe ra (EXIT), gửi kèm thông tin thời gian và tiền
                if (eventType.equals("EXIT") && result.getSession().getDurationMinutes() != null
                        && result.getSession().getParkingFee() != null) {
                    webSocketService.broadcastVehicleEvent(
                            eventType,
                            code,
                            result.getMessage(),
                            result.getSession().getDurationMinutes().intValue(),
                            result.getSession().getParkingFee().intValue());
                } else {
                    // Xe vào - không có thông tin tiền
                    webSocketService.broadcastVehicleEvent(eventType, code, result.getMessage(), null, null);
                }

                webSocketService.broadcastActiveVehicles();
                webSocketService.broadcastParkingOverview();
            }

            return ResponseEntity.ok(response);
        } catch (Exception e) {
            response.put("success", false);
            response.put("message", "Lỗi hệ thống: " + e.getMessage());
            return ResponseEntity.status(500).body(response);
        }
    }

    /**
     * API lấy danh sách giao dịch gần đây (10 giao dịch mới nhất)
     */
    @GetMapping("/api/recent-sessions")
    @ResponseBody
    public ResponseEntity<List<UsedSession>> getRecentSessions() {
        List<UsedSession> sessions = parkingService.getAllSessions();
        // Trả về 10 giao dịch đầu tiên (đã sort DESC trong service)
        return ResponseEntity.ok(sessions.size() > 10 ? sessions.subList(0, 10) : sessions);
    }

    /**
     * API kiểm tra thẻ RFID có hợp lệ không
     */
    @GetMapping("/api/rfid-check")
    @ResponseBody
    public ResponseEntity<Map<String, Object>> checkRfid(@RequestParam String code) {
        Map<String, Object> response = new HashMap<>();
        boolean isValid = parkingService.isValidRfid(code);

        response.put("valid", isValid);
        response.put("message", isValid ? "Thẻ hợp lệ" : "Thẻ không hợp lệ");

        return ResponseEntity.ok(response);
    }

    /**
     * Thêm thẻ RFID mới (từ giao diện web)
     */
    @PostMapping("/add-rfid")
    public String addRfidTag(@RequestParam String rfidCode, Model model) {
        boolean success = parkingService.addRfidTag(rfidCode);

        if (success) {
            model.addAttribute("successMessage", "Thêm thẻ RFID thành công: " + rfidCode);
        } else {
            model.addAttribute("errorMessage", "Thẻ RFID đã tồn tại: " + rfidCode);
        }

        return "redirect:/";
    }

    /**
     * Xử lý xe vào thủ công (từ giao diện web)
     */
    @PostMapping("/manual-entry")
    public String manualVehicleEntry(@RequestParam String rfidCode, Model model) {
        ParkingService.ParkingResult result = parkingService.processVehicleEntry(rfidCode);

        if (result.isSuccess()) {
            model.addAttribute("successMessage", result.getMessage());
        } else {
            model.addAttribute("errorMessage", result.getMessage());
        }

        return "redirect:/";
    }

    /**
     * API lấy trạng thái hiện tại (cho ESP8266 hoặc refresh giao diện)
     */
    @GetMapping("/api/status")
    @ResponseBody
    public ResponseEntity<Map<String, Object>> getCurrentStatus() {
        Map<String, Object> response = new HashMap<>();

        response.put("activeVehicleCount", parkingService.getActiveVehicleCount());
        response.put("availableSpaces", parkingService.getAvailableSpaces());
        response.put("totalSpaces", parkingService.getTotalParkingSpaces());
        response.put("isFull", parkingService.getAvailableSpaces() == 0);
        response.put("activeVehicles", parkingService.getActiveVehicles());

        return ResponseEntity.ok(response);
    }

    /**
     * API cập nhật trạng thái từ ESP8266 (các cảm biến hồng ngoại)
     */
    @PostMapping("/api/sensor-update")
    @ResponseBody
    public ResponseEntity<Map<String, Object>> updateSensorData(
            @RequestParam boolean parking1,
            @RequestParam boolean parking2,
            @RequestParam boolean parking3,
            @RequestParam boolean parking4,
            @RequestParam boolean gateEntry,
            @RequestParam boolean gateExit) {

        Map<String, Object> response = new HashMap<>();

        try {
            // Tạo trạng thái cảm biến
            boolean[] parkingSpaces = { parking1, parking2, parking3, parking4 };

            ParkingStatus status = new ParkingStatus(
                    parkingSpaces,
                    gateEntry,
                    gateExit,
                    (int) parkingService.getActiveVehicleCount(),
                    (int) parkingService.getAvailableSpaces());

            // Gửi trạng thái qua WebSocket
            webSocketService.broadcastSensorStatus(status);

            response.put("success", true);
            response.put("message", "Cập nhật cảm biến thành công");
            response.put("timestamp", System.currentTimeMillis());

            // Trả về trạng thái hiện tại
            response.put("currentStatus", Map.of(
                    "availableSpaces", parkingService.getAvailableSpaces(),
                    "totalSpaces", parkingService.getTotalParkingSpaces(),
                    "isFull", parkingService.getAvailableSpaces() == 0));

            return ResponseEntity.ok(response);
        } catch (Exception e) {
            response.put("success", false);
            response.put("message", "Lỗi cập nhật cảm biến: " + e.getMessage());
            return ResponseEntity.status(500).body(response);
        }
    }

    /**
     * API kiểm tra kết nối từ ESP8266 (heartbeat)
     */
    @GetMapping("/api/ping")
    @ResponseBody
    public ResponseEntity<Map<String, Object>> ping() {
        Map<String, Object> response = new HashMap<>();
        response.put("status", "OK");
        response.put("message", "Server sẵn sàng");
        response.put("timestamp", System.currentTimeMillis());
        response.put("serverTime", java.time.LocalDateTime.now().toString());

        return ResponseEntity.ok(response);
    }

    /**
     * API lấy trạng thái cảm biến hiện tại
     */
    @GetMapping("/api/sensor-status")
    @ResponseBody
    public ResponseEntity<ParkingStatus> getCurrentSensorStatus() {
        // Trả về trạng thái mặc định (tất cả trống)
        // Trong thực tế, ESP8266 sẽ cập nhật mỗi 2 giây
        boolean[] parkingSpaces = { false, false, false, false };

        ParkingStatus status = new ParkingStatus(
                parkingSpaces,
                false, // gateEntry
                false, // gateExit
                (int) parkingService.getActiveVehicleCount(),
                (int) parkingService.getAvailableSpaces());

        return ResponseEntity.ok(status);
    }

    /**
     * API điều khiển cổng từ xa (Web → ESP8266)
     * Sẽ được gọi bởi ESP8266 để kiểm tra lệnh
     */
    @GetMapping("/api/gate-command")
    @ResponseBody
    public ResponseEntity<Map<String, Object>> getGateCommand() {
        Map<String, Object> response = new HashMap<>();

        // Lấy lệnh từ WebSocketService (nếu có)
        String command = webSocketService.getAndClearGateCommand();

        response.put("command", command != null ? command : "NONE");
        response.put("timestamp", System.currentTimeMillis());

        return ResponseEntity.ok(response);
    }

    /**
     * API gửi lệnh mở cổng từ Web
     */
    @PostMapping("/api/open-gate")
    @ResponseBody
    public ResponseEntity<Map<String, Object>> openGate(@RequestParam String gate) {
        Map<String, Object> response = new HashMap<>();

        try {
            // gate = "entry" hoặc "exit"
            if (!gate.equals("entry") && !gate.equals("exit")) {
                response.put("success", false);
                response.put("message", "Tham số gate không hợp lệ. Chỉ chấp nhận 'entry' hoặc 'exit'");
                return ResponseEntity.badRequest().body(response);
            }

            // Lưu lệnh để ESP8266 lấy
            webSocketService.setGateCommand(gate.toUpperCase());

            response.put("success", true);
            response.put("message", "Đã gửi lệnh mở cổng " + (gate.equals("entry") ? "vào" : "ra"));
            response.put("gate", gate);

            return ResponseEntity.ok(response);
        } catch (Exception e) {
            response.put("success", false);
            response.put("message", "Lỗi: " + e.getMessage());
            return ResponseEntity.status(500).body(response);
        }
    }

    /**
     * API gửi lệnh quét thẻ RFID để đăng ký (Web → ESP32)
     */
    @PostMapping("/api/rfid-scan-command")
    @ResponseBody
    public ResponseEntity<Map<String, Object>> sendRfidScanCommand() {
        Map<String, Object> response = new HashMap<>();

        try {
            webSocketService.setGateCommand("RFID_SCAN");
            response.put("success", true);
            response.put("message", "Đã gửi lệnh quét thẻ đến ESP32. Vui lòng quẹt thẻ RFID...");
            return ResponseEntity.ok(response);
        } catch (Exception e) {
            response.put("success", false);
            response.put("message", "Lỗi: " + e.getMessage());
            return ResponseEntity.status(500).body(response);
        }
    }

    /**
     * API đăng ký thẻ RFID mới (ESP32 gọi sau khi quét thẻ thành công)
     * URL: /api/rfid-register?code=UID
     */
    @PostMapping("/api/rfid-register")
    @ResponseBody
    public ResponseEntity<Map<String, Object>> registerRfidCard(@RequestParam String code) {
        Map<String, Object> response = new HashMap<>();

        try {
            boolean success = parkingService.addRfidTag(code);

            if (success) {
                response.put("success", true);
                response.put("message", "Lưu thẻ thành công!");
                // Broadcast kết quả qua WebSocket để web cập nhật real-time
                webSocketService.broadcastRfidRegisterResult(code, true, "Thẻ RFID đã được lưu thành công: " + code);
            } else {
                response.put("success", false);
                response.put("message", "The da ton tai!");
                // Broadcast thông báo thẻ đã tồn tại
                webSocketService.broadcastRfidRegisterResult(code, false, "Thẻ RFID đã tồn tại: " + code);
            }

            return ResponseEntity.ok(response);
        } catch (Exception e) {
            response.put("success", false);
            response.put("message", "Lỗi hệ thống: " + e.getMessage());
            webSocketService.broadcastRfidRegisterResult(code, false, "Lỗi hệ thống: " + e.getMessage());
            return ResponseEntity.status(500).body(response);
        }
    }

    /**
     * Trang quản lý thẻ RFID
     */
    @GetMapping("/rfid-management")
    public String rfidManagement(Model model) {
        model.addAttribute("rfidTags", parkingService.getAllRfidTags());
        return "rfid-management";
    }

    /**
     * Trang lịch sử gửi xe
     */
    @GetMapping("/history")
    public String parkingHistory(Model model) {
        List<UsedSession> sessions = parkingService.getAllSessions();

        // Tính tổng tiền thu được
        java.math.BigDecimal totalFee = sessions.stream()
                .filter(s -> s.getParkingFee() != null)
                .map(UsedSession::getParkingFee)
                .reduce(java.math.BigDecimal.ZERO, java.math.BigDecimal::add);

        model.addAttribute("sessions", sessions);
        model.addAttribute("totalFee", totalFee);
        return "parking-history";
    }
}
