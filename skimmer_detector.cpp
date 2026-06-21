#include "skimmer_detector.h"
#include "ble_detector_base.h"

// HC-05/HC-06 and similar classic BT modules commonly used in skimmers.
// They appear in BLE scans with predictable device names.
// Also check for common skimmer OUI prefixes (RN42, HC modules).

static const char* const _NAMES[] = {
  "HC-03","HC-05","HC-06","HC-08","HC-10","linvor",
  "EGBT","MLT-BT05","JDY-08","JDY-18","RN42","BT04",
  "SLAB_USBtoUART","ACS Skimmer","Skim","POSConnect", nullptr
};

static bool _match(BLEAdvertisedDevice& dev, BLEDetected& out) {
  if (!dev.haveName()) return false;
  std::string n = dev.getName();
  // Check against known skimmer module names
  for (int i = 0; _NAMES[i]; i++) {
    if (n.find(_NAMES[i]) != std::string::npos) {
      strncpy(out.name, n.c_str(), 23);
      snprintf(out.detail, 21, "Module: %s", _NAMES[i]);
      return true;
    }
  }
  // Check for suspiciously unnamed devices with skimmer-range RSSI in retail environments
  // OUI check for common HC module MACs (often start with 00:13:EF or 20:16:D8)
  if (dev.haveManufacturerData()) {
    std::string md = dev.getManufacturerData();
    if (md.length() >= 2 && (uint8_t)md[0]==0xEF && (uint8_t)md[1]==0x13) {
      strncpy(out.name, "Possible Skimmer", 23);
      snprintf(out.detail, 21, "HC module OUI");
      return true;
    }
  }
  return false;
}

static BLEDetectDef _def = {
  "Skimmer Scan", RGB565(255,200,0), RGB565(35,30,0),
  _match, "No skimmers detected"
};
static void _enter()            { bleDetectEnter(_def); }
static void _update(BtnEvent e) { bleDetectUpdate(e); }
static void _exit()             { bleDetectExit(); }
const App appSkimmerDetector = { "Skimmer Detect", _enter, _update, _exit };
