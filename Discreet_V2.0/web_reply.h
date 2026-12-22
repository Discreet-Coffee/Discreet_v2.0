// web_reply.h - the small helpers every /api/... handler uses to answer: a JSON reply, an error
// reply ({"error": "..."}), the plain {"ok":true}, and reading a POST's JSON body. Shared by
// web_api, flow_lab and opv_check so all of them answer in exactly the same way.
#pragma once

#include <ArduinoJson.h>
#include <WebServer.h>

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

// Reads the JSON body of a POST. False (and a 400 sent) if it is not a JSON object.
inline bool readBody(WebServer& server, JsonDocument& doc) {
  const String body = server.arg("plain");
  if (deserializeJson(doc, body.c_str(), body.length()) || !doc.is<JsonObject>()) {
    sendError(server, 400, "Body must be a JSON object");
    return false;
  }
  return true;
}

}  // namespace web_reply
