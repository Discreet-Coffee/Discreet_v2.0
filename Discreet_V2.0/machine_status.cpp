#include "machine_status.h"

#include <string.h>

#include "faults.h"
#include "memory_watch.h"
#include "predict.h"
#include "pressure.h"
#include "profile.h"
#include "pump.h"
#include "scale.h"
#include "settings.h"
#include "shot.h"
#include "steam_watch.h"
#include "temperature.h"
#include "valve.h"

namespace machine_status {

void collect(MachineStatus& s) {
  s.temperatureC  = static_cast<float>(temperature::displayC());
  s.targetTempC   = static_cast<float>(temperature::targetDisplayC());
  s.heaterOn      = temperature::heaterOn();
  s.steaming      = temperature::steamMode();
  s.steamState    = steam_watch::state();

  s.pressureBar   = static_cast<float>(pressure::bar());
  s.pumpPower     = pump::appliedPower();   // the real drive, not the stored figure (2026-12-03)

  s.shotState     = shot::state();
  s.shotSeconds   = shot::shotSeconds();
  s.brewSwitchOn  = shot::brewSwitchOn();
  s.valveReleased = valve::isReleased();

  // during a shot: the scale that shot is using. Between shots: the one a shot
  // would use now, so the display follows the Bluetooth scale connecting or not.
  s.scaleSource   = shot::brewSwitchOn() ? scale::source() : scale::sourceNow();
  s.scaleTrust    = scale::trust();
  // predicted weight (2026-12-11) counts as a weight to show, and is the weight shown
  const bool predicting = (s.scaleSource == ScaleSource::kPredict);
  s.scaleOn       = scale::available() || predicting;
  s.weightG       = predicting ? scale::predictedWeightG() : scale::shownG();
  s.loadCellNoiseG = scale::noiseG();
  s.predictedG    = scale::predictedWeightG();
  s.pumpedG       = predict::pumpedG();
  s.predictReady  = predict::ready();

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

  const memory_watch::Readings mem = memory_watch::read();
  s.freeHeapBytes           = mem.freeHeapBytes;
  s.lowestFreeHeapBytes     = mem.lowestFreeHeapBytes;
  s.loopStackSpareBytes     = mem.loopStackSpareBytes;   // the main loop (status is built there)
  s.scaleStackSpareBytes    = mem.scaleStackSpareBytes;
  s.loadCellStackSpareBytes = mem.loadCellStackSpareBytes;
}

}  // namespace machine_status
