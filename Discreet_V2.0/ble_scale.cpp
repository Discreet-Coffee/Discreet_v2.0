// ============================================================================
//  ble_scale.cpp  -  the protocol code is the prototype's, moved without change.
// ============================================================================
#include "ble_scale.h"

#include <Arduino.h>
#include <NimBLEDevice.h>
#include <string>

#include "config.h"

namespace ble_scale {

namespace {

TaskHandle_t s_task = NULL;   // for the spare stack reading

static NimBLEUUID kServiceUuid("0000FFB0-0000-1000-8000-00805F9B34FB");
static NimBLEUUID kDataUuid("0000FFB2-0000-1000-8000-00805F9B34FB");
static NimBLEUUID kWriteUuid("0000FFB1-0000-1000-8000-00805F9B34FB");

NimBLEClient*               s_client = nullptr;
NimBLERemoteCharacteristic* s_writeChar = nullptr;
NimBLEAdvertisedDevice*     s_target = nullptr;

volatile float   s_weightG = 0;
volatile bool    s_connected = false;
volatile bool    s_tareRequested = false;
volatile uint8_t s_event = 0;

bool isScaleName(const std::string& name) {
  return name.rfind("blackcoffee", 0) == 0 ||
         name.rfind("my_scale", 0) == 0 ||
         name.rfind("MY_SCALE", 0) == 0;
}

void onNotify(NimBLERemoteCharacteristic* c, uint8_t* d, size_t len, bool isNotify) {
  if (len < config::kBlePacketMinBytes) return;
  bool neg = ((d[2] >> 4) == 0x8 || (d[2] >> 4) == 0xC);
  int32_t raw = ((uint32_t)(d[3] & 0x0F) << 24) | ((uint32_t)d[4] << 16) | ((uint32_t)d[5] << 8) | d[6];
  s_weightG = (neg ? -raw : raw) / 1000.0f;
}

class ScanCallbacks : public NimBLEScanCallbacks {
  void onResult(const NimBLEAdvertisedDevice* dev) override {
    if (s_target || !dev->haveName() || !isScaleName(dev->getName())) return;
    NimBLEDevice::getScan()->stop();
    s_target = new NimBLEAdvertisedDevice(*dev);
  }
};

bool connectScale(NimBLEAdvertisedDevice* dev) {
  s_client = NimBLEDevice::createClient();
  if (!s_client->connect(dev)) return false;
  NimBLERemoteService* svc = s_client->getService(kServiceUuid);
  if (!svc) return false;
  NimBLERemoteCharacteristic* data = svc->getCharacteristic(kDataUuid);
  s_writeChar = svc->getCharacteristic(kWriteUuid);
  if (!data || !data->canNotify() || !s_writeChar) return false;
  data->subscribe(true, onNotify);
  return true;
}

void cleanup() {
  if (s_client) { NimBLEDevice::deleteClient(s_client); s_client = nullptr; }
  s_writeChar = nullptr;
  s_connected = false;
  s_weightG = 0;
}

void task(void* param) {
  for (;;) {
    if (s_target) {
      NimBLEAdvertisedDevice* dev = s_target;
      if (connectScale(dev)) {
        s_connected = true;
        s_event = static_cast<uint8_t>(Event::kConnected);
      } else {
        cleanup();
      }
      delete dev;
      s_target = nullptr;
    } else if (!s_connected && !NimBLEDevice::getScan()->isScanning()) {
      NimBLEDevice::getScan()->start(0, false);
    }

    if (s_connected && (!s_client || !s_client->isConnected())) {
      cleanup();
      s_event = static_cast<uint8_t>(Event::kLost);
    }

    if (s_tareRequested) {
      s_tareRequested = false;
      if (s_connected && s_writeChar) {
        uint8_t cmd[20] = {0xAC, 0x40};
        cmd[18] = 0xD2; cmd[19] = 0xD2;
        s_writeChar->writeValue(cmd, sizeof(cmd), false);
      }
    }
    vTaskDelay(pdMS_TO_TICKS(config::kBleTaskPeriodMs));
  }
}

}  // namespace

void begin() {
  NimBLEDevice::init("");
  NimBLEScan* scan = NimBLEDevice::getScan();
  scan->setScanCallbacks(new ScanCallbacks());
  scan->setInterval(config::kBleScanIntervalMs);
  scan->setWindow(config::kBleScanWindowMs);
  scan->setActiveScan(true);
  xTaskCreate(task, "scale", config::kBleTaskStackBytes, NULL, 1, &s_task);
}

bool  connected()  { return s_connected; }
float weightG()    { return s_weightG; }
void  requestTare() { s_tareRequested = true; }

Event takeEvent() {
  uint8_t e = s_event;
  s_event = static_cast<uint8_t>(Event::kNone);
  return static_cast<Event>(e);
}

// The least stack the task has had spare since it started, in bytes (-1 if not running).
int32_t stackSpareBytes() { return s_task ? static_cast<int32_t>(uxTaskGetStackHighWaterMark(s_task)) : -1; }

}  // namespace ble_scale
