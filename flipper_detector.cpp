// 1. C++ Standard Library headers MUST go first to avoid macro bugs
#include <algorithm>
#include <cstring>

// 2. Local framework headers
#include "flipper_detector.h"
#include "ble_detector_base.h"
#include "display.h"

// 3. Hardware framework headers last (Provides full definition of BLEAdvertisedDevice)
#include "BLEDevice.h"  

using std::min;
using std::max;

// Flipper Zero advertises with name "Flipper Xxxx" when visible/pairing.
// It also uses a known BLE service UUID: 0x3080 (unofficial/observed)
// and manufacturer data with company prefix 0x08D4 (Flipper Devices Inc.)

static bool _match(BLEAdvertisedDevice& dev, BLEDetected& out) {
  bool match = false;
  
  // 1. Name check using Ameba API
  if (dev.hasName()) {
    const char* devName = dev.getName();
    if (devName != nullptr) {
      if (strstr(devName, "Flipper") != nullptr || strstr(devName, "xFlipper") != nullptr) {
        strncpy(out.name, devName, 23);
        out.name[23] = '\0'; // Ensure null-termination
        match = true;
      }
    }
  }
  
  // 2. Manufacturer data check (Flipper Devices ID: 0x08D4 -> Little Endian: 0xD4, 0x08)
  if (!match && dev.hasManufacturerData()) {
    uint8_t mfrDataLen = 0;
    uint8_t* mfrData = (uint8_t*)dev.getManufacturerData(&mfrDataLen);
    
    if (mfrData != nullptr && mfrDataLen >= 2) {
      if (mfrData[0] == 0xD4 && mfrData[1] == 0x08) {
        strncpy(out.name, "Flipper Zero", 23);
        match = true;
      }
    }
  }
  
  if (!match) return false;
  
  // 3. Connection property status check
  snprintf(out.detail, 21, "%s", dev.isConnectable() ? "Pairing mode" : "Background");
  
  return true;
}

static BLEDetectDef _def = {
  "Flipper Scan", RGB565(255,140,0), RGB565(35,20,0),
  _match,  // FIXED: Properly passing our _match function reference 
  "No Flippers nearby"
};
static void _enter()            { bleDetectEnter(_def); }
static void _update(BtnEvent e) { bleDetectUpdate(e); }
static void _exit()             { bleDetectExit(); }
const App appFlipperDetector = { "Flipper Detect", _enter, _update, _exit };