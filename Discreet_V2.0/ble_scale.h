// ============================================================================
//  ble_scale.h  -  the Bluetooth scale (KP2048B protocol)
//
//  A background task finds the scale, connects, and keeps its weight up to date.
//  The task never beeps. It leaves "connected" and "lost" events for the main
//  loop to pick up.
//
//  Everything specific to this scale (service numbers, name prefixes, how the
//  weight is packed in the data, the tare command) is in ble_scale.cpp.
// ============================================================================
#pragma once

#include <stdint.h>

namespace ble_scale {

void begin();               // starts Bluetooth and the task

bool  connected();
float weightG();            // zero when not connected

void requestTare();         // sent to the scale within half a second

int32_t stackSpareBytes();  // least spare stack the task has had, bytes (-1 = not running)

enum class Event : uint8_t { kNone = 0, kConnected = 1, kLost = 2 };

// Returns the oldest event the main loop has not seen yet, and forgets it.
Event takeEvent();

}  // namespace ble_scale
