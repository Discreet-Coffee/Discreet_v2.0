// ============================================================================
//  network.h  -  Wi-Fi, the machine's name on the network, and updates over Wi-Fi
// ============================================================================
#pragma once

namespace network {

// Connects to your Wi-Fi (waits up to 10 seconds). On success gives good news 2 and
// takes the gateway and DNS away (the machine does not need the internet, and
// this is how the prototype behaved). With no Wi-Fi set, or if it can't join, it
// starts its own network "Discreet Coffee" instead (heads-up H8 if it couldn't join;
// wifi_mode.h has the rules; E4 is no longer used since V2.2.0). Returns true if
// it joined your Wi-Fi. Call with the SD card released.
// (startUpdates: when a Wi-Fi update starts, the heater and pump are switched off,
// because the main loop does not run during the update.)
bool begin(const char* ssid, const char* password);

// Starts update-over-Wi-Fi. A failed update raises error E9.
void startUpdates();

// Makes the machine reachable as discreet.local.
void startName();

// Call on every pass of the main loop (updates, and the Wi-Fi rules in wifi_mode.h).
void update();

}  // namespace network
