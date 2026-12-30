// ============================================================================
//  Discreet Coffee controller
//
//  Gaggia Classic controller: PID heater, pressure-profiled pump, weight-stop
//  with a Bluetooth scale or a load cell, web interface, and update over Wi-Fi.
//
//  This file only starts the modules and keeps them running. The work is done in:
//    pins.h config.h settings_table.h types.h    settings and constants
//    storage settings                            the SD card and the saved settings
//    buzzer faults                               beeps and error codes
//    temperature pressure pump valve             the machine
//    steam_watch                                 steaming: is the steam valve open, and is it over
//    load_cell ble_scale scale                   weighing
//    shot profile control machine_status         the shot, pressure profiles and the commands
//    predict                                     predicted weight with no scale (flow_lab: its calibration)
//    opv_check install_test                      the OPV check, and the test for a new machine
//    memory_watch                                warns (H7) if memory runs low
//    loop_guard                                  heater and pump off if the loop freezes
//    network wifi_mode web_server web_api        Wi-Fi (yours, or its own) and the web pages
//    web_files web_reply
//
//  Arduino IDE: keep all of these files in this sketch folder.
// ============================================================================
#include <Arduino.h>
#include <esp_system.h>

#include "buzzer.h"
#include "config.h"
#include "faults.h"
#include "flow_lab.h"
#include "install_test.h"
#include "loop_guard.h"
#include "memory_watch.h"
#include "network.h"
#include "opv_check.h"
#include "pins.h"
#include "pressure.h"
#include "profile.h"
#include "pump.h"
#include "scale.h"
#include "settings.h"
#include "shot.h"
#include "steam_watch.h"
#include "storage.h"
#include "tank.h"
#include "temperature.h"
#include "valve.h"
#include "web_api.h"
#include "web_files.h"
#include "web_server.h"

namespace {

uint32_t s_loopPasses = 0;
uint32_t s_lastLoopReportMs = 0;

// True once periodMs has passed. A function, so that a period of 0 in config.h
// (report off) does not make the compiler warn "comparison is always true".
bool periodPassed(uint32_t elapsedMs, uint32_t periodMs) { return elapsedMs >= periodMs; }

// Prints how many times the main loop ran per second, if switched on in config.h.
void reportLoopRate(uint32_t nowMs) {
  if (config::kLoopRateReportMs == 0) return;
  s_loopPasses++;
  if (periodPassed(nowMs - s_lastLoopReportMs, config::kLoopRateReportMs)) {
    Serial.printf("Loop: %lu passes/s\n", static_cast<unsigned long>(s_loopPasses * 1000UL / (nowMs - s_lastLoopReportMs)));
    s_loopPasses = 0;
    s_lastLoopReportMs = nowMs;
  }
}

}  // namespace

// Why the chip last restarted, in plain words (2026-12-21: an unexplained restart after a shot).
const char* restartReason() {
  switch (esp_reset_reason()) {
    case ESP_RST_POWERON:   return "switched on";
    case ESP_RST_SW:        return "restarted by the firmware (update or restart button)";
    case ESP_RST_PANIC:     return "crashed (a firmware fault)";
    case ESP_RST_INT_WDT:
    case ESP_RST_TASK_WDT:
    case ESP_RST_WDT:       return "watchdog (the firmware froze)";
    case ESP_RST_BROWNOUT:  return "brownout (the power supply dipped)";
    case ESP_RST_DEEPSLEEP: return "woke from sleep";
    case ESP_RST_EXT:       return "reset pin";
    default:                return "unknown";
  }
}

// It restarted by itself: a crash, a freeze or a dip in the power.
bool crashed() {
  const esp_reset_reason_t why = esp_reset_reason();
  return why == ESP_RST_PANIC || why == ESP_RST_INT_WDT || why == ESP_RST_TASK_WDT || why == ESP_RST_WDT || why == ESP_RST_BROWNOUT;
}

void setup() {
  valve::begin();                           // first of all: the relay's pin is left alone, so it can not pulse on at start-up
  temperature::heaterOff();                 // and the heater is driven off, not left floating during Wi-Fi
  // A crash in the middle of a coffee does not stop the pump: the brew switch does. Otherwise the pump is off (a crash
  // leaves its pin as it was, and the dimmer library never puts that right).
  digitalWrite(pins::kDimmerThyristor, shot::coffeeCutOff(crashed()) ? HIGH : LOW);
  pinMode(pins::kDimmerThyristor, OUTPUT);
  Serial.begin(config::kSerialBaud);
  delay(config::kBootSettleMs);
  Serial.println("Discreet V2, built " __DATE__ " " __TIME__);
  const char* why = restartReason();
  web_api::setLastRestart(why);
  Serial.printf("Last restart: %s\n", why);

  buzzer::begin();
  faults::begin();

  // 1. The saved settings. The card is released again, because starting Wi-Fi with
  //    the card running breaks the card.
  storage::begin();
  const LoadSource loaded = settings::load();
  valve::setOnHigh(settings::active().valveRelayHigh);   // now it is known which signal is "off": driven from here on
  const bool cardWasThere = storage::isMounted();
  storage::end();

  // 2. Wi-Fi (its own network "Discreet Coffee" if none is set or it cannot join: wifi_mode.h)
  network::begin(settings::active().wifiSsid, settings::active().wifiPassword);

  // 3. The card again, for good
  if (storage::begin()) faults::goodNews(GoodNews::kSdCardFound);
  else faults::raise(FaultCode::kNoSdCard);
  if (cardWasThere) {
    if (loaded == LoadSource::kBackup)        faults::headsUp(HeadsUpCode::kSettingsBackupUsed);
    else if (loaded == LoadSource::kDefaults) faults::headsUp(HeadsUpCode::kSettingsReset);
  }

  profile::begin();                         // the selected pressure profile (needs the card; before the heater)
  tank::begin();                            // the water used so far (needs the card)

  network::startUpdates();
  web_server::begin();
  const esp_reset_reason_t reason = esp_reset_reason();
  install_test::afterRestart(reason == ESP_RST_POWERON ? install_test::Restart::kSwitchedOn
                             : reason == ESP_RST_BROWNOUT ? install_test::Restart::kPowerDipped : install_test::Restart::kOther);
  web_files::setUploadBlocker(shot::brewSwitchOn);   // no uploads during a shot
  web_files::setUploadStarting(temperature::heaterOff);   // the loop stops while a file arrives: heater off, as for updates

  // 4. The machine
  temperature::begin();
  shot::begin();                            // brew switch input, before the dimmer starts
  shot::setWaterCheck(tank::mustAsk);       // little water left: a shot asks first (tank.h)
  shot::setSteamCheck(temperature::steamMode);   // steam on: the brew switch does not start the pump (shot.h)
  pump::begin();
  network::startName();
  scale::begin();

  delay(config::kReadyDelayMs);             // pause before anything starts happening
  loop_guard::begin();                      // from now on: heater and pump off if the loop ever freezes
}

void loop() {
  const uint32_t now = millis();
  loop_guard::alive(now);                   // tells the guard this pass happened (loop_guard.h)

  network::update();
  web_server::handleClient();
  scale::update(now);
  pressure::update(shot::pressureReadable(), now);
  temperature::update(now);
  valve::setFitted(settings::active().valveRelay);   // the 3-way valve relay setting (V2.4.0)
  valve::setOnHigh(settings::active().valveRelayHigh);   // and which way its jumper is (V2.4.8)
  shot::update(now);
  shot::noteCoffee();
  steam_watch::brewSwitch(shot::brewSwitchOn());
  if (shot::brewSwitchOn() && !shot::heldForSteam()) steam_watch::dismiss();   // a shot or a flush: "steaming finished" is over
  flow_lab::update(now);                    // the test shot log (flow_lab.h)
  opv_check::update(now);                   // E2 back on when no OPV check is running (opv_check.h)
  install_test::update(now);                // the new install test's heater part (install_test.h)
  tank::update(now);                        // the water used: after everything that can run the pump (tank.h)
  memory_watch::update(now);
  buzzer::update();

  reportLoopRate(now);
}
