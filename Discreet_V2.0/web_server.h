// ============================================================================
//  web_server.h  -  the HTTP server
//
//  Owns the server and joins the route lists of the other web files:
//    web_api.cpp     the standard /api/... interface
//    web_legacy.cpp  the prototype's addresses (for the touchscreen)
//    web_files.cpp   pages, file manager and themes
// ============================================================================
#pragma once

namespace web_server {

void begin();
void handleClient();     // every pass of the main loop

}  // namespace web_server
