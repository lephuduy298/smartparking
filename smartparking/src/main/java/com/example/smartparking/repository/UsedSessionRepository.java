package com.example.smartparking.repository;

import java.time.LocalDateTime;
import java.util.List;
import java.util.Optional;

import org.springframework.data.jpa.repository.JpaRepository;
import org.springframework.data.jpa.repository.Query;
import org.springframework.data.repository.query.Param;
import org.springframework.stereotype.Repository;

import com.example.smartparking.model.UsedSession;

@Repository
public interface UsedSessionRepository extends JpaRepository<UsedSession, Long> {

    // Tìm session đang active (status = "IN") của một RFID
    Optional<UsedSession> findByRfidCodeAndStatus(String rfidCode, String status);

    // Lấy danh sách tất cả session của một RFID
    List<UsedSession> findByRfidCodeOrderByTimeInDesc(String rfidCode);

    // Lấy danh sách session theo status
    List<UsedSession> findByStatusOrderByTimeInDesc(String status);

    // Lấy danh sách tất cả session, sắp xếp theo thời gian vào mới nhất
    @Query("SELECT u FROM UsedSession u ORDER BY u.timeIn DESC")
    List<UsedSession> findAllOrderByTimeInDesc();

    // Đếm số xe đang trong bãi
    long countByStatus(String status);

    // Lấy danh sách session trong khoảng thời gian
    @Query("SELECT u FROM UsedSession u WHERE u.timeIn >= :startTime ORDER BY u.timeIn DESC")
    List<UsedSession> findSessionsFromTime(@Param("startTime") LocalDateTime startTime);
}