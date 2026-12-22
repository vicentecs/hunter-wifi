#ifndef RELAY_H
#define RELAY_H

#include <Arduino.h>

/**
 * Relay on the Hunter's sensor input (SEN terminals), built with -DRELAY_PIN.
 * Wire the relay's COM and NC contacts into the sensor loop (in place of the
 * jumper, or in series with a rain sensor): relay off = loop closed = the
 * controller waters normally; relay on = loop open = the controller suspends
 * watering, its own schedules included. Power loss or a reboot leaves the
 * relay off, so a dead ESP never stops the garden from being watered.
 * The Hunter's sensor switch must be set to "Active".
 * The build names the pin (-DRELAY_PIN); whether this unit has a relay is a
 * setting (Ajustes), so one firmware serves units with and without it.
 */

// GPIO the board's build sets for the relay, or -1 (no pin, e.g. ESP-01).
int relayPin();
// Records whether this unit has the relay; off also resumes watering.
void relaySetEnabled(bool on);

// True when this unit has a relay (pin in the build and enabled in Ajustes).
bool relayAvailable();
// Applies the saved state; call once, early in setup().
void relaySetup();
// True while watering is suspended (relay on).
bool relaySuspended();
// Suspends (true) or resumes (false) watering; saved, survives a reboot.
void relaySetSuspended(bool on);

#endif
