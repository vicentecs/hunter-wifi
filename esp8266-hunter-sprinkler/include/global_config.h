#ifndef GLOBAL_CONFIG_H
#define GLOBAL_CONFIG_H

#define SERIAL_SPEED 9600
#ifndef REM_PIN
#define REM_PIN 16
#endif

#define SSID_AP    "WateringSystemAP"   // Wi-Fi setup portal
#define AP_SSID_PREFIX "Irrigacao-"     // ESP's own network when the home one is down
#define PWD_AP     "irrigacao"          // Default password of both (8+ chars); changeable in Ajustes
#define HOSTNAME "X-CORE"

#endif
