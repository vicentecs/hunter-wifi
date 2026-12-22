#include <device.h>

String deviceSerial() {
  char id[5];
  snprintf(id, sizeof(id), "%04X", (unsigned)(ESP.getChipId() & 0xFFFF));
  return String(id);
}

String deviceHostname() {
  String name = "hunter-" + deviceSerial();
  name.toLowerCase();
  return name;
}
