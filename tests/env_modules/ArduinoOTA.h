#pragma once
#include <functional>
typedef int ota_error_t;
struct OtaClass {
  void setHostname(const char*) {} void setPassword(const char*) {}
  void onStart(std::function<void()> f) { start_ = f; }
  void onError(std::function<void(ota_error_t)> f) { error_ = f; } void begin() {} void handle() { handled++; }
  // test control: what the ESP32 does when an update begins
  void fireStart() { if (start_) start_(); }
  void fireError() { if (error_) error_(0); }      // ... and when it breaks off part way
  int handled = 0;                                 // how often the main loop looked for one
  std::function<void()> start_; std::function<void(ota_error_t)> error_;
};
// One shared object for the whole program (a plain "static" would give each file its own copy).
inline OtaClass& otaInstance() { static OtaClass o; return o; }
#define ArduinoOTA otaInstance()
