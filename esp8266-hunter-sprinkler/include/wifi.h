#ifndef WIFI_H
#define WIFI_H

#include <ESP8266WiFi.h>
#include <ESPAsyncWiFiManager.h>
#include <ESPAsyncWebServer.h>
#include <ESPAsyncTCP.h>

#include <global_config.h>

void setup_wifi();
void wifiLoop();
bool wifiApActive();
String apSsid();
String wifiApIp();
void wifiApplyApPassword();

#endif
