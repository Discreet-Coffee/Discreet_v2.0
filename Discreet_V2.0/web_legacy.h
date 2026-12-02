// ============================================================================
//  web_legacy.h  -  the prototype's web addresses, kept for the touchscreen
//
//  The touchscreen still talks to the machine with the prototype's addresses and
//  data names (/getValues with "targetweight", /adjust?var=..., /getConfig and so
//  on). This file keeps them working and produces EXACTLY the same output as the
//  prototype. Delete this file, and its line in web_server.cpp, once the screen
//  has moved to the /api/... addresses in web_api.cpp.
// ============================================================================
#pragma once

#include <WebServer.h>

namespace web_legacy {

void registerRoutes(WebServer& server);

// The texts behind the routes, public so they can be tested against the prototype.
String valuesJson();        // /getValues
String tempJson();          // /temp
String pressureText();      // /pressure

}  // namespace web_legacy
