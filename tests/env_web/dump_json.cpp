#include <Arduino.h>
#include <dimmable_light.h>
#include <PID_v1.h>
#include <max6675.h>
#include "ble_scale.h"
#include "pins.h"
#include "pump.h"
#include "pressure.h"
#include "settings.h"
#include "temperature.h"
#include "web_api.h"
void fakeBle(bool, float);
int main() { settings::load(); temperature::begin(); pump::begin(); fakeBle(true, 12.5f); settings::setWeighWith(ScaleSource::kBluetooth); ThermoFake::value() = 92.4; temperature::update(500000); pump::startAt(9);
  FILE* f = fopen("status.json", "w"); fputs(web_api::statusJson().c_str(), f); fclose(f); f = fopen("limits.json", "w"); fputs(web_api::limitsJson().c_str(), f); fclose(f); return 0; }
