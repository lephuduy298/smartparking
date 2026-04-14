package com.example.smartparking.security;

import java.time.Instant;
import java.time.temporal.ChronoUnit;
import java.util.Map;
import java.util.UUID;
import java.util.concurrent.ConcurrentHashMap;

import org.springframework.stereotype.Service;

@Service
public class EspTokenService {

    private final Map<String, TokenInfo> tokens = new ConcurrentHashMap<>();
    private final EspAuthProperties authProperties;

    public EspTokenService(EspAuthProperties authProperties) {
        this.authProperties = authProperties;
    }

    public TokenResponse issueToken(String deviceId, String deviceSecret) {
        if (!authProperties.getDeviceId().equals(deviceId)
                || !authProperties.getDeviceSecret().equals(deviceSecret)) {
            return null;
        }

        cleanupExpiredTokens();

        String token = UUID.randomUUID().toString().replace("-", "") + UUID.randomUUID().toString().replace("-", "");
        Instant expiresAt = Instant.now().plus(authProperties.getTokenTtlMinutes(), ChronoUnit.MINUTES);
        tokens.put(token, new TokenInfo(deviceId, expiresAt));

        return new TokenResponse(token, expiresAt, authProperties.getTokenTtlMinutes() * 60);
    }

    public boolean isTokenValid(String token) {
        if (token == null || token.isBlank()) {
            return false;
        }

        TokenInfo tokenInfo = tokens.get(token);
        if (tokenInfo == null) {
            return false;
        }

        if (Instant.now().isAfter(tokenInfo.expiresAt())) {
            tokens.remove(token);
            return false;
        }

        return true;
    }

    private void cleanupExpiredTokens() {
        Instant now = Instant.now();
        tokens.entrySet().removeIf(entry -> now.isAfter(entry.getValue().expiresAt()));
    }

    public record TokenResponse(String token, Instant expiresAt, long expiresInSeconds) {
    }

    private record TokenInfo(String deviceId, Instant expiresAt) {
    }
}
