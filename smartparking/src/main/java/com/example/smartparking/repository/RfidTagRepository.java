package com.example.smartparking.repository;

import java.util.Optional;

import org.springframework.data.jpa.repository.JpaRepository;
import org.springframework.stereotype.Repository;

import com.example.smartparking.model.RfidTag;

@Repository
public interface RfidTagRepository extends JpaRepository<RfidTag, Long> {
    Optional<RfidTag> findByRfidCode(String rfidCode);
    boolean existsByRfidCode(String rfidCode);
}