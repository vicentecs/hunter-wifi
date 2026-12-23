#include <device.h>
#include <fw_version.h>

const char *deviceBoard() {
#if defined(ARDUINO_ESP8266_WEMOS_D1MINI)
  return "Wemos D1 mini";
#elif defined(ARDUINO_ESP8266_WEMOS_D1MINIPRO)
  return "Wemos D1 mini Pro";
#elif defined(ARDUINO_ESP8266_ESP01)
  return "ESP-01";
#else
  return ARDUINO_BOARD;
#endif
}

const char *firmwareVersion() { return FW_VERSION; }

String deviceSerial() {
  char id[5];
  snprintf(id, sizeof(id), "%04X", (unsigned)(ESP.getChipId() & 0xFFFF));
  return String(id);
}

String deviceHostname() {
  String name = "hunter-" + deviceSerial();
  name.toLowerCase();
  return name;
}
