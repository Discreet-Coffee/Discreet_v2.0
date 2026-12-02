#pragma once
#include <stdint.h>
#include <stddef.h>
#include <string>
class NimBLEUUID { public: NimBLEUUID(const char*) {} };
class NimBLERemoteCharacteristic { public: bool canNotify() { return true; } void subscribe(bool, void (*)(NimBLERemoteCharacteristic*, uint8_t*, size_t, bool)) {} void writeValue(uint8_t*, size_t, bool) {} };
class NimBLERemoteService { public: NimBLERemoteCharacteristic* getCharacteristic(NimBLEUUID) { return nullptr; } };
class NimBLEAdvertisedDevice { public: bool haveName() const { return true; } std::string getName() const { return ""; } };
class NimBLEClient { public: bool connect(NimBLEAdvertisedDevice*) { return true; } NimBLERemoteService* getService(NimBLEUUID) { return nullptr; } bool isConnected() { return true; } };
class NimBLEScanCallbacks { public: virtual ~NimBLEScanCallbacks() {} virtual void onResult(const NimBLEAdvertisedDevice*) {} };
class NimBLEScan { public: void stop() {} bool isScanning() { return false; } void start(int, bool) {} void setScanCallbacks(NimBLEScanCallbacks*) {} void setInterval(int) {} void setWindow(int) {} void setActiveScan(bool) {} };
class NimBLEDevice { public: static void init(const char*) {} static NimBLEScan* getScan() { static NimBLEScan s; return &s; } static NimBLEClient* createClient() { return nullptr; } static void deleteClient(NimBLEClient*) {} };
