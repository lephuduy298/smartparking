package com.example.smartparking.config;

import org.springframework.beans.factory.annotation.Autowired;
import org.springframework.context.annotation.Configuration;
import org.springframework.web.servlet.config.annotation.CorsRegistry;
import org.springframework.web.servlet.config.annotation.InterceptorRegistry;
import org.springframework.web.servlet.config.annotation.WebMvcConfigurer;

import com.example.smartparking.security.EspAuthInterceptor;

@Configuration
public class WebConfig implements WebMvcConfigurer {

        @Autowired
        private EspAuthInterceptor espAuthInterceptor;

        @Override
        public void addCorsMappings(CorsRegistry registry) {
                registry.addMapping("/api/**")
                                .allowedOriginPatterns("*")
                                .allowedMethods("GET", "POST", "PUT", "DELETE", "OPTIONS")
                                .allowedHeaders("*")
                                .allowCredentials(false);

                // Allow CORS for all endpoints to support ESP8266 requests
                registry.addMapping("/**")
                                .allowedOriginPatterns("*")
                                .allowedMethods("GET", "POST", "PUT", "DELETE", "OPTIONS")
                                .allowedHeaders("*")
                                .allowCredentials(false);
        }

        @Override
        public void addInterceptors(InterceptorRegistry registry) {
                registry.addInterceptor(espAuthInterceptor)
                                .addPathPatterns(
                                                "/api/rfid-scan",
                                                "/api/sensor-update",
                                                "/api/gate-command",
                                                "/api/rfid-register");
        }
}