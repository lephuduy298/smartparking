# Smart Parking System - AI Coding Instructions

## Project Overview
This is a **Spring Boot 3.5.6** smart parking management system that integrates with **ESP8266 microcontrollers** and **RFID readers** for automated vehicle entry/exit control. The system automatically handles vehicle check-in/check-out, calculates parking duration and fees, and provides a web dashboard for management.

## Architecture & Key Components

### Core Business Logic Flow
- **RFID Processing**: `ParkingService.processRfidScan()` automatically determines entry/exit based on existing sessions
- **Session Management**: Uses `UsedSession` entity with status "IN"/"OUT" to track parking state
- **Fee Calculation**: Built-in algorithm: 5,000 VND first hour, 3,000 VND per additional hour
- **Dual Interface**: REST APIs for ESP8266 hardware + Thymeleaf web UI for management

### Database Schema
- `rfid_tags`: Valid RFID codes for access control
- `used_sessions`: Parking sessions with time tracking and fee calculation
- Auto-calculates `durationMinutes` and `parkingFee` on checkout via `calculateDurationAndFee()`

### API Integration Points
- **POST /api/rfid-scan**: Main ESP8266 endpoint - handles both entry/exit logic
- **GET /api/rfid-check**: Validates RFID codes  
- **GET /api/status**: Real-time parking lot status
- All APIs return JSON with `success`, `message`, and `session` data structure

## Development Patterns

### Service Layer Convention
- Business logic concentrated in `ParkingService` class
- Use `ParkingResult` inner class for consistent API responses
- Repository methods follow naming: `findByRfidCodeAndStatus()`, `findAllOrderByTimeInDesc()`

### Entity Relationships  
- No JPA relationships - simple independent entities for performance
- `UsedSession.rfidCode` links to `RfidTag.rfidCode` by value, not FK
- Lombok annotations: `@Getter`, `@Setter`, `@AllArgsConstructor`, `@NoArgsConstructor`

### Web Layer Structure
- Single `ParkingController` handles both REST APIs and web pages
- Thymeleaf templates in `/templates/`: `dashboard.html`, `rfid-management.html`, `parking-history.html`
- Bootstrap 5 + Font Awesome for consistent UI styling
- Real-time updates via JavaScript refresh every 30 seconds

## Configuration & Environment

### Database Setup
- MySQL 8.0+ with `spring.jpa.hibernate.ddl-auto=update`
- Connection: `jdbc:mysql://localhost:3306/smartparking`
- Uses mysql-connector-java 8.0.33

### Build & Dependencies
- Java 17, Maven build system
- Key dependencies: `spring-boot-starter-data-jpa`, `spring-boot-starter-thymeleaf`, `spring-boot-starter-web`, `lombok`
- Run: `mvn spring-boot:run` or `java -jar target/smartparking-0.0.1-SNAPSHOT.jar`

### Hardware Integration
- ESP8266 code provided in `ESP8266_GUIDE.md`
- RFID RC522 reader with SPI connection
- LED indicators and buzzer for user feedback

## Common Development Tasks

### Adding New RFID Features
- Extend `RfidTagRepository` with custom queries  
- Use `@Query` annotation for complex database operations
- Follow existing pattern: `Optional<RfidTag> findByRfidCode(String rfidCode)`

### Modifying Fee Calculation
- Update `UsedSession.calculateParkingFee()` method
- Fee logic is self-contained within entity
- Always call `calculateDurationAndFee()` before saving on exit

### API Response Format
- Always return `Map<String, Object>` with `success`, `message` keys
- Include `session` key with full session data for successful operations
- Use `ResponseEntity.ok()` for success, `ResponseEntity.status(500)` for errors

### UI Development  
- Templates use Thymeleaf expressions: `${activeCount}`, `${#lists.size(rfidTags)}`
- Status badges: `bg-success` (completed), `bg-warning` (in progress), `bg-danger` (error)
- Bootstrap cards for sections, responsive tables for data display

## Testing & Debugging

### Local Development
- Use H2 in-memory database for testing: Add `spring-boot-starter-data-h2` dependency
- ESP8266 simulator: Use Postman/curl to test `/api/rfid-scan` endpoints
- Enable SQL logging: `spring.jpa.show-sql=true` (already configured)

### Common Issues
- **RFID Not Found**: Check `rfid_tags` table has valid entries first
- **Session State Errors**: Verify `findByRfidCodeAndStatus()` queries
- **Fee Calculation**: Debug `calculateDurationAndFee()` method step-by-step
- **ESP8266 Connection**: Check server IP, WiFi config, and firewall settings