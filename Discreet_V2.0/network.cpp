#include "network.h"

#include <Arduino.h>
#include <ArduinoOTA.h>
#include <ESPmDNS.h>
#include <WiFi.h>

#include "config.h"
#include "faults.h"
#include "pump.h"
#include "temperature.h"
#include "types.h"

namespace network {

bool begin(const char* ssid, const char* password) {
  WiFi.mode(WIFI_STA);
  WiFi.begin(ssid, password);

  unsigned long t0 = millis();
  Serial.println("Connecting to WiFi");
  while (WiFi.status() != WL_CONNECTED && millis() - t0 < config::kWifiConnectTimeoutMs) {
    delay(config::kWifiPollMs);
    Serial.print(".");
  }

  if (WiFi.status() != WL_CONNECTED) {
    faults::raise(FaultCode::kNoWifi);
    Serial.println("FAILED connecting to WiFi");
    return false;
  }

  faults::goodNews(GoodNews::kWifiConnected);
  Serial.println("WiFi Connected!");
  WiFi.config(WiFi.localIP(), IPAddress(0, 0, 0, 0), WiFi.subnetMask(), IPAddress(0, 0, 0, 0));
  Serial.println("IP:  " + WiFi.localIP().toString());
  Serial.println("GW:  " + WiFi.gatewayIP().toString());
  Serial.println("DNS: " + WiFi.dnsIP().toString());
  return true;
}

void startUpdates() {
  ArduinoOTA.setHostname(config::kOtaHostname);
  ArduinoOTA.setPassword(config::kOtaPassword);
  // The main loop stops for the whole update (about 30 s), so nothing would be
  // watching the heater or the pump. Switch both off first. If the update fails,
  // the loop carries on and the controls take over again.
  ArduinoOTA.onStart([]() {
    temperature::heaterOff();
    pump::pause();
    Serial.println("[network] update starting: heater and pump off");
  });
  ArduinoOTA.onError([](ota_error_t error) {
    Serial.printf("[network] update failed (error %u)\n", static_cast<unsigned>(error));
    faults::raise(FaultCode::kUpdateFailed);
  });
  ArduinoOTA.begin();
}

void startName() {
  if (MDNS.begin(config::kMdnsName)) {
    Serial.println("mDNS started - access at http://discreet.local");
  }
}

void update() { ArduinoOTA.handle(); }

}  // namespace network
