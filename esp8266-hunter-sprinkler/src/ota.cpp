#include "LittleFS.h"
#include <Updater.h>
#include <flash_hal.h>

#include <ota.h>
#include <web_server.h>
#define U_PART U_FS

static bool rebootPending = false;
static unsigned long rebootAt = 0;
static int lastPercent = -1;
static bool updateOk = false;
// The upload that owns Updater; chunks of any other request are ignored, so
// two uploads at once cannot interleave their bytes in one image.
static AsyncWebServerRequest *owner = nullptr;
static String refusal;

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
    if (owner != nullptr && owner != request) {
      return;  // another upload is in progress: handleUpdateDone answers 409
    }
    if (isCrossSite(request)) {
      return;  // handleUpdateDone answers 403
    }
    // An earlier upload that was cut short leaves Updater "running" and
    // makes begin() refuse; drop it first.
    if (Update.isRunning()) {
      Update.end(false);
    }
    owner = request;
    request->onDisconnect([request]() {
      if (owner == request) {
        owner = nullptr;
        if (Update.isRunning()) {
          Update.end(false);
        }
      }
    });
    refusal = String();
    lastPercent = -1;
    updateOk = false;
    // A file name containing "spiffs" or "littlefs" updates the filesystem.
    int cmd = (filename.indexOf("spiffs") > -1 || filename.indexOf("littlefs") > -1)
                  ? U_PART
                  : U_FLASH;
    if (cmd == U_PART && len > 0 && data[0] == 0xE9) {
      // 0xE9 is the magic byte of a firmware image, not of a filesystem.
      refusal = "this is a firmware file, not the page files";
      Serial.println("Update refused: " + refusal);
      return;
    }
    // The request length includes the multipart wrapping, so it is an upper
    // bound of the file size. For the filesystem that bound can overflow the
    // partition, so ask for the whole partition instead; end(true) trims the
    // size to what was really written.
    size_t size = (cmd == U_PART) ? (size_t)(FS_end - FS_start)
                                  : request->contentLength();
    Serial.printf("Update %s, up to %u bytes\n",
                  cmd == U_PART ? "filesystem" : "firmware", size);
    Update.runAsync(true);
    if (!Update.begin(size, cmd)) {
      Update.printError(Serial);
    }
  }

  if (owner != request) {
    return;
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

static void sendClose(AsyncWebServerRequest *request, int code,
                      const String &type, const String &body) {
  AsyncWebServerResponse *response = request->beginResponse(code, type, body);
  response->addHeader("Connection", "close");
  request->send(response);
}

/**
 * Called after the whole upload arrived: reports the result and, on success,
 * schedules the reboot so the response can reach the client first.
 */
void handleUpdateDone(AsyncWebServerRequest *request) {
  if (isCrossSite(request)) {
    sendClose(request, 403, "text/plain", "Cross-site request refused.");
    return;
  }
  if (owner != request) {
    if (owner == nullptr) {
      sendClose(request, 400, "text/plain", "No file received.");
    } else {
      sendClose(request, 409, "text/plain", "Another update is in progress.");
    }
    return;
  }
  owner = nullptr;
  if (!updateOk) {
    if (Update.isRunning()) {
      Update.end(false);
    }
    String error = refusal.length()  ? refusal
                   : Update.hasError() ? Update.getErrorString()
                                       : String("upload incomplete");
    Serial.println("Update failed: " + error);
    sendClose(request, 500, "text/plain", "Update failed: " + error);
    return;
  }
  sendClose(request, 200, "text/html",
            "<head><meta http-equiv='refresh' content='10;URL=/'/></head>"
            "<body>Update complete. Rebooting...</body>");
  requestReboot();
}

/** Reboots from loop() in 1 s, so a response sent now reaches the client. */
void requestReboot() {
  rebootPending = true;
  rebootAt = millis() + 1000;
}

/** Call from loop(): reboots once the update response has been sent. */
void otaLoop() {
  if (rebootPending && (long)(millis() - rebootAt) >= 0) {
    Serial.println("Rebooting");
    Serial.flush();
    ESP.restart();
  }
}
