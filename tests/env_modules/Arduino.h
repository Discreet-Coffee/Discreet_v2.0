// Fake Arduino environment for the control modules (clock, pins, serial). delay() is not defined on purpose.
#pragma once
#include <math.h>
#include <stdarg.h>
#include <stdint.h>
#include <stdio.h>
#include <string.h>
#include <map>
#include <vector>
#include <string>
struct String : public std::string { String() {} String(const char* s) : std::string(s) {} String(const std::string& s) : std::string(s) {} };
inline String operator+(const char* a, const std::string& b) { return String(std::string(a) + b); }
#define HIGH 1
#define LOW 0
#define OUTPUT 1
#define INPUT 0
#define INPUT_PULLUP 5
#define A0 0
typedef int portMUX_TYPE;
#define portMUX_INITIALIZER_UNLOCKED 0
#define portENTER_CRITICAL(x) ((void)(x))
#define portEXIT_CRITICAL(x) ((void)(x))
struct Edge { uint32_t t; int level; };
inline uint32_t& fakeNow() { static uint32_t t = 0; return t; }
inline std::vector<Edge>& edges() { static std::vector<Edge> e; return e; }
inline std::map<int, int>& pinLevels() { static std::map<int, int> p; return p; }    // output levels written
inline std::map<int, int>& pinInputs() { static std::map<int, int> p; return p; }    // levels the test sets for digitalRead
inline std::map<int, int>& analogValues() { static std::map<int, int> p; return p; }
inline uint32_t millis() { return fakeNow(); }
inline std::map<int, int>& pinModes() { static std::map<int, int> p; return p; }
inline void pinMode(int pin, int mode) { pinModes()[pin] = mode; }
inline std::map<int, int>& pinSeen() { static std::map<int, int> p; return p; }      // every level a pin has ever been given: 1 = LOW, 2 = HIGH, 3 = both
inline void digitalWrite(int pin, int level) { pinLevels()[pin] = level; pinSeen()[pin] |= level ? 2 : 1; if (pin == 4) edges().push_back({fakeNow(), level}); }
inline int digitalRead(int pin) { return pinInputs().count(pin) ? pinInputs()[pin] : pinLevels()[pin]; }
inline int analogRead(int pin) { return analogValues()[pin]; }
struct SerialClass { bool verbose = false; void print(const char* s) { if (verbose) ::printf("%s", s); } void println(const std::string& s) { if (verbose) ::printf("  [serial] %s\n", s.c_str()); } void println(const char* s) { if (verbose) ::printf("  [serial] %s\n", s); }
  void printf(const char* f, ...) { if (!verbose) return; va_list a; va_start(a, f); ::printf("  [serial] "); vprintf(f, a); va_end(a); } };
inline SerialClass& serialInstance() { static SerialClass s; return s; }
#define Serial serialInstance()
#ifndef constrain
#define constrain(x, lo, hi) ((x) < (lo) ? (lo) : ((x) > (hi) ? (hi) : (x)))
#endif
// FreeRTOS bits used by the task-based modules (the tasks themselves are not started in tests)
typedef void* TaskHandle_t;
#define pdMS_TO_TICKS(x) (x)
inline void vTaskDelay(int) {}
inline int xTaskCreate(void (*)(void*), const char*, uint32_t, void*, int, void*) { return 1; }
inline int xTaskCreatePinnedToCore(void (*)(void*), const char*, uint32_t, void*, int, void*, int) { return 1; }
inline unsigned& fakeLoopStackSpare() { static unsigned v = 1500; return v; }   // fake spare stack, bytes (tests can change it)
inline unsigned uxTaskGetStackHighWaterMark(TaskHandle_t) { return fakeLoopStackSpare(); }
inline uint32_t& fakeFreeHeap() { static uint32_t v = 150000; return v; }
inline uint32_t& fakeMinFreeHeap() { static uint32_t v = 120000; return v; }
struct EspFake { uint32_t getFreeHeap() { return fakeFreeHeap(); } uint32_t getMinFreeHeap() { return fakeMinFreeHeap(); } };
inline EspFake& espInstance() { static EspFake e; return e; }
#define ESP espInstance()
inline void delay(unsigned long) {}
