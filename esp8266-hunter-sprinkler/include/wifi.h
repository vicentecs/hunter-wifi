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
// Forgets the home network saved in the Wi-Fi SDK area (the next boot opens
// the setup portal).
void wifiForgetNetwork();

// Times the home network dropped since boot (for the panel's diagnostics).
unsigned wifiDropCount();

#endif
