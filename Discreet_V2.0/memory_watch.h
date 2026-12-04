// ============================================================================
//  memory_watch.h  -  keeps an eye on the machine's memory
//
//  Reads the free memory (heap) and how much spare stack the main loop and the
//  two scale tasks have had at their worst. Once a second it checks those against
//  the limits in config.h, and if any is below its limit it sounds heads-up H7
//  "Memory low", once per power-on. The machine carries on: it is an early
//  warning for the developer, not a stop.
// ============================================================================
#pragma once

#include <stdint.h>

namespace memory_watch {

struct Readings {
  uint32_t freeHeapBytes           = 0;
  uint32_t lowestFreeHeapBytes     = 0;    // the least since start-up
  int32_t  loopStackSpareBytes     = -1;   // least spare stack since start-up; -1 = not running
  int32_t  scaleStackSpareBytes    = -1;
  int32_t  loadCellStackSpareBytes = -1;
};

Readings read();                  // call from the main loop (it measures the loop's own stack)

bool isLow(const Readings& r);    // under any limit (a job that is not running is ignored)

void update(uint32_t nowMs);      // call from loop(): checks once a second, H7 once per power-on

bool warned();                    // H7 has sounded since start-up

}  // namespace memory_watch
