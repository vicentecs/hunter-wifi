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
 */

// True when this build has a relay.
bool relayAvailable();
// Applies the saved state; call once, early in setup().
void relaySetup();
// True while watering is suspended (relay on).
bool relaySuspended();
// Suspends (true) or resumes (false) watering; saved, survives a reboot.
void relaySetSuspended(bool on);

#endif
