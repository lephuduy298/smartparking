package com.example.smartparking.controller;

import java.util.HashMap;
import java.util.Map;

import org.springframework.http.ResponseEntity;
import org.springframework.web.bind.annotation.PostMapping;
import org.springframework.web.bind.annotation.RequestMapping;
import org.springframework.web.bind.annotation.RequestParam;
import org.springframework.web.bind.annotation.RestController;

import com.example.smartparking.security.EspTokenService;

@RestController
@RequestMapping("/api/device")
public class EspAuthController {

    private final EspTokenService tokenService;

    public EspAuthController(EspTokenService tokenService) {
        this.tokenService = tokenService;
    }

    @PostMapping("/token")
    public ResponseEntity<Map<String, Object>> issueToken(
            @RequestParam String deviceId,
            @RequestParam String deviceSecret) {

        EspTokenService.TokenResponse tokenResponse = tokenService.issueToken(deviceId, deviceSecret);
        if (tokenResponse == null) {
            Map<String, Object> response = new HashMap<>();
            response.put("success", false);
            response.put("message", "Sai deviceId hoặc deviceSecret");
            return ResponseEntity.status(401).body(response);
        }

        Map<String, Object> response = new HashMap<>();
        response.put("success", true);
        response.put("token", tokenResponse.token());
        response.put("expiresAt", tokenResponse.expiresAt().toString());
        response.put("expiresInSeconds", tokenResponse.expiresInSeconds());

        return ResponseEntity.ok(response);
    }
}
