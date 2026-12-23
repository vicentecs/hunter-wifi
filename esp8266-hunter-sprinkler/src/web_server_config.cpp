/**
 * Settings API used by the "Ajustes" page: network status, MQTT, the ESP's
 * network password and the reboot into the Wi-Fi setup portal.
 * Passwords are never sent back, only whether one is set.
 */
#include <ArduinoJson.h>

#include <device.h>
#include <mqtt.h>
#include <ota.h>
#include <relay.h>
#include <sensor.h>
#include <settings.h>
#include <web_server.h>
#include <web_server_config.h>
#include <wifi.h>

static String postParam(AsyncWebServerRequest *request, const char *name) {
  return request->hasParam(name, true) ? request->getParam(name, true)->value()
                                       : String();
}

/** Refuses cross-site POSTs (403); true if the request may go on. */
static bool allowPost(AsyncWebServerRequest *request) {
  if (isCrossSite(request)) {
    request->send(403, "text/plain", "Cross-site request refused.");
    return false;
  }
  return true;
}

/** Pin name printed on a D1 mini ("D1"), or "GPIOn" for other boards. */
static String pinName(int gpio) {
  static const int8_t dPins[] = {16, 5, 4, 0, 2, 14, 12, 13, 15};
  for (unsigned i = 0; i < sizeof(dPins); i++) {
    if (dPins[i] == gpio) {
      return "D" + String(i);
    }
  }
  return "GPIO" + String(gpio);
}

/** "hw": which accessories this board can take (pin, or null) and which this
 * unit has. */
static void addHardware(JsonDocument &doc) {
  JsonObject hw = doc.createNestedObject("hw");
  if (relayPin() >= 0) {
    hw["relayPin"] = pinName(relayPin());
  } else {
    hw["relayPin"] = nullptr;
  }
  if (sensorPin() >= 0) {
    hw["dhtPin"] = pinName(sensorPin());
  } else {
    hw["dhtPin"] = nullptr;
  }
  hw["relay"] = relayAvailable();
  hw["dht"] = sensorAvailable();
}

/** GET /api/sensor: just the temperature and humidity, for the page to
 * refresh. */
static void getSensor(AsyncWebServerRequest *request) {
  StaticJsonDocument<256> doc;
  sensorToJson(doc.to<JsonObject>());
  String body;
  serializeJson(doc["sensor"], body);
  request->send(200, "application/json", body);
}

/** GET /api/config */
static void getConfig(AsyncWebServerRequest *request) {
  DynamicJsonDocument doc(1536);
  JsonObject device = doc.createNestedObject("device");
  device["serial"] = deviceSerial();
  device["hostname"] = deviceHostname();
  device["topic"] = "hunter/" + deviceSerial();
  device["board"] = deviceBoard();
  device["fw"] = firmwareVersion();
  // Free heap and the largest free block: TLS needs ~17 KB in one piece.
  device["heap"] = ESP.getFreeHeap();
  device["heapMaxBlock"] = ESP.getMaxFreeBlockSize();
  sensorToJson(doc.as<JsonObject>());
  JsonObject wifi = doc.createNestedObject("wifi");
  wifi["ssid"] = WiFi.SSID();
  wifi["connected"] = WiFi.status() == WL_CONNECTED;
  if (WiFi.status() == WL_CONNECTED) {
    wifi["ip"] = WiFi.localIP().toString();
    wifi["rssi"] = WiFi.RSSI();
  }
  JsonObject ap = doc.createNestedObject("ap");
  ap["active"] = wifiApActive();
  ap["ssid"] = apSsid();
  ap["ip"] = wifiApIp();
  ap["portal"] = SSID_AP;
  JsonObject mqtt = doc.createNestedObject("mqtt");
  mqtt["enable"] = settings.mqttEnable;
  mqtt["server"] = settings.mqttServer;
  mqtt["port"] = settings.mqttPort;
  mqtt["user"] = settings.mqttUser;
  mqtt["hasPassword"] = settings.mqttPass[0] != '\0';
  mqtt["connected"] = client.connected();
  JsonObject relay = doc.createNestedObject("relay");
  relay["available"] = relayAvailable();
  relay["suspended"] = relaySuspended();
  addHardware(doc);
  String body;
  serializeJson(doc, body);
  request->send(200, "application/json", body);
}

/** POST /api/config/mqtt: enable, server, port, user, pass, clear_pass.
 * An empty pass keeps the saved one; clear_pass=1 removes it. */
static void postMqtt(AsyncWebServerRequest *request) {
  if (!allowPost(request)) {
    return;
  }
  bool enable = postParam(request, "enable") == "1";
  String host = postParam(request, "server");
  host.trim();
  long port = postParam(request, "port").toInt();
  if (enable && (host.length() == 0 || host.length() >= sizeof(settings.mqttServer))) {
    request->send(400, "text/plain", "Servidor: de 1 a 63 caracteres.");
    return;
  }
  if (port < 1 || port > 65535) {
    request->send(400, "text/plain", "Porta: de 1 a 65535.");
    return;
  }
  String user = postParam(request, "user");
  String pass = postParam(request, "pass");
  if (user.length() >= sizeof(settings.mqttUser) ||
      pass.length() >= sizeof(settings.mqttPass)) {
    request->send(400, "text/plain", "Usuário e senha: até 63 caracteres.");
    return;
  }
  settings.mqttEnable = enable;
  settingsCopy(settings.mqttServer, sizeof(settings.mqttServer), host);
  settings.mqttPort = port;
  settingsCopy(settings.mqttUser, sizeof(settings.mqttUser), user);
  if (postParam(request, "clear_pass") == "1") {
    settings.mqttPass[0] = '\0';
  } else if (pass.length()) {
    settingsCopy(settings.mqttPass, sizeof(settings.mqttPass), pass);
  }
  settingsSave();
  mqttApplySettings();
  request->send(200, "application/json", "{\"saved\":true}");
}

/** POST /api/config/ap: pass (8-63 characters, WPA2). */
static void postAp(AsyncWebServerRequest *request) {
  if (!allowPost(request)) {
    return;
  }
  String pass = postParam(request, "pass");
  if (pass.length() < 8 || pass.length() >= sizeof(settings.apPass)) {
    request->send(400, "text/plain", "A senha precisa de 8 a 63 caracteres.");
    return;
  }
  settingsCopy(settings.apPass, sizeof(settings.apPass), pass);
  settingsSave();
  request->send(200, "application/json", "{\"saved\":true}");
  wifiApplyApPassword();
}

/** POST /api/config/factory, confirm=APAGAR: erases every setting of this ESP
 * (MQTT, its network password, accessories, the saved home network) and
 * reboots into the setup portal. The page asks for confirmation first. */
static void postFactory(AsyncWebServerRequest *request) {
  if (!allowPost(request)) {
    return;
  }
  if (postParam(request, "confirm") != "APAGAR") {
    request->send(400, "text/plain", "Confirme com APAGAR.");
    return;
  }
  settingsFactoryReset();
  wifiForgetNetwork();
  request->send(200, "application/json", "{\"reset\":true}");
  requestReboot();
}

/** POST /api/config/portal: reboot into the Wi-Fi setup portal. */
static void postPortal(AsyncWebServerRequest *request) {
  if (!allowPost(request)) {
    return;
  }
  settings.portalOnBoot = true;
  settingsSave();
  request->send(200, "application/json", "{\"rebooting\":true}");
  requestReboot();
}

/** POST /api/relay: suspend=1 opens the Hunter's sensor loop (watering
 * suspended), suspend=0 closes it. Answers the new state. */
static void postRelay(AsyncWebServerRequest *request) {
  if (!allowPost(request)) {
    return;
  }
  if (!relayAvailable()) {
    request->send(404, "text/plain", "Este ESP não tem relé de sensor.");
    return;
  }
  String v = postParam(request, "suspend");
  if (v != "0" && v != "1") {
    request->send(400, "text/plain", "suspend: 0 ou 1.");
    return;
  }
  relaySetSuspended(v == "1");
  mqttPublishRelayState();
  request->send(200, "application/json",
                relaySuspended() ? "{\"suspended\":true}" : "{\"suspended\":false}");
}

/** POST /api/config/hw: relay=0|1, dht=0|1 (each optional). Which
 * accessories this unit has; only for pins the board's build sets. */
static void postHardware(AsyncWebServerRequest *request) {
  if (!allowPost(request)) {
    return;
  }
  String relay = postParam(request, "relay");
  String dht = postParam(request, "dht");
  if ((relay.length() && relay != "0" && relay != "1") ||
      (dht.length() && dht != "0" && dht != "1")) {
    request->send(400, "text/plain", "relay e dht: 0 ou 1.");
    return;
  }
  if ((relay == "1" && relayPin() < 0) || (dht == "1" && sensorPin() < 0)) {
    request->send(400, "text/plain", "Esta placa não tem pino para esse acessório.");
    return;
  }
  if (relay.length() && (relay == "1") != relayAvailable()) {
    relaySetEnabled(relay == "1");
    mqttPublishRelayState();
  }
  if (dht.length() && (dht == "1") != sensorAvailable()) {
    sensorSetEnabled(dht == "1");
  }
  mqttPublishInfo();
  request->send(200, "application/json", "{\"saved\":true}");
}

void setup_ConfigRoutes() {
  server.on("/api/config/hw", HTTP_POST, postHardware);
  server.on("/api/relay", HTTP_POST, postRelay);
  server.on("/api/sensor", HTTP_GET, getSensor);
  server.on("/api/config/mqtt", HTTP_POST, postMqtt);
  server.on("/api/config/ap", HTTP_POST, postAp);
  server.on("/api/config/portal", HTTP_POST, postPortal);
  server.on("/api/config/factory", HTTP_POST, postFactory);
  server.on("/api/config", HTTP_GET, getConfig);
}
