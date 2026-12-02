#pragma once
#include <functional>
typedef int ota_error_t;
struct OtaClass {
  void setHostname(const char*) {} void setPassword(const char*) {}
  void onStart(std::function<void()> f) { start_ = f; }
  void onError(std::function<void(ota_error_t)>) {} void begin() {} void handle() {}
  // test control: what the ESP32 does when an update begins
  void fireStart() { if (start_) start_(); }
  std::function<void()> start_;
};
// One shared object for the whole program (a plain "static" would give each file its own copy).
inline OtaClass& otaInstance() { static OtaClass o; return o; }
#define ArduinoOTA otaInstance()
