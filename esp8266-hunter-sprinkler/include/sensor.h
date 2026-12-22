#ifndef SENSOR_H
#define SENSOR_H

#include <ArduinoJson.h>

/**
 * Temperature and humidity sensor (DHT11 or DHT22, detected by itself) on the
 * pin the build sets (-DDHT_PIN; d1_mini: GPIO2 = D4; the ESP-01 has no free
 * pin). Whether this unit has one is a setting (Ajustes), so one firmware
 * serves units with and without it. Read every minute and published retained
 * on hunter/<serial>/sensor as {"temp":24.5,"hum":61.2,"model":"DHT11"}
 * (the panel reads this topic).
 */
// GPIO the build sets for the sensor, or -1.
int sensorPin();
// True when this unit has a sensor (pin in the build and enabled in Ajustes).
bool sensorAvailable();
void sensorSetEnabled(bool on);
void sensorSetup();
void sensorLoop();
/** Adds "sensor" to a JSON object: {available, model, pin, failures, temp,
 * hum, age (s)}; readings only after the first good one. */
void sensorToJson(JsonObject parent);

#endif
