package com.example.smartparking.service;

import java.util.List;

import org.springframework.beans.factory.annotation.Autowired;
import org.springframework.messaging.simp.SimpMessagingTemplate;
import org.springframework.stereotype.Service;

import com.example.smartparking.model.ParkingStatus;
import com.example.smartparking.model.UsedSession;

/**
 * Service xử lý WebSocket để gửi updates real-time
 */
@Service
public class WebSocketService {

    @Autowired
    private SimpMessagingTemplate messagingTemplate;

    @Autowired
    private ParkingService parkingService;

    // Lưu lệnh điều khiển cổng từ Web
    private volatile String gateCommand = null;

    /**
     * Gửi trạng thái cảm biến đến tất cả client
     */
    public void broadcastSensorStatus(ParkingStatus status) {
        messagingTemplate.convertAndSend("/topic/sensor-status", status);
    }

    /**
     * Lưu lệnh mở cổng từ Web
     */
    public synchronized void setGateCommand(String command) {
        this.gateCommand = command;
    }

    /**
     * Lấy và xóa lệnh mở cổng (ESP8266 sẽ gọi)
     */
    public synchronized String getAndClearGateCommand() {
        String command = this.gateCommand;
        this.gateCommand = null;
        return command;
    }

    /**
     * Gửi danh sách xe trong bãi đến tất cả client
     */
    public void broadcastActiveVehicles() {
        List<UsedSession> activeVehicles = parkingService.getActiveVehicles();
        messagingTemplate.convertAndSend("/topic/active-vehicles", activeVehicles);
    }

    /**
     * Gửi thông báo khi có xe vào/ra
     */
    public void broadcastVehicleEvent(String eventType, String rfidCode, String message) {
        messagingTemplate.convertAndSend("/topic/vehicle-events",
                new VehicleEvent(eventType, rfidCode, message, null, null));
    }

    /**
     * Gửi thông báo khi có xe vào/ra (với thông tin chi tiết)
     */
    public void broadcastVehicleEvent(String eventType, String rfidCode, String message,
            Integer durationMinutes, Integer parkingFee) {
        messagingTemplate.convertAndSend("/topic/vehicle-events",
                new VehicleEvent(eventType, rfidCode, message, durationMinutes, parkingFee));
    }

    /**
     * Gửi cập nhật tổng quan (số chỗ trống, xe trong bãi)
     */
    public void broadcastParkingOverview() {
        ParkingOverview overview = new ParkingOverview(
                parkingService.getActiveVehicleCount(),
                parkingService.getAvailableSpaces(),
                parkingService.getTotalParkingSpaces());
        messagingTemplate.convertAndSend("/topic/parking-overview", overview);
    }

    /**
     * Gửi kết quả đăng ký thẻ RFID đến tất cả client
     */
    public void broadcastRfidRegisterResult(String uid, boolean success, String message) {
        RfidRegisterEvent event = new RfidRegisterEvent(uid, success, message);
        messagingTemplate.convertAndSend("/topic/rfid-register", event);
    }

    // Inner classes cho dữ liệu gửi đi
    public static class VehicleEvent {
        private String eventType; // "ENTRY" hoặc "EXIT"
        private String rfidCode;
        private String message;
        private Integer durationMinutes;
        private Integer parkingFee;
        private long timestamp;

        public VehicleEvent(String eventType, String rfidCode, String message,
                Integer durationMinutes, Integer parkingFee) {
            this.eventType = eventType;
            this.rfidCode = rfidCode;
            this.message = message;
            this.durationMinutes = durationMinutes;
            this.parkingFee = parkingFee;
            this.timestamp = System.currentTimeMillis();
        }

        // Getters
        public String getEventType() {
            return eventType;
        }

        public String getRfidCode() {
            return rfidCode;
        }

        public String getMessage() {
            return message;
        }

        public Integer getDurationMinutes() {
            return durationMinutes;
        }

        public Integer getParkingFee() {
            return parkingFee;
        }

        public long getTimestamp() {
            return timestamp;
        }
    }

    public static class RfidRegisterEvent {
        private String uid;
        private boolean success;
        private String message;
        private long timestamp;

        public RfidRegisterEvent(String uid, boolean success, String message) {
            this.uid = uid;
            this.success = success;
            this.message = message;
            this.timestamp = System.currentTimeMillis();
        }

        // Getters
        public String getUid() {
            return uid;
        }

        public boolean isSuccess() {
            return success;
        }

        public String getMessage() {
            return message;
        }

        public long getTimestamp() {
            return timestamp;
        }
    }

    public static class ParkingOverview {
        private long activeVehicles;
        private long availableSpaces;
        private int totalSpaces;
        private long timestamp;

        public ParkingOverview(long activeVehicles, long availableSpaces, int totalSpaces) {
            this.activeVehicles = activeVehicles;
            this.availableSpaces = availableSpaces;
            this.totalSpaces = totalSpaces;
            this.timestamp = System.currentTimeMillis();
        }

        // Getters
        public long getActiveVehicles() {
            return activeVehicles;
        }

        public long getAvailableSpaces() {
            return availableSpaces;
        }

        public int getTotalSpaces() {
            return totalSpaces;
        }

        public long getTimestamp() {
            return timestamp;
        }
    }
}
