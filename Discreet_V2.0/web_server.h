// ============================================================================
//  web_server.h  -  the HTTP server
//
//  Owns the server and joins the route lists of the other web files:
//    web_api.cpp     the standard /api/... interface
//    web_files.cpp   pages and the file manager (any other address: a file on the card)
//    flow_lab.cpp    /api/flowtest, calibrating predicted weight (pump test, learning)
// ============================================================================
#pragma once

namespace web_server {

void begin();
void handleClient();     // every pass of the main loop

}  // namespace web_server
