#include "LittleFS.h"
#include <web_interface.h>
#include <ESPAsyncWebServer.h>

void handleHomePage(AsyncWebServerRequest *request) {
  if (!LittleFS.exists("/index.html") && !LittleFS.exists("/index.html.gz")) {
    // The page files are missing (e.g. a page update was cut short): offer a
    // bare upload form so they can be sent again without a cable.
    request->send(200, "text/html",
                  "<!DOCTYPE html><meta charset='utf-8'><title>Irrigacao</title>"
                  "<p>Arquivos da pagina ausentes. Envie o littlefs.bin "
                  "(ou o firmware.bin):</p>"
                  "<form method='POST' action='/doUpdate' "
                  "enctype='multipart/form-data'><input type='file' "
                  "name='update'> <input type='submit' value='Enviar'></form>");
    return;
  }
  request->send(LittleFS, "/index.html", String());
}

void handleRunZone(AsyncWebServerRequest *request) {
  request->send(LittleFS, "/runzone.html", String());
}

void handleRunProgram(AsyncWebServerRequest *request) {
  request->send(LittleFS, "/runprogram.html", String());
}