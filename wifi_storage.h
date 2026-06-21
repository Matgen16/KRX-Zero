// ============================================================================
// wifi_storage.h — Persistent WiFi credential storage for AmebaD
// ============================================================================
#ifndef WIFI_STORAGE_H
#define WIFI_STORAGE_H

#include <Arduino.h>

// Storage structure (fits in one EEPROM sector)
struct WifiCreds {
  char ssid[33];
  char pass[65];
  uint32_t magic; // 0xDEADBEEF = valid
};

// Initialize storage system
void wifiStorageInit();

// Save credentials to flash
void wifiStorageSave(const char* ssid, const char* pass);

// Load credentials from flash
bool wifiStorageLoad(char* ssid, char* pass);

// Clear saved credentials
void wifiStorageClear();

#endif
