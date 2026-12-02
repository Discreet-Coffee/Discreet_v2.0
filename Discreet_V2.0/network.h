// ============================================================================
//  network.h  -  Wi-Fi, the machine's name on the network, and updates over Wi-Fi
// ============================================================================
#pragma once

namespace network {

// Connects to Wi-Fi (waits up to 20 seconds). On success gives good news 2 and
// takes the gateway and DNS away (the machine does not need the internet, and
// this is how the prototype behaved). On failure raises error E4. Returns true
// if connected. Call with the SD card released.
// (startUpdates: when a Wi-Fi update starts, the heater and pump are switched off,
// because the main loop does not run during the update.)
bool begin(const char* ssid, const char* password);

// Starts update-over-Wi-Fi. A failed update raises error E9.
void startUpdates();

// Makes the machine reachable as discreet.local.
void startName();

// Call on every pass of the main loop.
void update();

}  // namespace network
