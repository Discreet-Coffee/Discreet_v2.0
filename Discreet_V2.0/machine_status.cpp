#include "machine_status.h"

#include "faults.h"
#include "pressure.h"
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
  s.pumpPower     = pump::power();

  s.shotState     = shot::state();
  s.shotSeconds   = shot::shotSeconds();
  s.brewSwitchOn  = shot::brewSwitchOn();
  s.valveReleased = valve::isReleased();

  s.scaleOn       = scale::available();
  s.scaleSource   = scale::source();
  s.scaleTrust    = scale::trust();
  s.weightG       = scale::weightG();

  s.activeFault   = faults::current();

  s.settings      = settings::active();
  s.live          = settings::live();
}

}  // namespace machine_status
