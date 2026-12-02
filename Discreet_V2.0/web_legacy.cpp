#include "web_legacy.h"

#include <Arduino.h>
#include <ArduinoJson.h>
#include <stdio.h>
#include <stdlib.h>

#include "config.h"
#include "control.h"
#include "pressure.h"
#include "pump.h"
#include "scale.h"
#include "settings.h"
#include "shot.h"
#include "temperature.h"

namespace web_legacy {

namespace {

void sendText(WebServer& server, int code, const char* text) { server.send(code, "text/plain", text); }

// /adjust?var=NAME&val=N. Unknown names do nothing and still answer OK, as before.
void handleAdjust(WebServer& server) {
  const String name = server.arg("var");
  const int delta = atoi(server.arg("val").c_str());

  control::Parameter parameter;
  control::Command command;
  bool isCommand = false;
  if (control::parseLegacyAdjust(name.c_str(), &parameter, &command, &isCommand)) {
    if (isCommand) control::run(command);
    else control::adjust(parameter, delta);
  }
  sendText(server, 200, "OK");
}

void handleGetConfig(WebServer& server) {
  char buffer[config::kConfigJsonBytes];
  const size_t length = settings::toJson(buffer, sizeof(buffer), true);
  if (length == 0) {
    sendText(server, 500, "Config not found");
    return;
  }
  server.send(200, "application/json", buffer);
}

void handleSaveConfig(WebServer& server) {
  const String body = server.arg("plain");
  switch (settings::saveFromJson(body.c_str(), body.length())) {
    case SaveResult::kInvalidJson:       sendText(server, 400, "Invalid JSON"); break;
    case SaveResult::kWriteFailed:       sendText(server, 500, "Write failed"); break;
    case SaveResult::kSavedWithDefaults: sendText(server, 200, "Saved (some values reset to defaults)"); break;
    case SaveResult::kSaved:             sendText(server, 200, "Saved"); break;
  }
}

}  // namespace

String valuesJson() {
  const Settings& s = settings::active();
  const LiveSettings& live = settings::live();
  const double offset = s.tempOffsetC;

  StaticJsonDocument<768> doc;          // the prototype used 512, which is very close to full with these 19 values
  doc["setpoint"] = int(temperature::targetSensorC() - offset);
  doc["preinftime"] = live.preinfusionS;
  doc["bloomtime"] = live.bloomS;
  doc["pressure"] = pressure::bar();
  doc["pumppower"] = pump::power();
  doc["pressuresetpoint"] = live.extractionPressureBar;
  doc["actime"] = shot::shotSeconds();
  doc["temp"] = temperature::sensorC() - offset;
  doc["Kp"] = static_cast<double>(s.pidKp);
  doc["Ki"] = static_cast<double>(s.pidKi);
  doc["Kd"] = static_cast<double>(s.pidKd);
  doc["brewTemp"] = "";
  doc["steamSetpoint"] = static_cast<double>(s.steamTempC) + offset;      // the prototype showed this with the offset included
  if (scale::available()) {
    doc["weight"] = scale::weightG();
    doc["scaleOn"] = true;
  } else {
    doc["weight"] = 0;
    doc["scaleOn"] = false;
  }
  doc["targetweight"] = static_cast<double>(s.targetWeightG);
  doc["weightoffset"] = static_cast<double>(s.weightOffsetG);
  doc["prepressure"] = live.preinfusionPressureBar;

  String response;
  serializeJson(doc, response);
  return response;
}

String tempJson() {
  const double offset = settings::active().tempOffsetC;
  StaticJsonDocument<128> doc;
  doc["temp"] = temperature::sensorC() - offset;
  doc["setpoint"] = temperature::targetSensorC() - offset;
  doc["pressure"] = pressure::bar();
  String response;
  serializeJson(doc, response);
  return response;
}

String pressureText() {
  char text[24];
  snprintf(text, sizeof(text), "%.2f", pressure::bar());
  return String(text);
}

void registerRoutes(WebServer& server) {
  server.on("/getValues", [&server]() { server.send(200, "application/json", valuesJson()); });
  server.on("/temp", [&server]() { server.send(200, "application/json", tempJson()); });
  server.on("/pressure", [&server]() { server.send(200, "text/plain", pressureText()); });
  server.on("/adjust", [&server]() { handleAdjust(server); });
  server.on("/getConfig", HTTP_GET, [&server]() { handleGetConfig(server); });
  server.on("/saveConfig", HTTP_POST, [&server]() { handleSaveConfig(server); });
}

}  // namespace web_legacy
