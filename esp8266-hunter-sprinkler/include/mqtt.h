#ifndef MQTT_H
#define MQTT_H

#include <global_config.h>
#include <PubSubClient.h>
#include <ESP8266WiFi.h>

extern String TopicCheckIn;
extern String TopicCommands;
extern String TopicStatus;
extern PubSubClient client;
extern WiFiClient espClient;

extern String device_hostname;
extern String TopicCheckIn;
extern String TopicResult;
extern String TopicZone;
extern String TopicProgram;

void mqtt_connect(const char *MQTT_USER, const char *MQTT_PASSWORD);
void mqttApplySettings();
void mqttLoop();
void mqttPublishRelayState();
void mqttPublishInfo();
// Call from loop(): diagnostics on hunter/<serial>/stats every minute.
void mqttStatsLoop();
void mqttPublishResult(const char *toSend);
void mqtt_subscribe_topics ();
void mqtt_callback(char* topic, byte* payload, unsigned int length);

#endif