#pragma once
#include "app.h"

// ─────────────────────────────────────────────────────────────────────────────
// Realtek Ameba D SDK Core Types
// ─────────────────────────────────────────────────────────────────────────────
// Forward declare the class so it is recognized by the function pointer signature.
class BLEAdvertisedDevice;

// NOTE: All GAP constants (GAP_MSG_LE_SCAN_INFO, GAP_SCAN_MODE_ACTIVE, etc.) 
// are left out here because they are natively handled by the framework when 
// including "BLEDevice.h" inside your source .cpp files. 

// ─────────────────────────────────────────────────────────────────────────────
// BLE Detector Structures
// ─────────────────────────────────────────────────────────────────────────────
struct BLEDetected {
  char   name[24];
  char   detail[22];   // secondary line (type, company, etc.)
  char   mac[18];
  int8_t rssi;
  bool   macRandom;    // true if address type is random
};

// BLE detector callback signature 
typedef bool (*BLEDetectFn)(BLEAdvertisedDevice&, BLEDetected&);

struct BLEDetectDef {
  const char* title;
  uint16_t     color;       // accent for this detector
  uint16_t     bgColor;     // icon background
  BLEDetectFn  matchFn;     // Receives BLEAdvertisedDevice& references
  const char* emptyMsg;
};

// ─────────────────────────────────────────────────────────────────────────────
// Public API
// ─────────────────────────────────────────────────────────────────────────────
void bleDetectEnter(const BLEDetectDef& def);
void bleDetectUpdate(BtnEvent e);
void bleDetectExit();