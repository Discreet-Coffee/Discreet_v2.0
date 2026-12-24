// web_reply.h - the small helpers every /api/... handler uses to answer: a JSON reply, an error
// reply ({"error": "..."}), the plain {"ok":true}, and reading a POST's JSON body. Shared by
// web_api, flow_lab and opv_check so all of them answer in exactly the same way.
// Also the check that a request was not sent by some other website (fromAnotherSite).
#pragma once

#include <ArduinoJson.h>
#include <WebServer.h>
#include <string.h>
#include <strings.h>

namespace web_reply {

// Sends a JSON document as the reply.
inline void sendJson(WebServer& server, int code, const JsonDocument& doc) {
  String out;
  serializeJson(doc, out);
  server.send(code, "application/json", out);
}

inline void sendError(WebServer& server, int code, const char* message) {
  JsonDocument doc;
  doc["error"] = message;
  sendJson(server, code, doc);
}

inline void sendOk(WebServer& server) { server.send(200, "application/json", "{\"ok\":true}"); }

// The request header fromAnotherSite() needs: web_server.cpp asks the server to keep it.
constexpr const char* kOriginHeader = "Origin";

// True when some other website sent this request (V2.4.1, audit MN-05). A page open in a browser at home can
// send requests to anything on the home network. The browser says in the Origin header which site a POST or
// DELETE came from: the machine's own pages have the machine's address there, the same as the Host header.
// The touchscreen, curl and scripts send no Origin and carry on as before.
inline bool isFromAnotherSite(WebServer& server) {
  const String origin = server.header(kOriginHeader);
  if (origin.length() == 0) return false;
  const char* site = strstr(origin.c_str(), "://");        // "http://discreet.local" -> "discreet.local" ("null" has none)
  const String host = server.hostHeader();
  return site == nullptr || strcasecmp(site + 3, host.c_str()) != 0;
}

// The same, with a 403 sent when it is.
inline bool fromAnotherSite(WebServer& server) {
  if (!isFromAnotherSite(server)) return false;
  sendError(server, 403, "Refused: sent by another website");
  return true;
}

// Reads the JSON body of a POST. False (and a 400 or 403 sent) if it is not a JSON object, or not ours.
inline bool readBody(WebServer& server, JsonDocument& doc) {
  if (fromAnotherSite(server)) return false;
  const String body = server.arg("plain");
  if (deserializeJson(doc, body.c_str(), body.length()) || !doc.is<JsonObject>()) {
    sendError(server, 400, "Body must be a JSON object");
    return false;
  }
  return true;
}

}  // namespace web_reply
