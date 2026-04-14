package com.example.smartparking.model;

import java.math.BigDecimal;
import java.time.Duration;
import java.time.LocalDateTime;

import jakarta.persistence.Column;
import jakarta.persistence.Entity;
import jakarta.persistence.GeneratedValue;
import jakarta.persistence.GenerationType;
import jakarta.persistence.Id;
import jakarta.persistence.Table;
import lombok.AllArgsConstructor;
import lombok.Getter;
import lombok.NoArgsConstructor;
import lombok.Setter;

@Entity
@Table(name = "used_sessions")
@Getter
@Setter
@AllArgsConstructor
@NoArgsConstructor
public class UsedSession {
    @Id
    @GeneratedValue(strategy = GenerationType.IDENTITY)
    private Long id;

    @Column(nullable = false)
    private String rfidCode;

    @Column(nullable = false)
    private LocalDateTime timeIn;

    private LocalDateTime timeOut;

    @Column(nullable = false)
    private String status; // "IN" / "OUT"

    private Long durationMinutes; // Thời gian gửi xe (phút)

    @Column(precision = 10, scale = 2)
    private BigDecimal parkingFee; // Tiền gửi xe

    // Helper methods
    public void calculateDurationAndFee() {
        if (timeOut != null && timeIn != null) {
            Duration duration = Duration.between(timeIn, timeOut);
            this.durationMinutes = duration.toMinutes();
            // Tính tiền: 5000 VND cho giờ đầu, 3000 VND cho mỗi giờ tiếp theo
            this.parkingFee = calculateParkingFee(this.durationMinutes);
        }
    }

    private BigDecimal calculateParkingFee(long minutes) {
        // Demo: Luôn tính tối thiểu 5000 VND (từ 0 phút trở đi)
        // 0-1 phút: 5000 VND
        // 2 phút: 6000 VND (5000 + 1*1000)
        // 3 phút: 7000 VND (5000 + 2*1000)
        if (minutes <= 1) {
            return new BigDecimal("5000"); // Phút đầu tiên (kể cả 0 phút): 5000 VND
        }
        // Phút thứ 2 trở đi: 5000 + (minutes - 1) * 1000
        long additionalMinutes = minutes - 1;
        return new BigDecimal("5000").add(new BigDecimal("100").multiply(new BigDecimal(additionalMinutes)));
    }

    public long getDurationHours() {
        if (durationMinutes == null) {
            return 0;
        }
        return durationMinutes / 60;
    }

    public long getDurationRemainingMinutes() {
        if (durationMinutes == null) {
            return 0;
        }
        return durationMinutes % 60;
    }

    public long getCurrentDurationMinutes() {
        if (status != null && status.equals("IN") && timeIn != null) {
            Duration duration = Duration.between(timeIn, LocalDateTime.now());
            return duration.toMinutes();
        }
        return 0;
    }
}