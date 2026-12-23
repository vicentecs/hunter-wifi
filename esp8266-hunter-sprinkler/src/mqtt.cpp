#include <ArduinoJson.h>
#include <ESP8266WiFi.h>

#include <device.h>
#include <mqtt.h>
#include <relay.h>
#include <sensor.h>
#include <settings.h>
#include <web_server_scheduled.h>
#include <wifi.h>
#include <ws_client.h>

// Topics are hunter/<serial>/..., so several controllers can share a broker.
// Filled in by mqttInitTopics(): the chip id is read at run time.
String device_hostname;
String TopicCheckIn;
String TopicResult;
String TopicZone;
String TopicProgram;
String TopicInfo;
String TopicRelay;
String TopicRelayState;

static void mqttInitTopics() {
  if (device_hostname.length()) {
    return;
  }
  device_hostname = deviceSerial();
  String base = "hunter/" + device_hostname;
  TopicCheckIn = base + "/checkIn";
  TopicResult = base + "/result";
  TopicZone = base + "/zone/";
  TopicProgram = base + "/program/";
  // /sensor is the temperature and humidity reading (sensor.cpp).
  TopicInfo = base + "/info";
  TopicRelay = base + "/relay";
  TopicRelayState = base + "/relay/state";
}

WiFiClient espClient;
// MQTT over WebSocket, used when the server is written as ws://host/path
// (plain, e.g. a Cloudflare Tunnel on port 80) or wss://host/path (TLS, 443).
WsClient wsClient;
PubSubClient client(espClient);
// PubSubClient keeps a pointer to the host, so it lives here.
static char mqttHost[sizeof(settings.mqttServer)];

void mqtt_subscribe_topics() {
  for (int i = 1; i <= 48; i++) {
    String zone_number = String(i);
    String TopicZoneFull = TopicZone + zone_number;
    client.subscribe(TopicZoneFull.c_str());
  };
  for (int i = 1; i <= 4; i++) {
    String program_number = String(i);
    String TopicProgramFull = TopicProgram + program_number;
    client.subscribe(TopicProgramFull.c_str());
  };
  // Always subscribed: the relay can be enabled in Ajustes while connected;
  // the callback ignores the topic on a unit without one.
  client.subscribe(TopicRelay.c_str());
}

// Broker connections since boot and failed attempts, for the diagnostics.
static unsigned mqttConnects = 0;
static unsigned mqttFailures = 0;

/** Retained on hunter/<serial>/info at every connect and when the accessories
 * change: what the panel shows about this ESP (the buffer is raised to 384
 * bytes in mqttApplySettings; PubSubClient's default 256 is too tight). */
void mqttPublishInfo() {
  if (!client.connected()) {
    return;
  }
  StaticJsonDocument<512> doc;
  doc["board"] = deviceBoard();
  doc["flash"] = ESP.getFlashChipRealSize() / 1024;  // KB
  doc["fw"] = firmwareVersion();
  doc["mac"] = WiFi.macAddress();
  doc["ip"] = WiFi.localIP().toString();
  doc["rssi"] = WiFi.RSSI();
  doc["relay"] = relayAvailable();
  doc["dht"] = sensorAvailable();
  doc["ssid"] = WiFi.SSID();
  doc["reset"] = ESP.getResetReason();  // why the ESP last started
  doc["core"] = ESP.getCoreVersion();
  doc["cpu"] = ESP.getCpuFreqMHz();
  char msg[340];
  size_t n = serializeJson(doc, msg, sizeof(msg));
  client.publish(TopicInfo.c_str(), (const uint8_t *)msg, n, true);
}

/** Every minute while connected, not retained: signal, uptime, memory and
 * how often the network and the broker dropped. */
void mqttStatsLoop() {
  static unsigned long last = 0;
  if (!client.connected() || (last && millis() - last < 60000)) {
    return;
  }
  last = millis();
  StaticJsonDocument<256> doc;
  doc["up"] = millis() / 1000;  // s since boot (wraps after 49 days)
  doc["rssi"] = WiFi.RSSI();
  doc["ch"] = WiFi.channel();
  doc["heap"] = ESP.getFreeHeap();
  doc["blk"] = ESP.getMaxFreeBlockSize();
  doc["frag"] = ESP.getHeapFragmentation();  // %
  doc["wdrop"] = wifiDropCount();
  doc["mconn"] = mqttConnects;
  doc["mfail"] = mqttFailures;
  doc["ap"] = wifiApActive();
  char msg[240];
  size_t n = serializeJson(doc, msg, sizeof(msg));
  String topic = "hunter/" + device_hostname + "/stats";
  client.publish(topic.c_str(), (const uint8_t *)msg, n, false);
}

/** Retained "suspended" or "active" on hunter/<serial>/relay/state, so a
 * subscriber learns the relay state as soon as it connects. */
void mqttPublishRelayState() {
  if (relayAvailable() && client.connected()) {
    client.publish(TopicRelayState.c_str(),
                   relaySuspended() ? "suspended" : "active", true);
  }
}

void mqtt_connect(const char *MQTT_USER, const char *MQTT_PASSWORD) {
  // First connection since power-up says "Rebooted", later ones "Reconnected".
  static bool boot = true;
  // Attempt to connect
  if (client.connect(deviceHostname().c_str(), MQTT_USER, MQTT_PASSWORD, TopicCheckIn.c_str(),
                     0, 0, "Dead Somewhere")) {
    mqttConnects++;
    // Once connected, publish an announcement...
    if (boot == false) {
      client.publish(TopicCheckIn.c_str(), "Reconnected");
    }
    if (boot == true) {
      client.publish(TopicCheckIn.c_str(), "Rebooted");
      boot = false;
    }
    // ... and resubscribe
    mqtt_subscribe_topics();
    mqttPublishInfo();
    mqttPublishRelayState();
  } else {
    mqttFailures++;
  }
}

void mqttPublishResult(const char *toSend) {
  client.publish(TopicResult.c_str(), toSend);
}

void mqtt_callback(char *topic, byte *payload, unsigned int length) {
  String newTopic = topic;
  StaticJsonDocument<200> doc;
  DeserializationError error = deserializeJson(doc, payload, length);
  if (error) {
    Serial.print(F("deserializeJson() failed: "));
    Serial.println(error.f_str());
    return;
  }
  String action = doc["action"];
  if (newTopic == TopicRelay) {
    // {"action":"suspend"} opens the Hunter's sensor loop, "resume" closes it.
    if (action == "suspend" || action == "resume") {
      relaySetSuspended(action == "suspend");
      mqttPublishRelayState();
    }
    return;
  }
  int time = doc["time"] | 0;
  if (action == "start" && newTopic.startsWith(TopicZone) &&
      (time < 1 || time > 240)) {
    // A missing or out-of-range time would wrap in a byte or stop the zone.
    Serial.println("MQTT start ignored: time must be 1-240");
    return;
  }
  for (byte i = 1; i <= 48; i++) {
    String zone_number = String(i);
    String TopicZoneFull = TopicZone + zone_number;
    if (newTopic == TopicZoneFull.c_str()) {
      if (action == "start") {
        startZone(i, time, "");
      }
      if (action == "stop") {
        stopZone(i, "");
      }
    }
  };
  for (byte i = 1; i <= 4; i++) {
    String program_number = String(i);
    String TopicProgramFull = TopicProgram + program_number;
    if (newTopic == TopicProgramFull.c_str()) {
      if (action == "start") {
        startProgram(i, "");
      }
    }
  };
}
/** (Re)configures the client from the saved settings; call after a change. */
void mqttApplySettings() {
  mqttInitTopics();
  client.disconnect();
  // A broker that does not answer would hold loop() for the default 5 s on
  // every attempt; zone commands run from loop(), so keep it short.
  espClient.setTimeout(1000);
  client.setBufferSize(384);  // /info is ~250 bytes with its topic
  wsClient.setTimeout(2000);
  if (settings.mqttEnable && settings.mqttServer[0]) {
    String server = settings.mqttServer;
    bool tls = server.startsWith("wss://");
    if (tls || server.startsWith("ws://")) {
      // ws(s)://host/path: host for DNS and the Host header, path for the GET.
      server = server.substring(tls ? 6 : 5);
      int slash = server.indexOf('/');
      String path = slash >= 0 ? server.substring(slash) : String("/");
      server = slash >= 0 ? server.substring(0, slash) : server;
      wsClient.setPath(path.c_str());
      wsClient.setSecure(tls);
      client.setClient(wsClient);
    } else {
      client.setClient(espClient);
    }
    strlcpy(mqttHost, server.c_str(), sizeof(mqttHost));
    client.setServer(mqttHost, settings.mqttPort);
    client.setCallback(mqtt_callback);
  }
}

/** Call from loop(): retries the broker every 10 s; each try waits at most
 * ~1 s (use an IP address: a name lookup can take longer). */
void mqttLoop() {
  static unsigned long lastTry = 0;
  if (!settings.mqttEnable || !settings.mqttServer[0] ||
      WiFi.status() != WL_CONNECTED) {
    return;
  }
  if (!client.connected() && (lastTry == 0 || millis() - lastTry >= 10000)) {
    lastTry = millis();
    mqtt_connect(settings.mqttUser, settings.mqttPass);
  }
  client.loop();
}
