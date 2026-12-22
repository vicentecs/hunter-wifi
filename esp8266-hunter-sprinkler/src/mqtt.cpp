#include <ArduinoJson.h>
#include <ESP8266WiFi.h>

#include <device.h>
#include <mqtt.h>
#include <relay.h>
#include <climate.h>
#include <settings.h>
#include <web_server_scheduled.h>
#include <wifi.h>

// Topics are hunter/<serial>/..., so several controllers can share a broker.
// Filled in by mqttInitTopics(): the chip id is read at run time.
String device_hostname;
String TopicCheckIn;
String TopicResult;
String TopicZone;
String TopicProgram;
String TopicSensor;
String TopicSensorState;
String TopicClimate;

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
  TopicSensor = base + "/sensor";
  TopicSensorState = base + "/sensor/state";
  TopicClimate = base + "/climate";
}

WiFiClient espClient;
PubSubClient client(espClient);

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
  client.subscribe(TopicSensor.c_str());
}

/** Retained "suspended" or "active" on hunter/<serial>/sensor/state, so a
 * subscriber learns the relay state as soon as it connects. */
/** Retained {"temperature":24.0,"humidity":61.0} on hunter/<serial>/climate,
 * after every new DHT11 reading (30 s). */
void mqttPublishClimate() {
  const ClimateReading &c = climateLast();
  if (!c.valid || !client.connected()) {
    return;
  }
  char msg[64];
  snprintf(msg, sizeof(msg), "{\"temperature\":%.1f,\"humidity\":%.0f}",
           c.temperature, c.humidity);
  client.publish(TopicClimate.c_str(), msg, true);
}

void mqttPublishSensorState() {
  if (relayAvailable() && client.connected()) {
    client.publish(TopicSensorState.c_str(),
                   relaySuspended() ? "suspended" : "active", true);
  }
}

void mqtt_connect(const char *MQTT_USER, const char *MQTT_PASSWORD) {
  // First connection since power-up says "Rebooted", later ones "Reconnected".
  static bool boot = true;
  // Attempt to connect
  if (client.connect(deviceHostname().c_str(), MQTT_USER, MQTT_PASSWORD, TopicCheckIn.c_str(),
                     0, 0, "Dead Somewhere")) {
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
    mqttPublishSensorState();
    mqttPublishClimate();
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
  if (newTopic == TopicSensor) {
    // {"action":"suspend"} opens the Hunter's sensor loop, "resume" closes it.
    if (action == "suspend" || action == "resume") {
      relaySetSuspended(action == "suspend");
      mqttPublishSensorState();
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
  if (settings.mqttEnable && settings.mqttServer[0]) {
    client.setServer(settings.mqttServer, settings.mqttPort);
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
