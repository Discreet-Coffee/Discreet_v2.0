// Did this web request come in over the machine's own network? Its password is public, so there the home Wi-Fi password is never shown and the
// settings files can't be listed, downloaded or deleted.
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
