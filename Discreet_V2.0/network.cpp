#include "network.h"

#include <Arduino.h>
#include <ArduinoOTA.h>
#include <ESPmDNS.h>
#include <WiFi.h>

#include "config.h"
#include "faults.h"
#include "pump.h"
#include "settings.h"
#include "temperature.h"
#include "types.h"
#include "wifi_mode.h"

namespace network {

namespace {
char s_ssid[kWifiSsidMaxLen + 1] = {0};
char s_password[kWifiPasswordMaxLen + 1] = {0};
bool s_wasJoined = false;
bool s_addressFixed = false;

// Joined your Wi-Fi (at start-up, or again later): good news 2, and the gateway and
// DNS taken away (the machine does not need the internet, as the prototype did).
void homeJoined() {
  faults::goodNews(GoodNews::kWifiConnected);
  Serial.println("WiFi Connected!");
  if (!s_addressFixed) {
    s_addressFixed = true;
    WiFi.config(WiFi.localIP(), IPAddress(0, 0, 0, 0), WiFi.subnetMask(), IPAddress(0, 0, 0, 0));
  }
  Serial.println("IP:  " + WiFi.localIP().toString());
}

// Its own network, "Discreet Coffee" (config.h). With a Wi-Fi set, it stays able
// to join yours too (wifi_mode asks before closing its own network again).
void startOwn() {
  const bool homeSet = s_ssid[0] != 0;
  WiFi.setAutoReconnect(false);             // it retries your Wi-Fi once a minute instead, so the
  if (homeSet) WiFi.disconnect();           // screen on its own network is not disturbed all the time
  WiFi.mode(homeSet ? WIFI_AP_STA : WIFI_AP);
  WiFi.softAP(config::kOwnWifiName, config::kOwnWifiPassword, 1, 0, config::kOwnWifiMaxClients);
  Serial.printf("[network] own Wi-Fi \"%s\" on, at %s\n", config::kOwnWifiName, WiFi.softAPIP().toString().c_str());
  const wifi_mode::OwnReason why = wifi_mode::ownReason();
  if (why == wifi_mode::OwnReason::kCantJoin || why == wifi_mode::OwnReason::kDropped)
    faults::headsUp(HeadsUpCode::kOwnWifi);   // H8 (no Wi-Fi set at all is normal: no beep)
}

void stopOwn() {
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  Serial.println("[network] own Wi-Fi off: on your Wi-Fi only");
}

// New details from the screen (already saved in config.json): join them now. Its own
// network stays on meanwhile (wifi_mode decides when it closes).
void tryNew() {
  snprintf(s_ssid, sizeof(s_ssid), "%s", settings::active().wifiSsid);
  snprintf(s_password, sizeof(s_password), "%s", settings::active().wifiPassword);
  if (WiFi.getMode() == WIFI_AP) WiFi.mode(WIFI_AP_STA);
  // the fixed address belonged to the old network: ask the new one for an address
  s_addressFixed = false;
  WiFi.config(IPAddress(0, 0, 0, 0), IPAddress(0, 0, 0, 0), IPAddress(0, 0, 0, 0), IPAddress(0, 0, 0, 0));
  s_wasJoined = false;
  WiFi.begin(s_ssid, s_password);
  Serial.printf("[network] trying the new Wi-Fi \"%s\"\n", s_ssid);
}

void act(wifi_mode::Action a) {
  switch (a) {
    case wifi_mode::Action::kNone:      break;
    case wifi_mode::Action::kStartOwn:  startOwn(); break;
    case wifi_mode::Action::kStopOwn:   stopOwn(); break;
    case wifi_mode::Action::kRetryHome: WiFi.begin(s_ssid, s_password); break;
    case wifi_mode::Action::kTryNew:    tryNew(); break;
  }
}
}  // namespace

bool begin(const char* ssid, const char* password) {
  snprintf(s_ssid, sizeof(s_ssid), "%s", ssid ? ssid : "");
  snprintf(s_password, sizeof(s_password), "%s", password ? password : "");
  const bool homeSet = s_ssid[0] != 0;
  wifi_mode::begin(homeSet, millis());

  if (homeSet) {
    WiFi.mode(WIFI_STA);
    WiFi.begin(s_ssid, s_password);
    unsigned long t0 = millis();
    Serial.println("Connecting to WiFi");
    while (WiFi.status() != WL_CONNECTED && millis() - t0 < config::kWifiConnectTimeoutMs) {
      delay(config::kWifiPollMs);
      Serial.print(".");
    }
  }

  const bool joined = WiFi.status() == WL_CONNECTED && homeSet;
  if (joined) homeJoined();
  else Serial.println(homeSet ? "FAILED connecting to WiFi" : "No Wi-Fi set");
  s_wasJoined = joined;
  act(wifi_mode::finishStart(joined, millis()));
  return joined;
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

void update() {
  ArduinoOTA.handle();
  const bool joined = s_ssid[0] != 0 && WiFi.status() == WL_CONNECTED;
  if (joined && !s_wasJoined && wifi_mode::mode() != wifi_mode::Mode::kHome) homeJoined();   // not for every short blip
  s_wasJoined = joined;
  act(wifi_mode::update(joined, millis()));
}

}  // namespace network
