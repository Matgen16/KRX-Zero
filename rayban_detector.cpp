#include "rayban_detector.h"
#include "ble_detector_base.h"

// Ray-Ban Meta glasses detection:
// - Device names: "Ray-Ban Meta", "Meta", "RayBan", "Stella" (internal codename)
// - Luxottica/Meta OUI prefixes in MAC
// - Meta View companion app service UUIDs
// - MAC randomization is common — flag when detected
// LIMITATION: Once glasses pair + connect to phone, they stop broadcasting
// and become invisible to passive BLE scanning.

// Known OUI prefixes for Meta/Luxottica BLE hardware (first 3 MAC bytes)
static const uint8_t _OUIS[][3] = {
  {0x7C,0x2F,0x80},  // Meta Quest/hardware
  {0x48,0x63,0x10},  // Luxottica/Meta glasses (observed)
  {0x54,0x33,0xCB},  // Meta BLE devices
};

// Meta View app service UUID (observed via BLE sniffing)
#define META_VIEW_UUID  0xFDC5

static bool _match(BLEAdvertisedDevice& dev, BLEDetected& out) {
  bool match = false;
  std::string name = dev.haveName() ? dev.getName() : "";

  // Name-based detection
  if (name.find("Ray-Ban") != std::string::npos ||
      name.find("RayBan")  != std::string::npos ||
      name.find("Stella")  != std::string::npos ||
      name.find("Meta Glasses") != std::string::npos) {
    strncpy(out.name, name.c_str(), 23); match = true;
  }

  // Service UUID check
  if (!match && dev.haveServiceUUID()) {
    for (int i = 0; i < (int)dev.getServiceUUIDCount(); i++) {
      if (dev.getServiceUUID(i).equals(BLEUUID((uint16_t)META_VIEW_UUID))) {
        strncpy(out.name, name.empty() ? "Meta Glasses" : name.c_str(), 23);
        match = true; break;
      }
    }
  }

  // OUI-based detection (public addresses only)
  if (!match && dev.getAddressType() == BLE_ADDR_TYPE_PUBLIC) {
    BLEAddress addr = dev.getAddress();
    // Ameba BLE: extract bytes from address string instead of getNative()
    // Format: "XX:XX:XX:XX:XX:XX"
    std::string addrStr = addr.toString();
    uint8_t b[6] = {0};
    if (sscanf(addrStr.c_str(), "%hhx:%hhx:%hhx:%hhx:%hhx:%hhx",
               &b[5], &b[4], &b[3], &b[2], &b[1], &b[0]) == 6) {
      for (auto& oui : _OUIS) {
        if (b[5]==oui[0] && b[4]==oui[1] && b[3]==oui[2]) {
          strncpy(out.name, name.empty() ? "Ray-Ban Meta?" : name.c_str(), 23);
          match = true; break;
        }
      }
    }
  }

  if (!match) return false;

  // Detail: connection status + MAC randomization warning
  bool rand = (dev.getAddressType() != BLE_ADDR_TYPE_PUBLIC);
  snprintf(out.detail, 21, "%s%s",
    dev.isConnectable() ? "Visible" : "Background",
    rand ? " ~RandMAC" : "");
  return true;
}

static BLEDetectDef _def = {
  "Ray-Ban Scan", RGB565(100,180,255), RGB565(0,15,35),
  _match, "No Ray-Ban Meta nearby"
};
static void _enter()            { bleDetectEnter(_def); }
static void _update(BtnEvent e) { bleDetectUpdate(e); }
static void _exit()             { bleDetectExit(); }
const App appRayBanDetector = { "RayBan Detect", _enter, _update, _exit };
