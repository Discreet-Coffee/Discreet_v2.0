#include "web_server.h"

#include <Arduino.h>
#include <WebServer.h>

#include "config.h"
#include "web_api.h"
#include "web_files.h"
#include "web_legacy.h"

namespace web_server {

namespace {
WebServer s_server(config::kHttpPort);
}

void begin() {
  web_files::registerRoutes(s_server);
  web_api::registerRoutes(s_server);
  web_legacy::registerRoutes(s_server);
  s_server.onNotFound([]() { web_files::serveRequestedFile(s_server); });
  s_server.begin();
  Serial.println("HTTP server started.");
}

void handleClient() { s_server.handleClient(); }

}  // namespace web_server
