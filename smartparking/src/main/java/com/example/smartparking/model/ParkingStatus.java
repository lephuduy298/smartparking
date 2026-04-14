package com.example.smartparking.model;

import java.time.LocalDateTime;

/**
 * Model lưu trạng thái thời gian thực của bãi đỗ xe
 */
public class ParkingStatus {

    private boolean[] parkingSpaces; // Trạng thái 4 chỗ đỗ (true = có xe, false = trống)
    private boolean gateEntry; // Cảm biến cổng vào
    private boolean gateExit; // Cảm biến cổng ra
    private int activeVehicleCount; // Số xe đang trong bãi
    private int availableSpaces; // Số chỗ trống
    private LocalDateTime lastUpdate; // Thời gian cập nhật cuối

    public ParkingStatus() {
        this.parkingSpaces = new boolean[4];
        this.lastUpdate = LocalDateTime.now();
    }

    public ParkingStatus(boolean[] parkingSpaces, boolean gateEntry, boolean gateExit,
            int activeVehicleCount, int availableSpaces) {
        this.parkingSpaces = parkingSpaces;
        this.gateEntry = gateEntry;
        this.gateExit = gateExit;
        this.activeVehicleCount = activeVehicleCount;
        this.availableSpaces = availableSpaces;
        this.lastUpdate = LocalDateTime.now();
    }

    // Getters and Setters
    public boolean[] getParkingSpaces() {
        return parkingSpaces;
    }

    public void setParkingSpaces(boolean[] parkingSpaces) {
        this.parkingSpaces = parkingSpaces;
    }

    public boolean isGateEntry() {
        return gateEntry;
    }

    public void setGateEntry(boolean gateEntry) {
        this.gateEntry = gateEntry;
    }

    public boolean isGateExit() {
        return gateExit;
    }

    public void setGateExit(boolean gateExit) {
        this.gateExit = gateExit;
    }

    public int getActiveVehicleCount() {
        return activeVehicleCount;
    }

    public void setActiveVehicleCount(int activeVehicleCount) {
        this.activeVehicleCount = activeVehicleCount;
    }

    public int getAvailableSpaces() {
        return availableSpaces;
    }

    public void setAvailableSpaces(int availableSpaces) {
        this.availableSpaces = availableSpaces;
    }

    public LocalDateTime getLastUpdate() {
        return lastUpdate;
    }

    public void setLastUpdate(LocalDateTime lastUpdate) {
        this.lastUpdate = lastUpdate;
    }
}
