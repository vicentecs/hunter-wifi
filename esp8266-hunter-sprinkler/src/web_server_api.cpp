/**
 * This file includes all the functions that are called by the webserver to
 * serve API paths. It makes it easier to control the actions to be performed to
 * the Hunter Irrigation System.
 *
 * First version: July 2020 - Eloi Codina Torras
 */
#include <Schedule.h>

#include <web_server.h>
#include <web_server_api.h>
#include <web_server_scheduled.h>

/**
 * Extract the latest parameter on the URL given the request and the base path.
 * It has to be done with this "hack" as REGEX doesnt't work properly on the
 * ESP8266 currently.
 *
 * Example:
 * AsyncWebServerRequest request </api/start/zone/3>
 * int id = getIdFromURL(request, "/api/start/zone/");
 * Serial.println(id);
 *  --> 3
 *
 * @param request request made by the client
 * @param root base path of the URL.
 */
int getIdFromURL(AsyncWebServerRequest *request, String root) {
  String string_id = request->url();
  string_id.replace(root, "");
  int id = string_id.toInt();
  return id;
}

/**
 * Checks the request before an action is scheduled: refuses requests sent by
 * other sites (403) and numbers outside [min, max] (400). Returns true if the
 * request may go on; otherwise the response has already been sent.
 */
static bool checkRequest(AsyncWebServerRequest *request, int value, int min,
                         int max, const char *what) {
  if (isCrossSite(request)) {
    request->send(403, "text/plain", "Cross-site request refused.");
    return false;
  }
  if (value < min || value > max) {
    request->send(400, "text/plain",
                  String("Invalid ") + what + ": use " + min + "-" + max + ".");
    return false;
  }
  return true;
}

/** Reads the optional 'result' webhook and sends the 200 answer. */
static String readWebhook(AsyncWebServerRequest *request) {
  return request->hasParam("result") ? request->getParam("result")->value()
                                     : String();
}

static void sendAccepted(AsyncWebServerRequest *request, const String &webhook) {
  String toReturn =
      webhook.length()
          ? "\"After the action, the result will be sent to the webhook url "
            "you have specified.\""
          : "\"As you have not specified a 'result' argument, the result of "
            "the operation can't be send to you.\"";
  request->send(200, "application/json",
                "{\"status\": \"Request received and processed correctly.\","
                "\"result\": " +
                    toReturn + "}");
}

/**
 * The core queues at most 32 scheduled functions and each REM command takes
 * ~0.65 s, so a burst of requests can fill the queue: answer 503 so the
 * client knows the command was not taken and can retry.
 */
static void sendBusy(AsyncWebServerRequest *request) {
  AsyncWebServerResponse *response =
      request->beginResponse(503, "text/plain", "Busy: try again shortly.");
  response->addHeader("Retry-After", "1");
  request->send(response);
}

/**
 * Function to be called when the client makes a request to
 * /api/start/zone
 * It checks that all the parameters have been passed and schedules a function
 * to be run at the next loop to start the zone with the HunterRoam library.
 *
 * @param request request made by the client
 */
void startZoneRequest(AsyncWebServerRequest *request) {
  if (!(request->hasParam("time"))) {
    request->send(400, "text/plain", "Please include parameter 'time'.");
    return;
  }
  int num = getIdFromURL(request, "/api/start/zone/");
  int time = request->getParam("time")->value().toInt();
  if (!checkRequest(request, num, 1, 48, "zone") ||
      !checkRequest(request, time, 1, 240, "time")) {
    return;
  }
  String result = readWebhook(request);
  if (!schedule_function([num, time, result]() { startZone(num, time, result); })) {
    sendBusy(request);
    return;
  }
  sendAccepted(request, result);
}

/**
 * Function to be called when the client makes a request to
 * /api/start/program
 * It checks that all the parameters have been passed and schedules a function
 * to be run at the next loop to start the program with the HunterRoam library.
 *
 * @param request request made by the client
 */
void startProgramRequest(AsyncWebServerRequest *request) {
  int num = getIdFromURL(request, "/api/start/program/");
  if (!checkRequest(request, num, 1, 4, "program")) {
    return;
  }
  String result = readWebhook(request);
  if (!schedule_function([num, result]() { startProgram(num, result); })) {
    sendBusy(request);
    return;
  }
  sendAccepted(request, result);
}

/**
 * Function to be called when the client makes a request to
 * /api/stop/zone
 * It checks that all the parameters have been passed and schedules a function
 * to be run at the next loop to stop the zone with the HunterRoam library.
 *
 * @param request request made by the client
 */
void stopZoneRequest(AsyncWebServerRequest *request) {
  int num = getIdFromURL(request, "/api/stop/zone/");
  if (!checkRequest(request, num, 1, 48, "zone")) {
    return;
  }
  String result = readWebhook(request);
  if (!schedule_function([num, result]() { stopZone(num, result); })) {
    sendBusy(request);
    return;
  }
  sendAccepted(request, result);
}
