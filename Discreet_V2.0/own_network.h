// ============================================================================
//  own_network.h  -  did this web request come in over the machine's own network?
//
//  The machine's own network "Discreet Coffee" (wifi_mode.h) has a public default
//  password, so anyone nearby can join it while it runs. Skorch's decision on the
//  audit's S3 (2026-12-18): on that network your home Wi-Fi password is never shown
//  (/api/config sends it blank) and the settings files on the card can't be listed,
//  downloaded or deleted. On your home Wi-Fi nothing changes.
//  A request came in over the own network if it arrived at the own network's address
//  (192.168.4.1); on your home Wi-Fi the machine has the address your router gave it.
// ============================================================================
#pragma once

#include <WebServer.h>
#include <WiFi.h>
#include <string.h>
#include <strings.h>

#include "config.h"

inline bool requestFromOwnNetwork(WebServer& server) {
  const IPAddress own = WiFi.softAPIP();
  const uint32_t ownIp = static_cast<uint32_t>(own);     // 192.168.4.1 (0 before the Wi-Fi starts)
  return ownIp != 0 && static_cast<uint32_t>(server.client().localIP()) == ownIp;
}

// The card's settings files (config.json and its temporary and backup copies), by file
// name without the leading "/". The card ignores case, so the check does too.
inline bool isSettingsFileName(const char* name) {
  return strcasecmp(name, config::kConfigPath + 1) == 0 || strcasecmp(name, config::kConfigTempPath + 1) == 0 ||
         strcasecmp(name, config::kConfigBackupPath + 1) == 0;
}
