#include <climate.h>
#include <settings.h>

static ClimateReading last = {false, 0, 0, 0};

const ClimateReading &climateLast() { return last; }

#ifdef DHT_PIN
#include <DHT.h>

#define CLIMATE_EVERY_MS 30000
static DHT dht(DHT_PIN, DHT11);
static bool started = false;

int climatePin() { return DHT_PIN; }

bool climateLoop() {
  static unsigned long lastTry = 0;
  if (!climateAvailable()) {
    return false;
  }
  if (!started) {
    dht.begin();
    started = true;
    lastTry = millis() - CLIMATE_EVERY_MS + 2000;  // the DHT11 needs ~1 s
  }
  if (millis() - lastTry < CLIMATE_EVERY_MS) {
    return false;
  }
  lastTry = millis();
  float h = dht.readHumidity();
  float t = dht.readTemperature();
  if (isnan(h) || isnan(t)) {
    Serial.println("DHT11: no reading");
    return false;
  }
  last = {true, t, h, millis()};
  return true;
}
#else
int climatePin() { return -1; }
bool climateLoop() { return false; }
#endif

bool climateAvailable() { return climatePin() >= 0 && settings.dhtEnable == 1; }

void climateSetEnabled(bool on) {
  settings.dhtEnable = on ? 1 : 0;
  settingsSave();
  if (!on) {
    last.valid = false;
  }
}
