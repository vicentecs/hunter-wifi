#include <ArduinoJson.h>
#include <EEPROM.h>
#include <LittleFS.h>

#include <global_config.h>
#include <settings.h>

// Change when the Settings layout changes: old data is then reset.
#define SETTINGS_MAGIC 0x48554E31  // "HUN1"

Settings settings;

void settingsCopy(char *dst, size_t size, const String &src) {
  strncpy(dst, src.c_str(), size - 1);
  dst[size - 1] = '\0';
}

static void settingsDefaults() {
  memset(&settings, 0, sizeof(settings));
  settings.magic = SETTINGS_MAGIC;
  settings.mqttPort = 1883;
  settingsCopy(settings.apPass, sizeof(settings.apPass), PWD_AP);
}

/**
 * Earlier firmware kept MQTT in /config.json on LittleFS. Read it once so an
 * existing setup carries over.
 */
static void migrateConfigJson() {
  if (!LittleFS.exists("/config.json")) {
    return;
  }
  File file = LittleFS.open("/config.json", "r");
  if (!file) {
    return;
  }
  DynamicJsonDocument doc(1024);
  if (!deserializeJson(doc, file)) {
    settings.mqttEnable = doc["mqtt_enable"] | false;
    settingsCopy(settings.mqttServer, sizeof(settings.mqttServer),
                 doc["mqtt_server"] | "");
    settings.mqttPort = doc["mqtt_port"] | 1883;
    settingsCopy(settings.mqttUser, sizeof(settings.mqttUser),
                 doc["mqtt_username"] | "");
    settingsCopy(settings.mqttPass, sizeof(settings.mqttPass),
                 doc["mqtt_password"] | "");
    Serial.println("settings: MQTT migrated from /config.json");
  }
  file.close();
}

/** Call after LittleFS.begin(). */
void settingsLoad() {
  EEPROM.begin(sizeof(Settings));
  EEPROM.get(0, settings);
  if (settings.magic != SETTINGS_MAGIC) {
    Serial.println("settings: none saved, using defaults");
    settingsDefaults();
    migrateConfigJson();
    settingsSave();
  }
  // Guard against a field saved without its terminator.
  settings.mqttServer[sizeof(settings.mqttServer) - 1] = '\0';
  settings.mqttUser[sizeof(settings.mqttUser) - 1] = '\0';
  settings.mqttPass[sizeof(settings.mqttPass) - 1] = '\0';
  settings.apPass[sizeof(settings.apPass) - 1] = '\0';
  if (strlen(settings.apPass) < 8) {
    settingsCopy(settings.apPass, sizeof(settings.apPass), PWD_AP);
  }
}

void settingsSave() {
  EEPROM.put(0, settings);
  EEPROM.commit();
}

void settingsFactoryReset() {
  settingsDefaults();
  settingsSave();
}
