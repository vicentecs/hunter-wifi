#include <global_config.h>
#include <relay.h>
#include <settings.h>

#ifdef RELAY_PIN
// Most relay modules for the D1 mini (the "Relay Shield", on D1) switch on
// with a high level; build with -DRELAY_ACTIVE_LOW for modules that do not.
#ifdef RELAY_ACTIVE_LOW
#define RELAY_ON LOW
#define RELAY_OFF HIGH
#else
#define RELAY_ON HIGH
#define RELAY_OFF LOW
#endif

static void relayWrite(bool on) { digitalWrite(RELAY_PIN, on ? RELAY_ON : RELAY_OFF); }

bool relayAvailable() { return true; }

void relaySetup() {
  relayWrite(false);
  pinMode(RELAY_PIN, OUTPUT);
  relayWrite(relaySuspended());
  Serial.printf("Sensor relay on GPIO%d: %s\n", RELAY_PIN,
                relaySuspended() ? "watering suspended" : "watering allowed");
}
#else
static void relayWrite(bool) {}
bool relayAvailable() { return false; }
void relaySetup() {}
#endif

bool relaySuspended() { return relayAvailable() && settings.sensorSuspend == 1; }

void relaySetSuspended(bool on) {
  if (!relayAvailable()) {
    return;
  }
  settings.sensorSuspend = on ? 1 : 0;
  settingsSave();
  relayWrite(on);
  Serial.println(on ? "Watering suspended (sensor relay on)"
                    : "Watering resumed (sensor relay off)");
}
