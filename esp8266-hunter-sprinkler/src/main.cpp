/**
 * First version: July 2020 - Eloi Codina Torras
 */
#include "LittleFS.h"
#include <ESP8266mDNS.h>

#include <device.h>
#include <mqtt.h>
#include <relay.h>
#include <climate.h>
#include <ota.h>
#include <settings.h>
#include <web_server.h>
#include <wifi.h>

AsyncWebServer server = AsyncWebServer(80);

void setup() {
#if REM_PIN == 3
  // REM on GPIO3 (RX): keep the pin free for the Hunter line.
  Serial.begin(SERIAL_SPEED, SERIAL_8N1, SERIAL_TX_ONLY);
  pinMode(REM_PIN, OUTPUT);
  digitalWrite(REM_PIN, LOW);
#else
  Serial.begin(SERIAL_SPEED);
#endif
  Serial.println("mounting FS...");
  if (LittleFS.begin()) {
    Serial.println("mounted file system");
  } else {
    Serial.println("failed to mount FS");
  }
  // MQTT and the ESP's network password live in EEPROM (settings.cpp).
  settingsLoad();
  relaySetup();

  setup_wifi();
  setup_WebServer();
  mqttApplySettings();

  Serial.print("\nIP address: ");
  Serial.println(wifiApActive() ? wifiApIp() : WiFi.localIP().toString());
  if (settings.mqttEnable) {
    Serial.printf("MQTT %s:%u\n", settings.mqttServer, settings.mqttPort);
  }
  Serial.printf("Serial %s. Ready! Open http://%s.local in your browser\n",
                deviceSerial().c_str(), deviceHostname().c_str());
}

void loop() {
  // Nothing here may block: scheduled zone commands and the post-update
  // reboot both run from loop().
  wifiLoop();
  mqttLoop();
  if (climateLoop()) {
    mqttPublishClimate();
  }
  MDNS.update();
  otaLoop();
}
