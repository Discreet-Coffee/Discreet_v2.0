#include "memory_watch.h"

#include <Arduino.h>

#include "ble_scale.h"
#include "config.h"
#include "faults.h"
#include "load_cell.h"

namespace memory_watch {

namespace {

bool     s_warned      = false;
uint32_t s_nextCheckMs = 0;

bool stackLow(int32_t spareBytes) {
  return spareBytes >= 0 && spareBytes < static_cast<int32_t>(config::kMemoryLowStackBytes);
}

}  // namespace

Readings read() {
  Readings r;
  r.freeHeapBytes           = ESP.getFreeHeap();
  r.lowestFreeHeapBytes     = ESP.getMinFreeHeap();
  r.loopStackSpareBytes     = static_cast<int32_t>(uxTaskGetStackHighWaterMark(NULL));  // this task: the main loop
  r.scaleStackSpareBytes    = ble_scale::stackSpareBytes();
  r.loadCellStackSpareBytes = load_cell::stackSpareBytes();
  return r;
}

bool isLow(const Readings& r) {
  return r.lowestFreeHeapBytes < config::kMemoryLowHeapBytes || stackLow(r.loopStackSpareBytes) ||
         stackLow(r.scaleStackSpareBytes) || stackLow(r.loadCellStackSpareBytes);
}

void update(uint32_t nowMs) {
  if (s_warned) return;
  if (static_cast<int32_t>(nowMs - s_nextCheckMs) < 0) return;
  s_nextCheckMs = nowMs + config::kMemoryCheckIntervalMs;
  const Readings r = read();
  if (!isLow(r)) return;
  s_warned = true;
  Serial.printf("[memory] low: free %lu, lowest %lu, spare stack loop %ld scale %ld load cell %ld (bytes)\n",
                (unsigned long)r.freeHeapBytes, (unsigned long)r.lowestFreeHeapBytes, (long)r.loopStackSpareBytes,
                (long)r.scaleStackSpareBytes, (long)r.loadCellStackSpareBytes);
  faults::headsUp(HeadsUpCode::kMemoryLow);
}

bool warned() { return s_warned; }

}  // namespace memory_watch
