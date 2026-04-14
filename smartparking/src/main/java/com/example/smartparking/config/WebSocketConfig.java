package com.example.smartparking.config;

import org.springframework.beans.factory.annotation.Autowired;
import org.springframework.context.annotation.Configuration;
import org.springframework.messaging.simp.config.MessageBrokerRegistry;
import org.springframework.web.socket.config.annotation.EnableWebSocketMessageBroker;
import org.springframework.web.socket.config.annotation.StompEndpointRegistry;
import org.springframework.web.socket.config.annotation.WebSocketMessageBrokerConfigurer;

import com.example.smartparking.security.EspWebSocketHandshakeInterceptor;

@Configuration
@EnableWebSocketMessageBroker
public class WebSocketConfig implements WebSocketMessageBrokerConfigurer {

    @Autowired
    private EspWebSocketHandshakeInterceptor espWebSocketHandshakeInterceptor;

    @Override
    public void configureMessageBroker(MessageBrokerRegistry config) {
        // Prefix cho các message từ server gửi đến client
        config.enableSimpleBroker("/topic");
        // Prefix cho các message từ client gửi đến server
        config.setApplicationDestinationPrefixes("/app");
    }

    @Override
    public void registerStompEndpoints(StompEndpointRegistry registry) {
        // Endpoint để client kết nối WebSocket
        registry.addEndpoint("/ws-parking")
                .setAllowedOriginPatterns("*")
                .withSockJS();

        // Endpoint dành cho ESP, bắt buộc token hợp lệ khi handshake
        registry.addEndpoint("/ws-esp")
                .addInterceptors(espWebSocketHandshakeInterceptor)
                .setAllowedOriginPatterns("*");
    }
}
