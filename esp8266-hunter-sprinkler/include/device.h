#ifndef DEVICE_H
#define DEVICE_H

#include <Arduino.h>

// Serial of this ESP: the last 4 hex digits of its MAC (chip id), e.g. "2AAB".
// It names everything that must differ between two controllers on the same
// network: MQTT topics and client id, the .local address, the ESP's network.
String deviceSerial();
// "hunter-2aab": mDNS (.local) and DHCP host name.
String deviceHostname();
// Board name for the panel ("Wemos D1 mini", "ESP-01").
const char *deviceBoard();
// Firmware version: build time, "yy.mm.dd.hhmm".
const char *firmwareVersion();

#endif
