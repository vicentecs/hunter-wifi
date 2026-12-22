#ifndef SETTINGS_H
#define SETTINGS_H

#include <Arduino.h>

/**
 * Device settings kept in the ESP8266 EEPROM sector, which sits after the
 * LittleFS partition: updating the page files no longer erases them.
 */
struct Settings {
  uint32_t magic;
  bool mqttEnable;
  char mqttServer[64];
  uint16_t mqttPort;
  char mqttUser[64];
  char mqttPass[64];
  // Password of the ESP's own networks: the fallback access point and the
  // Wi-Fi setup portal. WPA2 needs 8 to 63 characters.
  char apPass[64];
  // Set by "Reiniciar para configurar o Wi-Fi"; cleared as the portal opens.
  bool portalOnBoot;
};

extern Settings settings;

void settingsLoad();
void settingsSave();
// Copies a String into a fixed field, truncating to fit.
void settingsCopy(char *dst, size_t size, const String &src);

#endif
