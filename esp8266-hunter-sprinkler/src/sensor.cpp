#include <sensor.h>
#include <settings.h>

#ifdef DHT_PIN
#include <DHTesp.h>
#include <mqtt.h>

static const unsigned long INTERVAL = 60000;  // ms between readings

static DHTesp dht;
static bool started = false;           // dht.setup() done (only once enabled)
static float lastTemp = NAN, lastHum = NAN;
static unsigned long lastReadAt = 0;  // millis() of the last good reading
static unsigned long lastTry = 0;
static bool published = true;          // last good reading already sent
static uint16_t failures = 0;          // consecutive failed readings

int sensorPin() { return DHT_PIN; }

static const char *modelName() {
  return dht.getModel() == DHTesp::DHT11 ? "DHT11" : "DHT22";
}

void sensorSetup() {}

static void readSensor() {
  TempAndHumidity v = dht.getTempAndHumidity();
  if (dht.getStatus() != DHTesp::ERROR_NONE || isnan(v.temperature) || isnan(v.humidity)) {
    failures++;
    Serial.printf("sensor: falha na leitura (%s)\n", dht.getStatusString());
    return;
  }
  failures = 0;
  lastTemp = v.temperature;
  lastHum = v.humidity;
  lastReadAt = millis();
  published = false;
}

void sensorLoop() {
  if (!sensorAvailable()) {
    return;
  }
  if (!started) {
    // Set up only when enabled: a unit without the sensor leaves D4 alone.
    dht.setup(DHT_PIN, DHTesp::AUTO_DETECT);
    started = true;
    lastTry = millis() - INTERVAL + 3000;  // first reading 3 s later
  }
  if (millis() - lastTry >= INTERVAL) {
    lastTry = millis();
    readSensor();
  }
  // Sent as soon as the broker is there, so a reading taken offline still goes.
  if (!published && client.connected()) {
    char msg[80];
    snprintf(msg, sizeof(msg), "{\"temp\":%.1f,\"hum\":%.1f,\"model\":\"%s\"}",
             lastTemp, lastHum, modelName());
    String topic = "hunter/" + device_hostname + "/sensor";
    published = client.publish(topic.c_str(), msg, true);
  }
}

void sensorToJson(JsonObject parent) {
  JsonObject s = parent.createNestedObject("sensor");
  s["available"] = sensorAvailable();
  s["pin"] = DHT_PIN;
  if (!started) {
    return;
  }
  s["model"] = modelName();
  s["failures"] = failures;
  if (lastReadAt) {
    s["temp"] = round(lastTemp * 10) / 10.0;
    s["hum"] = round(lastHum * 10) / 10.0;
    s["age"] = (millis() - lastReadAt) / 1000;  // seconds since the reading
  }
}

#else
int sensorPin() { return -1; }
void sensorSetup() {}
void sensorLoop() {}
void sensorToJson(JsonObject parent) {
  parent.createNestedObject("sensor")["available"] = false;
}
#endif

bool sensorAvailable() { return sensorPin() >= 0 && settings.dhtEnable == 1; }

void sensorSetEnabled(bool on) {
  settings.dhtEnable = on ? 1 : 0;
  settingsSave();
}
