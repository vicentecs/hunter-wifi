/**
 * Wi-Fi: join the saved network; without it, open the ESP's own access point
 * (with password) so the zones can still be controlled; on request, open the
 * setup portal to choose another network.
 *
 * First version: July 2020 - Eloi Codina Torras
 */

#include <DNSServer.h>

#include <device.h>
#include <global_config.h>
#include <settings.h>
#include <web_server.h>
#include <wifi.h>

// The ESP's own network uses its own subnet: the default 192.168.4.x of the
// ESP access point is also a common home LAN range, and with both up at once
// (AP + station) the two would clash.
static const IPAddress AP_IP(10, 10, 10, 1);
static const IPAddress AP_MASK(255, 255, 255, 0);

static const unsigned long STA_CONNECT_MS = 30000;  // wait at boot
static const unsigned long STA_LOST_MS = 60000;     // before opening the AP
static const unsigned long STA_STABLE_MS = 30000;   // before closing the AP
static const unsigned long STA_RETRY_MS = 120000;   // home network retry
static const unsigned long PORTAL_TIMEOUT_S = 300;

static bool apActive = false;
static unsigned wifiDrops = 0;

unsigned wifiDropCount() { return wifiDrops; }

String apSsid() { return String(AP_SSID_PREFIX) + deviceSerial(); }

bool wifiApActive() { return apActive; }

String wifiApIp() { return AP_IP.toString(); }

/**
 * Opens the setup portal (SSID_AP) until a network is saved or the timeout
 * runs out. It takes over the web server, so the caller restarts afterwards.
 */
static void runSetupPortal() {
  DNSServer dns;
  AsyncWiFiManager wifiManager(&server, &dns);
  wifiManager.setConfigPortalTimeout(PORTAL_TIMEOUT_S);
  // Same subnet as the ESP's own network, away from common home ranges.
  wifiManager.setAPStaticIPConfig(AP_IP, AP_IP, AP_MASK);
  // The library's debug output would print the portal password on serial.
  wifiManager.setDebugOutput(false);
  // Stay in the portal: do not drop back to the old network while the user is
  // choosing a new one. With this off, the library never joins the network
  // the user saves either, so it leaves the portal on save (break after
  // config) and the network is joined below.
  wifiManager.setTryConnectDuringConfigPortal(false);
  wifiManager.setBreakAfterConfig(true);
  Serial.printf("Setup portal %s open for %lu s\n", SSID_AP, PORTAL_TIMEOUT_S);
  wifiManager.startConfigPortal(SSID_AP, settings.apPass);
  String ssid = wifiManager.getConfiguredSTASSID();
  if (ssid.length() == 0) {
    return;  // timed out with nothing chosen
  }
  // Saved by the SDK (persistent) even if the password turns out wrong: the
  // next boot then opens the ESP's own network, and "Reiniciar para
  // configurar o Wi-Fi" brings the portal back.
  Serial.printf("Joining %s\n", ssid.c_str());
  WiFi.mode(WIFI_STA);
  WiFi.persistent(true);
  WiFi.begin(ssid.c_str(), wifiManager.getConfiguredSTAPassword().c_str());
  unsigned long start = millis();
  while (WiFi.status() != WL_CONNECTED && millis() - start < STA_CONNECT_MS) {
    delay(250);
  }
  if (WiFi.status() != WL_CONNECTED) {
    Serial.printf("Could not join %s (wrong password?)\n", ssid.c_str());
    ESP.restart();
  }
}

static void startAccessPoint() {
  WiFi.mode(WIFI_AP_STA);
  WiFi.softAPConfig(AP_IP, AP_IP, AP_MASK);
  WiFi.softAP(apSsid().c_str(), settings.apPass);
  // A station that keeps searching hops channels and drops the AP's clients:
  // retry the home network on a timer instead (wifiLoop).
  WiFi.setAutoReconnect(false);
  apActive = true;
  Serial.printf("Access point %s open at %s\n", apSsid().c_str(),
                AP_IP.toString().c_str());
}

static void stopAccessPoint() {
  WiFi.softAPdisconnect(true);
  WiFi.mode(WIFI_STA);
  WiFi.setAutoReconnect(true);
  apActive = false;
  Serial.println("Home network back: access point closed");
}

/** Erases the saved home network: the SDK keeps it outside LittleFS and
 * EEPROM, so a flash of firmware or page does not touch it. */
void wifiForgetNetwork() {
  WiFi.disconnect(true);
}

/** Applies a new access point password at once if the AP is open. */
void wifiApplyApPassword() {
  if (apActive) {
    WiFi.softAP(apSsid().c_str(), settings.apPass);
  }
}

void setup_wifi() {
  WiFi.persistent(true);
  WiFi.hostname(deviceHostname());

  bool portalAsked = settings.portalOnBoot;
  if (portalAsked) {
    // Clear first, so a crash inside the portal cannot loop back into it.
    settings.portalOnBoot = false;
    settingsSave();
  }
  if (portalAsked || WiFi.SSID().length() == 0) {
    runSetupPortal();
    if (WiFi.status() == WL_CONNECTED) {
      Serial.println("Network saved, restarting");
      ESP.restart();
    }
    if (portalAsked) {
      // Nothing chosen: restart with the network saved before.
      ESP.restart();
    }
    // No network saved at all: open the ESP's own network below.
  } else {
    WiFi.mode(WIFI_STA);
    WiFi.begin();
    unsigned long start = millis();
    while (WiFi.status() != WL_CONNECTED && millis() - start < STA_CONNECT_MS) {
      delay(250);
    }
    if (WiFi.status() == WL_CONNECTED) {
      Serial.printf("Connected to %s\n", WiFi.SSID().c_str());
      return;
    }
    Serial.printf("Could not join %s\n", WiFi.SSID().c_str());
  }
  startAccessPoint();
}

/** Call from loop(): opens or closes the access point as the home network
 * comes and goes, and retries it while the AP is open. */
void wifiLoop() {
  static unsigned long staChangedAt = 0;
  static bool staWasUp = false;
  static unsigned long lastRetry = 0;

  bool staUp = WiFi.status() == WL_CONNECTED;
  if (staUp != staWasUp) {
    if (staWasUp) {
      wifiDrops++;
    }
    staWasUp = staUp;
    staChangedAt = millis();
  }
  unsigned long since = millis() - staChangedAt;

  if (apActive) {
    if (staUp && since >= STA_STABLE_MS) {
      stopAccessPoint();
    } else if (!staUp && WiFi.SSID().length() > 0 &&
               millis() - lastRetry >= STA_RETRY_MS) {
      lastRetry = millis();
      Serial.printf("Retrying %s\n", WiFi.SSID().c_str());
      WiFi.begin();
    }
  } else if (!staUp && since >= STA_LOST_MS) {
    startAccessPoint();
    lastRetry = millis();
  }
}
