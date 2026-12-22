#include "LittleFS.h"
#include <Updater.h>
#include <flash_hal.h>

#include <ota.h>
#define U_PART U_FS

static bool rebootPending = false;
static unsigned long rebootAt = 0;
static int lastPercent = -1;
static bool updateOk = false;

void handleUpdate(AsyncWebServerRequest *request) {
  request->send(LittleFS, "/update.html", String());
}

/**
 * Receives the uploaded file chunk by chunk and writes it with Updater.
 * It sends no response: the response goes out in handleUpdateDone, once the
 * whole file has arrived. Answering on the first chunk made clients stop
 * sending, which left the update cut short.
 */
void handleDoUpdate(AsyncWebServerRequest *request, const String &filename,
                    size_t index, uint8_t *data, size_t len, bool final) {
  if (!index) {
    // An earlier upload that was cut short leaves Updater "running" and
    // makes begin() refuse; drop it first.
    if (Update.isRunning()) {
      Update.end(false);
    }
    // A file name containing "spiffs" updates the filesystem.
    int cmd = (filename.indexOf("spiffs") > -1) ? U_PART : U_FLASH;
    // The request length includes the multipart wrapping, so it is an upper
    // bound of the file size. For the filesystem that bound can overflow the
    // partition, so ask for the whole partition instead; end(true) trims the
    // size to what was really written.
    size_t size = (cmd == U_PART) ? (size_t)(FS_end - FS_start)
                                  : request->contentLength();
    Serial.printf("Update %s, up to %u bytes\n",
                  cmd == U_PART ? "filesystem" : "firmware", size);
    lastPercent = -1;
    updateOk = false;
    Update.runAsync(true);
    if (!Update.begin(size, cmd)) {
      Update.printError(Serial);
    }
  }

  if (Update.isRunning() && !Update.hasError()) {
    if (Update.write(data, len) != len) {
      Update.printError(Serial);
    } else {
      int percent = (Update.progress() * 100) / request->contentLength();
      if (percent / 10 != lastPercent / 10) {
        Serial.printf("Progress: %d%%\n", percent);
        lastPercent = percent;
      }
    }
  }

  if (final && Update.isRunning()) {
    if (!Update.end(true)) {
      Update.printError(Serial);
    } else {
      updateOk = true;
      Serial.println("Update complete");
    }
  }
}

/**
 * Called after the whole upload arrived: reports the result and, on success,
 * schedules the reboot so the response can reach the client first.
 */
void handleUpdateDone(AsyncWebServerRequest *request) {
  if (!updateOk) {
    String error = Update.hasError() ? Update.getErrorString()
                                     : String("upload incomplete");
    Serial.println("Update failed: " + error);
    AsyncWebServerResponse *response =
        request->beginResponse(500, "text/plain", "Update failed: " + error);
    response->addHeader("Connection", "close");
    request->send(response);
    return;
  }
  AsyncWebServerResponse *response = request->beginResponse(
      200, "text/html",
      "<head><meta http-equiv='refresh' content='10;URL=/'/></head>"
      "<body>Update complete. Rebooting...</body>");
  response->addHeader("Connection", "close");
  request->send(response);
  rebootPending = true;
  rebootAt = millis() + 1000;
}

/** Call from loop(): reboots once the update response has been sent. */
void otaLoop() {
  if (rebootPending && (long)(millis() - rebootAt) >= 0) {
    Serial.println("Rebooting after update");
    Serial.flush();
    ESP.restart();
  }
}
