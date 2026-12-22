#include <ws_client.h>

static const char B64[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

/** Base64 of 16 random bytes: the Sec-WebSocket-Key (24 characters). */
static String randomKey() {
  uint8_t raw[18];  // 16 random + 2 zero bytes so every group has 3
  for (int i = 0; i < 16; i++) {
    raw[i] = (uint8_t)RANDOM_REG32;
  }
  raw[16] = raw[17] = 0;
  String out;
  for (int i = 0; i < 18; i += 3) {
    uint32_t v = (raw[i] << 16) | (raw[i + 1] << 8) | raw[i + 2];
    out += B64[(v >> 18) & 63];
    out += B64[(v >> 12) & 63];
    out += B64[(v >> 6) & 63];
    out += B64[v & 63];
  }
  // 16 bytes encode to 22 characters plus "==".
  return out.substring(0, 22) + "==";
}

int WsClient::connect(IPAddress ip, uint16_t port) {
  return connect(ip.toString().c_str(), port);
}

int WsClient::connect(const char *host, uint16_t port) {
  stop();
#ifdef MQTT_WSS
  if (_tcp == &_secure) {
    // Cloudflare does not negotiate smaller TLS records: 16 KB to receive.
    _secure.setInsecure();
    _secure.setBufferSizes(16384, 512);
  }
#endif
  if (!_tcp->connect(host, port)) {
    return 0;
  }
  _tcp->setNoDelay(true);
  if (!handshake(host)) {
    _tcp->stop();
    return 0;
  }
  _open = true;
  return 1;
}

bool WsClient::handshake(const char *host) {
  _tcp->print(String("GET ") + _path + " HTTP/1.1\r\n" +
             "Host: " + host + "\r\n" +
             "Upgrade: websocket\r\n"
             "Connection: Upgrade\r\n"
             "Sec-WebSocket-Key: " + randomKey() + "\r\n"
             "Sec-WebSocket-Version: 13\r\n"
             "Sec-WebSocket-Protocol: mqtt\r\n\r\n");
  // Status line must be 101; then skip headers up to the blank line.
  String line = _tcp->readStringUntil('\n');
  if (line.indexOf(" 101") < 0) {
    Serial.print(F("ws: handshake recusado: "));
    Serial.println(line);
    return false;
  }
  unsigned long start = millis();
  while (millis() - start < _timeout * 2) {
    line = _tcp->readStringUntil('\n');
    if (line.length() <= 1) {  // "\r" alone: end of headers
      return true;
    }
  }
  return false;
}

bool WsClient::readExact(uint8_t *buf, size_t n) {
  return _tcp->readBytes(buf, n) == n;
}

/** Reads frame headers until a data frame with payload starts. Handles ping
 * (answers pong), pong, close and skips text frames. False if nothing to do. */
bool WsClient::nextFrame() {
  while (_open && _remaining == 0 && _tcp->available() >= 2) {
    uint8_t h[2];
    if (!readExact(h, 2)) {
      stop();
      return false;
    }
    uint8_t opcode = h[0] & 0x0F;
    uint64_t len = h[1] & 0x7F;
    if (len == 126) {
      uint8_t e[2];
      if (!readExact(e, 2)) { stop(); return false; }
      len = (e[0] << 8) | e[1];
    } else if (len == 127) {
      uint8_t e[8];
      if (!readExact(e, 8)) { stop(); return false; }
      len = 0;
      for (int i = 0; i < 8; i++) len = (len << 8) | e[i];
    }
    if (h[1] & 0x80) {  // servers must not mask; skip the key if they do
      uint8_t k[4];
      if (!readExact(k, 4)) { stop(); return false; }
    }
    if (opcode == 0x0 || opcode == 0x2) {  // continuation / binary: MQTT bytes
      _remaining = len;
    } else if (opcode == 0x9) {  // ping: answer with the same payload
      uint8_t p[125];
      size_t n = len > sizeof(p) ? sizeof(p) : len;
      if (!readExact(p, n)) { stop(); return false; }
      sendFrame(0xA, p, n);
    } else if (opcode == 0x8) {  // close
      stop();
      return false;
    } else {  // text, pong, others: skip the payload
      while (len--) {
        uint8_t b;
        if (!readExact(&b, 1)) { stop(); return false; }
      }
    }
  }
  return _remaining > 0;
}

void WsClient::sendFrame(uint8_t opcode, const uint8_t *buf, size_t size) {
  uint8_t head[14];
  size_t n = 0;
  head[n++] = 0x80 | opcode;  // FIN + opcode
  if (size < 126) {
    head[n++] = 0x80 | size;  // client frames are always masked
  } else {
    head[n++] = 0x80 | 126;
    head[n++] = size >> 8;
    head[n++] = size & 0xFF;
  }
  uint8_t mask[4];
  for (int i = 0; i < 4; i++) {
    mask[i] = (uint8_t)RANDOM_REG32;
    head[n++] = mask[i];
  }
  _tcp->write(head, n);
  uint8_t chunk[64];
  for (size_t off = 0; off < size; off += sizeof(chunk)) {
    size_t m = size - off < sizeof(chunk) ? size - off : sizeof(chunk);
    for (size_t i = 0; i < m; i++) {
      chunk[i] = buf[off + i] ^ mask[(off + i) & 3];
    }
    _tcp->write(chunk, m);
  }
}

size_t WsClient::write(const uint8_t *buf, size_t size) {
  if (!connected() || size > 0xFFFF) {
    return 0;
  }
  sendFrame(0x2, buf, size);
  return size;
}

int WsClient::available() {
  if (!_open) {
    return 0;
  }
  if (_remaining == 0 && !nextFrame()) {
    return 0;
  }
  int a = _tcp->available();
  return a < (int)_remaining ? a : (int)_remaining;
}

int WsClient::read() {
  if (available() <= 0) {
    return -1;
  }
  int b = _tcp->read();
  if (b >= 0) {
    _remaining--;
  }
  return b;
}

int WsClient::read(uint8_t *buf, size_t size) {
  int a = available();
  if (a <= 0) {
    return -1;
  }
  size_t n = size < (size_t)a ? size : (size_t)a;
  int r = _tcp->read(buf, n);
  if (r > 0) {
    _remaining -= r;
  }
  return r;
}

int WsClient::peek() {
  return available() > 0 ? _tcp->peek() : -1;
}

void WsClient::stop() {
  if (_open && _tcp->connected()) {
    uint8_t code[2] = {0x03, 0xE8};  // 1000: normal closure
    sendFrame(0x8, code, 2);
  }
  _open = false;
  _remaining = 0;
  _tcp->stop();
}

uint8_t WsClient::connected() {
  return _open && _tcp->connected();
}
