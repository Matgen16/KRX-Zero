// ============================================================================
// airtag_detector.cpp — AirTag sub-plugin (AMEBA D FIXED)
// ============================================================================

// 1. App Headers First
#include "airtag_detector.h"
#include "ble_detector_base.h"
#include "display.h"
#include "app.h"

// 2. Clear Realtek SDK Macro Pollution BEFORE including C++ Standard Libraries
#ifdef rand
#undef rand
#endif

// 3. C++ Standard Library Headers
#include <algorithm>
#include <cstring>
using std::min;
using std::max;

// 4. Hardware/Framework headers LAST (Critical for type visibility)
#include "BLEDevice.h"
#include "BLEUUID.h"
#include "BLEScan.h"  // Must come after BLEDevice.h

// Apple company ID = 0x004C (little-endian in mfr data: 0x4C 0x00)
// AirTag FindMy service UUID = 0xFD6F
// AirTag mfr data type byte = 0x12 (status) after company ID

static bool _match(BLEAdvertisedDevice& dev, BLEDetected& out) {
  bool hasFindMy = false;
  
  // 1. Check FindMy service UUID using Ameba API
  if (dev.hasServiceUUID()) {
    // FIXED: Realtek BLEUUID constructor expects a string expression
    BLEUUID findMyUuid("FD6F");
    
    // Scan through available service UUIDs
    for (int i = 0; i < dev.getServiceUUIDCount(); i++) {
      // FIXED: Use .equals() method for framework object matching
      if (dev.getServiceUUID(i).equals(findMyUuid)) { 
        hasFindMy = true; 
        break; 
      }
    }
  }

  // 2. Check Apple manufacturer data with AirTag type byte (0x12)
  bool hasAppleMfr = false;
  uint8_t* mfrData = nullptr;
  uint8_t mfrDataLen = 0;

  if (dev.hasManufacturerData()) {
    // Ameba returns a std::string from getManufacturerData() natively
    std::string rawData = dev.getManufacturerData();
    mfrDataLen = rawData.length();
    mfrData = (uint8_t*)rawData.c_str();
    
    if (mfrData != nullptr && mfrDataLen >= 4) {
      if (mfrData[0] == 0x4C && mfrData[1] == 0x00 && mfrData[2] == 0x12) {
        hasAppleMfr = true;
      }
    }
  }

  if (!hasFindMy && !hasAppleMfr) return false;

  // 3. Populate output structure
  strncpy(out.name, "AirTag", sizeof(out.name) - 1);
  out.name[sizeof(out.name) - 1] = '\0';
  
  // Status byte gives lost mode info
  if (mfrData != nullptr && mfrDataLen >= 3) {
    uint8_t status = mfrData[2];
    snprintf(out.detail, sizeof(out.detail), "%s", (status & 0x80) ? "Lost Mode ON" : "Tracking");
  } else {
    strncpy(out.detail, "Tracking", sizeof(out.detail) - 1);
  }
  out.detail[sizeof(out.detail) - 1] = '\0';

  return true;
}

static BLEDetectDef _def = {
  "AirTag Scan", 
  RGB565(255,60,60), 
  RGB565(40,5,5),
  _match,  // FIXED: Wired up the match function directly
  "No AirTags detected"
};

static void _enter()            { bleDetectEnter(_def); }
static void _update(BtnEvent e) { bleDetectUpdate(e); }
static void _exit()             { bleDetectExit(); }

const App appAirTagDetector = { "AirTag Detect", _enter, _update, _exit };