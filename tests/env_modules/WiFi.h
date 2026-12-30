#pragma once
#include <Arduino.h>
#define WIFI_STA 1
#define WIFI_AP 2
#define WIFI_AP_STA 3
#define WL_CONNECTED 3
// An address held as the ESP32 does (first number in the lowest byte)
struct IPAddress { uint32_t v = 0; IPAddress() {} IPAddress(int a, int b, int c, int d) : v((uint32_t)a | (uint32_t)b << 8 | (uint32_t)c << 16 | (uint32_t)d << 24) {}
  operator uint32_t() const { return v; } String toString() const { return String(""); } };
inline IPAddress& fakeSoftApIp() { static IPAddress a; return a; }     // the own network's address while it runs (0 = off)
inline bool& wifiUp() { static bool u = true; return u; }
inline bool& wifiApOn() { static bool a = false; return a; }      // the machine's own network
inline int& wifiBegins() { static int n = 0; return n; }          // tries to join your Wi-Fi
struct WiFiClass {
  int m = 1;
  void mode(int x) { m = x; }
  int getMode() { return m; }
  void begin(const char*, const char*) { wifiBegins()++; }
  int status() { return wifiUp() ? 3 : 6; }
  int RSSI() { return wifiUp() ? -57 : 0; }
  IPAddress localIP() { return IPAddress(); } IPAddress subnetMask() { return IPAddress(); }
  IPAddress gatewayIP() { return IPAddress(); } IPAddress dnsIP() { return IPAddress(); } IPAddress softAPIP() { return fakeSoftApIp(); }
  void config(IPAddress, IPAddress, IPAddress, IPAddress) {}
  void setAutoReconnect(bool) {}
  void disconnect() {}
  bool softAP(const char*, const char*, int, int, int) { wifiApOn() = true; return true; }
  bool softAPdisconnect(bool) { wifiApOn() = false; return true; }
};
static WiFiClass WiFi;
