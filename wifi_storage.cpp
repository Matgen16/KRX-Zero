// ============================================================================
// wifi_storage.cpp — WiFi credential storage for AmebaD (volatile RAM)
// Note: Stored in RAM during runtime. Survives reboots only if RTC battery
//       keeps RAM powered, or implement flash persistence separately.
// ============================================================================
#include "wifi_storage.h"

#define WIFI_MAGIC 0xDEADBEEF


static WifiCreds _creds = {};
static bool _initialized = false;

void wifiStorageInit() {
  _initialized = true;
  _creds.magic = 0;  // Start as invalid
}

void wifiStorageSave(const char* ssid, const char* pass) {
  if (!ssid || !pass) return;

  memset(&_creds, 0, sizeof(_creds));
  strncpy(_creds.ssid, ssid, 32);
  strncpy(_creds.pass, pass, 64);
  _creds.magic = WIFI_MAGIC;
}

bool wifiStorageLoad(char* ssid, char* pass) {
  if (!ssid || !pass) return false;

  // Validate
  if (_creds.magic != WIFI_MAGIC) return false;
  if (_creds.ssid[0] == 0) return false;

  strncpy(ssid, _creds.ssid, 32);
  strncpy(pass, _creds.pass, 64);
  return true;
}

void wifiStorageClear() {
  memset(&_creds, 0, sizeof(_creds));
  _creds.magic = 0;
}
