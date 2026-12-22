#ifndef WS_CLIENT_H
#define WS_CLIENT_H

#include <Client.h>
#include <ESP8266WiFi.h>
#ifdef MQTT_WSS
#include <WiFiClientSecure.h>
#endif

/**
 * Minimal WebSocket client (RFC 6455) that looks like a plain Client,
 * so PubSubClient can speak MQTT over ws:// (e.g. through a Cloudflare Tunnel
 * on port 80, or wss:// with TLS on 443). Binary frames only; answers pings;
 * one frame per write(). TLS does not check the certificate (setInsecure):
 * the link is encrypted, but the server is not authenticated.
 * Sub-protocol "mqtt", which Mosquitto requires.
 */
class WsClient : public Client {
public:
  void setPath(const char *path) { _path = path; }
#ifdef MQTT_WSS
  void setTimeout(unsigned long ms) { _plain.setTimeout(ms); _secure.setTimeout(ms); _timeout = ms; }
  void setSecure(bool on) { _tcp = on ? (WiFiClient *)&_secure : &_plain; }
#else
  // wss:// needs -DMQTT_WSS (BearSSL: ~100 KB, too big for web OTA on the ESP-01).
  void setTimeout(unsigned long ms) { _plain.setTimeout(ms); _timeout = ms; }
  void setSecure(bool) {}
#endif

  int connect(IPAddress ip, uint16_t port) override;
  int connect(const char *host, uint16_t port) override;
  size_t write(uint8_t b) override { return write(&b, 1); }
  size_t write(const uint8_t *buf, size_t size) override;
  int available() override;
  int read() override;
  int read(uint8_t *buf, size_t size) override;
  int peek() override;
  void flush() override { _tcp->flush(); }
  void stop() override;
  uint8_t connected() override;
  operator bool() override { return connected(); }

private:
  bool handshake(const char *host);
  bool nextFrame();
  bool readExact(uint8_t *buf, size_t n);
  void sendFrame(uint8_t opcode, const uint8_t *buf, size_t size);

  WiFiClient _plain;
#ifdef MQTT_WSS
  BearSSL::WiFiClientSecure _secure;
#endif
  WiFiClient *_tcp = &_plain;
  String _path = "/";
  unsigned long _timeout = 1000;
  size_t _remaining = 0;  // payload bytes left in the current data frame
  bool _open = false;
};

#endif
