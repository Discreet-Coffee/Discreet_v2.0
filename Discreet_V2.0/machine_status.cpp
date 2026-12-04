#include "machine_status.h"

#include <Arduino.h>
#include <string.h>

#include "ble_scale.h"
#include "faults.h"
#include "load_cell.h"
#include "pressure.h"
#include "profile.h"
#include "pump.h"
#include "scale.h"
#include "settings.h"
#include "shot.h"
#include "temperature.h"
#include "valve.h"

namespace machine_status {

void collect(MachineStatus& s) {
  s.temperatureC  = static_cast<float>(temperature::displayC());
  s.targetTempC   = static_cast<float>(temperature::targetDisplayC());
  s.heaterOn      = temperature::heaterOn();
  s.steaming      = temperature::steamMode();

  s.pressureBar   = static_cast<float>(pressure::bar());
  s.pumpPower     = pump::appliedPower();   // the real drive, not the stored figure (2026-12-03)

  s.shotState     = shot::state();
  s.shotSeconds   = shot::shotSeconds();
  s.brewSwitchOn  = shot::brewSwitchOn();
  s.valveReleased = valve::isReleased();

  s.scaleOn       = scale::available();
  // during a shot: the scale that shot is using. Between shots: the one a shot
  // would use now, so the display follows the Bluetooth scale connecting or not.
  s.scaleSource   = shot::brewSwitchOn() ? scale::source() : scale::sourceNow();
  s.scaleTrust    = scale::trust();
  s.weightG       = scale::weightG();

  s.activeFault   = faults::current();

  strncpy(s.profileName, profile::activeName(), kProfileNameMaxLen);
  s.profileName[kProfileNameMaxLen] = 0;
  s.profileStep      = shot::profileStep();
  s.profileStepCount = shot::profileStepCount();
  s.profileTargetBar = static_cast<float>(shot::profileTargetBar());
  const profile::Profile* sel = profile::active();
  s.profileStopAtWeightG = sel ? sel->stopAtWeightG : 0;
  s.profileTemperatureC  = sel ? sel->temperatureC : 0;

  s.settings      = settings::active();
  s.live          = settings::live();

  s.freeHeapBytes           = ESP.getFreeHeap();
  s.lowestFreeHeapBytes     = ESP.getMinFreeHeap();
  s.loopStackSpareBytes     = static_cast<int32_t>(uxTaskGetStackHighWaterMark(NULL));  // the main loop (this task)
  s.scaleStackSpareBytes    = ble_scale::stackSpareBytes();
  s.loadCellStackSpareBytes = load_cell::stackSpareBytes();
}

}  // namespace machine_status
