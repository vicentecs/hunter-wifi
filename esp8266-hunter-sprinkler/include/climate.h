#ifndef CLIMATE_H
#define CLIMATE_H

#include <Arduino.h>

/**
 * DHT11 temperature and humidity sensor on the pin the build sets (-DDHT_PIN;
 * D1 mini: D4, GPIO2), used only when enabled in Ajustes. Read every 30 s
 * from loop(); the last good reading is kept.
 */
struct ClimateReading {
  bool valid;           // false until the first good reading
  float temperature;    // °C
  float humidity;       // % relative
  unsigned long at;     // millis() of the reading
};

// GPIO the build sets for the DHT11, or -1.
int climatePin();
// True when this unit has a DHT11 (pin in the build and enabled in Ajustes).
bool climateAvailable();
void climateSetEnabled(bool on);
// Call from loop(); returns true when a new reading came in.
bool climateLoop();
const ClimateReading &climateLast();

#endif
