#include "web_server.h"

#include <Arduino.h>
#include <WebServer.h>

#include "config.h"
#include "flow_lab.h"
#include "install_test.h"
#include "opv_check.h"
#include "web_api.h"
#include "web_files.h"
#include "web_reply.h"

namespace web_server {

namespace {
WebServer s_server(config::kHttpPort);
}

void begin() {
  const char* keep[] = {web_reply::kOriginHeader};   // the server forgets every header it is not asked to keep
  s_server.collectHeaders(keep, 1);
  web_files::registerRoutes(s_server);
  web_api::registerRoutes(s_server);
  flow_lab::begin(s_server);      // calibrating predicted weight (flow_lab.h)
  opv_check::begin(s_server);     // the OPV check: is the pressure sensor right? (opv_check.h)
  install_test::begin(s_server);  // the test for a newly built machine (install_test.h)
  s_server.onNotFound([]() { web_files::serveRequestedFile(s_server); });
  s_server.begin();
  Serial.println("HTTP server started.");
}

void handleClient() { s_server.handleClient(); }

}  // namespace web_server
