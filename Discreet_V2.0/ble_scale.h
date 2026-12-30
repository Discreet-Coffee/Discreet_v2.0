// The Bluetooth scale (KP2048B protocol). A background task finds it, connects and keeps its weight up to date.
// It leaves "connected" and "lost" events for the main loop. Everything about this one scale is in ble_scale.cpp.
#pragma once

#include <stdint.h>

namespace ble_scale {

void begin();                 // starts the search. Again does nothing

bool  connected();
float weightG();            // zero when not connected

void requestTare();         // sent to the scale within half a second

int32_t stackSpareBytes();  // least spare stack the task has had, bytes (-1 = not running)

enum class Event : uint8_t { kNone = 0, kConnected = 1, kLost = 2 };

// Returns the oldest event the main loop has not seen yet, and forgets it.
Event takeEvent();

}  // namespace ble_scale
