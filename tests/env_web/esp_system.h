// Test stand-in for the ESP32's esp_system.h: why the chip last restarted (2026-12-21).
#pragma once
typedef enum {
  ESP_RST_UNKNOWN, ESP_RST_POWERON, ESP_RST_EXT, ESP_RST_SW, ESP_RST_PANIC, ESP_RST_INT_WDT,
  ESP_RST_TASK_WDT, ESP_RST_WDT, ESP_RST_DEEPSLEEP, ESP_RST_BROWNOUT, ESP_RST_SDIO
} esp_reset_reason_t;
inline esp_reset_reason_t& fakeResetReason() { static esp_reset_reason_t r = ESP_RST_POWERON; return r; }   // a test can change it
inline esp_reset_reason_t esp_reset_reason() { return fakeResetReason(); }
