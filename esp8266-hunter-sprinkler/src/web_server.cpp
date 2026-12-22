/**
 * This file includes sets up the web server to serve teh API and webpage
 * to esily control the Hunter Irrigation System.
 *
 * First version: July 2020 - Eloi Codina Torras
 */
#include <ESP8266mDNS.h>
#include <ESPAsyncTCP.h>

#include <device.h>
#include <global_config.h>
#include <ota.h>
#include <web_interface.h>
#include <web_server.h>
#include <web_server_api.h>
#include <web_server_config.h>

/**
 * Configure the paths and start the server.
 */
void setup_WebServer() {
  setup_APIRoutes();
  server.begin();
  // Without mDNS the device is still reachable by IP, so keep going.
  if (MDNS.begin(deviceHostname())) {
    Serial.println("mDNS responder started");
    MDNS.addService("http", "tcp", 80);
  } else {
    Serial.println("Error setting up MDNS responder!");
  }
}

/**
 * True when a browser sends the request on behalf of another site (CSRF).
 * Browsers mark those with Sec-Fetch-Site or an Origin that is not this
 * device; clients such as curl or Home Assistant send neither and pass.
 */
bool isCrossSite(AsyncWebServerRequest *request) {
  if (request->hasHeader("Sec-Fetch-Site") &&
      request->header("Sec-Fetch-Site") == "cross-site") {
    return true;
  }
  if (request->hasHeader("Origin")) {
    String origin = request->header("Origin");
    int start = origin.indexOf("://");
    String originHost = start < 0 ? origin : origin.substring(start + 3);
    return !originHost.equalsIgnoreCase(request->host());
  }
  return false;
}

/**
 * Set up all the API routes
 */
void setup_APIRoutes() {
  // Before "/api": the server matches path prefixes in registration order.
  setup_ConfigRoutes();
  server.on("/api/start/zone", HTTP_GET, startZoneRequest);
  server.on("/api/start/program", HTTP_GET, startProgramRequest);
  server.on("/api/stop/zone", HTTP_GET, stopZoneRequest);
  server.on("/api/start", HTTP_GET, [](AsyncWebServerRequest *request) {
    request->send_P(400, "text/plain", "What should I start?");
  });
  server.on("/api", HTTP_GET, [](AsyncWebServerRequest *request) {
    request->send_P(403, "text/plain", "This is the API root");
  });
  server.on("/", HTTP_GET,
            [](AsyncWebServerRequest *request) { request->redirect("/home"); });
  server.on("/home", HTTP_GET,
            [](AsyncWebServerRequest *request) { handleHomePage(request); });
  server.on("/update", HTTP_GET,
            [](AsyncWebServerRequest *request) { handleUpdate(request); });
  server.on("/zone", HTTP_GET,
            [](AsyncWebServerRequest *request) { handleRunZone(request); });
  server.on("/program", HTTP_GET,
            [](AsyncWebServerRequest *request) { handleRunProgram(request); });
  server.on(
      "/doUpdate", HTTP_POST, handleUpdateDone,
      [](AsyncWebServerRequest *request, const String &filename, size_t index,
         uint8_t *data, size_t len, bool final) {
        handleDoUpdate(request, filename, index, data, len, final);
      });

  server.onNotFound(handleNotFound);
}

void handleNotFound(AsyncWebServerRequest *request) {
  request->send(404);
}