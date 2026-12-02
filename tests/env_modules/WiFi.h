#pragma once
#include <Arduino.h>
#define WIFI_STA 1
#define WL_CONNECTED 3
struct IPAddress { IPAddress() {} IPAddress(int, int, int, int) {} String toString() const { return String(""); } };
inline bool& wifiUp() { static bool u = true; return u; }
struct WiFiClass { void mode(int) {} void begin(const char*, const char*) {} int status() { return wifiUp() ? 3 : 6; } IPAddress localIP() { return IPAddress(); } IPAddress subnetMask() { return IPAddress(); } IPAddress gatewayIP() { return IPAddress(); } IPAddress dnsIP() { return IPAddress(); } void config(IPAddress, IPAddress, IPAddress, IPAddress) {} };
static WiFiClass WiFi;
