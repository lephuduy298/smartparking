package com.example.smartparking.service;

import java.time.LocalDateTime;
import java.util.List;
import java.util.Optional;

import org.springframework.beans.factory.annotation.Autowired;
import org.springframework.stereotype.Service;

import com.example.smartparking.model.RfidTag;
import com.example.smartparking.model.UsedSession;
import com.example.smartparking.repository.RfidTagRepository;
import com.example.smartparking.repository.UsedSessionRepository;

@Service
public class ParkingService {

    // Tổng số chỗ đỗ xe trong bãi
    private static final int TOTAL_PARKING_SPACES = 4;

    @Autowired
    private RfidTagRepository rfidTagRepository;

    @Autowired
    private UsedSessionRepository usedSessionRepository;

    /**
     * Xử lý quét thẻ RFID - tự động xác định vào hay ra
     */
    public ParkingResult processRfidScan(String rfidCode) {
        // Kiểm tra thẻ RFID có hợp lệ không
        if (!isValidRfid(rfidCode)) {
            return new ParkingResult(false, "Thẻ RFID không hợp lệ!", null);
        }

        // Kiểm tra xem xe đã vào bãi chưa
        Optional<UsedSession> activeSession = usedSessionRepository.findByRfidCodeAndStatus(rfidCode, "IN");

        if (activeSession.isPresent()) {
            // Xe đang trong bãi -> xử lý RA
            return processVehicleExit(activeSession.get());
        } else {
            // Xe chưa vào bãi -> xử lý VÀO
            return processVehicleEntry(rfidCode);
        }
    }

    /**
     * Xử lý xe vào bãi
     */
    public ParkingResult processVehicleEntry(String rfidCode) {
        if (!isValidRfid(rfidCode)) {
            return new ParkingResult(false, "Thẻ RFID không hợp lệ!", null);
        }

        // Kiểm tra xe đã trong bãi chưa
        Optional<UsedSession> existingSession = usedSessionRepository.findByRfidCodeAndStatus(rfidCode, "IN");
        if (existingSession.isPresent()) {
            return new ParkingResult(false, "Xe đã có trong bãi!", existingSession.get());
        }

        // Kiểm tra bãi xe có đầy không
        long currentVehicleCount = getActiveVehicleCount();
        if (currentVehicleCount >= TOTAL_PARKING_SPACES) {
            return new ParkingResult(false,
                    "Bãi xe đã đầy! (" + currentVehicleCount + "/" + TOTAL_PARKING_SPACES + " chỗ)", null);
        }

        // Tạo session mới
        UsedSession newSession = new UsedSession();
        newSession.setRfidCode(rfidCode);
        newSession.setTimeIn(LocalDateTime.now());
        newSession.setStatus("IN");

        UsedSession savedSession = usedSessionRepository.save(newSession);

        // Message ngắn gọn cho LCD 16x2
        return new ParkingResult(true, "Chao mung!", savedSession);
    }

    /**
     * Xử lý xe ra khỏi bãi
     */
    public ParkingResult processVehicleExit(UsedSession activeSession) {
        activeSession.setTimeOut(LocalDateTime.now());
        activeSession.setStatus("OUT");
        activeSession.calculateDurationAndFee();

        UsedSession savedSession = usedSessionRepository.save(activeSession);

        // Message ngắn gọn cho LCD 16x2
        String message = "Tam biet!";

        return new ParkingResult(true, message, savedSession);
    }

    /**
     * Kiểm tra thẻ RFID có hợp lệ không
     */
    public boolean isValidRfid(String rfidCode) {
        return rfidTagRepository.existsByRfidCode(rfidCode);
    }

    /**
     * Thêm thẻ RFID mới
     */
    public boolean addRfidTag(String rfidCode) {
        if (rfidTagRepository.existsByRfidCode(rfidCode)) {
            return false; // Thẻ đã tồn tại
        }

        RfidTag newTag = new RfidTag();
        newTag.setRfidCode(rfidCode);
        rfidTagRepository.save(newTag);
        return true;
    }

    /**
     * Lấy danh sách tất cả session
     */
    public List<UsedSession> getAllSessions() {
        return usedSessionRepository.findAllOrderByTimeInDesc();
    }

    /**
     * Lấy danh sách session của hôm nay
     */
    public List<UsedSession> getTodaySessions() {
        LocalDateTime startOfDay = LocalDateTime.now().toLocalDate().atStartOfDay();
        return usedSessionRepository.findSessionsFromTime(startOfDay);
    }

    /**
     * Lấy danh sách xe đang trong bãi
     */
    public List<UsedSession> getActiveVehicles() {
        return usedSessionRepository.findByStatusOrderByTimeInDesc("IN");
    }

    /**
     * Đếm số xe đang trong bãi
     */
    public long getActiveVehicleCount() {
        return usedSessionRepository.countByStatus("IN");
    }

    /**
     * Lấy danh sách tất cả thẻ RFID
     */
    public List<RfidTag> getAllRfidTags() {
        return rfidTagRepository.findAll();
    }

    /**
     * Lấy số chỗ trống
     */
    public long getAvailableSpaces() {
        return TOTAL_PARKING_SPACES - getActiveVehicleCount();
    }

    /**
     * Lấy tổng số chỗ đỗ xe
     */
    public int getTotalParkingSpaces() {
        return TOTAL_PARKING_SPACES;
    }

    /**
     * Class kết quả xử lý
     */
    public static class ParkingResult {
        private boolean success;
        private String message;
        private UsedSession session;

        public ParkingResult(boolean success, String message, UsedSession session) {
            this.success = success;
            this.message = message;
            this.session = session;
        }

        // Getters
        public boolean isSuccess() {
            return success;
        }

        public String getMessage() {
            return message;
        }

        public UsedSession getSession() {
            return session;
        }
    }
}
