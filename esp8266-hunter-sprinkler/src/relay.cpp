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

int relayPin() { return RELAY_PIN; }

/** Drives the pin only while the relay is enabled in Ajustes; otherwise the
 * pin is left as an input, free for whatever else is wired there. */
static void relayApply() {
  if (relayAvailable()) {
    digitalWrite(RELAY_PIN, relaySuspended() ? RELAY_ON : RELAY_OFF);
    pinMode(RELAY_PIN, OUTPUT);
  } else {
    pinMode(RELAY_PIN, INPUT);
  }
}
#else
int relayPin() { return -1; }
static void relayApply() {}
#endif

bool relayAvailable() { return relayPin() >= 0 && settings.relayEnable == 1; }

void relaySetup() {
  relayApply();
  if (relayAvailable()) {
    Serial.printf("Sensor relay on GPIO%d: %s\n", relayPin(),
                  relaySuspended() ? "watering suspended" : "watering allowed");
  }
}

bool relaySuspended() { return relayAvailable() && settings.sensorSuspend == 1; }

void relaySetSuspended(bool on) {
  if (!relayAvailable()) {
    return;
  }
  settings.sensorSuspend = on ? 1 : 0;
  settingsSave();
  relayApply();
  Serial.println(on ? "Watering suspended (sensor relay on)"
                    : "Watering resumed (sensor relay off)");
}

void relaySetEnabled(bool on) {
  settings.relayEnable = on ? 1 : 0;
  // Removing the relay must never leave the controller suspended.
  if (!on) {
    settings.sensorSuspend = 0;
  }
  settingsSave();
  relayApply();
}
