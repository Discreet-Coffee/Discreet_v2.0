//  network.h  -  Wi-Fi, the machine's name on the network, and updates over Wi-Fi
#pragma once

namespace network {

// Connects to your Wi-Fi (up to 10 s), or starts the machine's own (wifi_mode.h). Call with the SD card released. True if it joined yours.
// On your Wi-Fi the gateway and DNS are taken away: the machine does not need the internet.
bool begin(const char* ssid, const char* password);

// Starts update-over-Wi-Fi. A failed update raises error E9.
void startUpdates();

// Makes the machine reachable as discreet.local.
void startName();

// Call on every pass of the main loop (updates, and the Wi-Fi rules in wifi_mode.h).
void update();

}  // namespace network
