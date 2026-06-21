// ============================================================================
// drone_detector.cpp — FAA RemoteID drone detector (ASTM F3411 over BLE) [BW16]
// ============================================================================
#include <algorithm>
using std::min;
using std::max;

#include "drone_detector.h"
#include "app.h"
#include "display.h"
#include "sound.h"
#include "ui_design.h"
#include "toast.h"
#include "BLEDevice.h"    // Realtek Ameba BLE framework
#include <cstring>

// Using declarations for std functions


// RemoteID BLE service UUID: 0xFFFA (ASTM F3411)
#define RID_UUID  0xFFFA

#define MAX_DRONES 16
#define ROWS_VIS    5

struct DroneInfo {
  char   uasId[21];    // drone serial / ID string
  char   opId[21];     // operator ID
  float  lat, lon;     // location
  float  altGeo;       // geodetic altitude (m)
  float  speedH;       // horizontal speed (m/s)
  int8_t rssi;
  char   mac[18];
  bool   hasLoc;
  uint32_t lastSeen;
};

static DroneInfo _drones[MAX_DRONES];
static uint8_t   _count = 0;
static uint8_t   _sel = 0, _scrollTop = 0;
static bool      _scanning = false;
static uint32_t  _scanStartTime = 0;

// ── RemoteID parser ───────────────────────────────────────────────────────────
static void _parseRID(DroneInfo& d, const uint8_t* data, size_t len) {
  if (len < 2) return;
  uint8_t msgType = (data[0] >> 4) & 0x0F;
  switch (msgType) {
    case 0x0: // Basic ID
      if (len >= 22) {
        uint8_t idType = data[1] & 0x07;
        memcpy(d.uasId, &data[2], min((size_t)20, len-2));
        d.uasId[20] = 0;
        (void)idType;
      }
      break;
    case 0x1: // Location
      if (len >= 22) {
        int32_t rawLat = (int32_t)((uint32_t)data[4]<<24|(uint32_t)data[5]<<16|(uint32_t)data[6]<<8|data[7]);
        int32_t rawLon = (int32_t)((uint32_t)data[8]<<24|(uint32_t)data[9]<<16|(uint32_t)data[10]<<8|data[11]);
        d.lat = rawLat * 1e-7f;
        d.lon = rawLon * 1e-7f;
        int16_t rawAlt = (int16_t)((uint16_t)data[12]<<8|data[13]);
        d.altGeo = (rawAlt - 1000) * 0.5f;
        uint16_t rawSpeed = (uint16_t)data[6];
        d.speedH = rawSpeed * 0.25f;
        d.hasLoc = true;
      }
      break;
    case 0x4: // Operator ID
      if (len >= 22) {
        memcpy(d.opId, &data[2], min((size_t)20, len-2));
        d.opId[20] = 0;
      }
      break;
    case 0xF: // Message pack — recurse over inner messages
      if (len >= 3) {
        uint8_t msgCount = data[1];
        uint8_t msgSize  = data[2];
        uint8_t offset   = 3;
        for (uint8_t i = 0; i < msgCount && offset + msgSize <= len; i++) {
          _parseRID(d, &data[offset], msgSize);
          offset += msgSize;
        }
      }
      break;
  }
}

// ── BLE scan callback (Ameba Standard Callback Class) ────────────────────────
static BLEScan* _scan = nullptr;

class DroneScanCallback : public BLEAdvertisedDeviceCallbacks {
  void onResult(BLEAdvertisedDevice& dev) override {
    // 1. Check for RemoteID service UUID (0xFFFA)
    bool hasRID = false;
    if (dev.hasServiceUUID()) {
      BLEUUID ridUuid("FFFA");
      for (int i = 0; i < dev.getServiceUUIDCount(); i++) {
        if (dev.getServiceUUID(i).equals(ridUuid)) { 
          hasRID = true; 
          break; 
        }
      }
    }
    if (!hasRID) return;

    // 2. Safely parse and format MAC Address
    char mac[18];
    strncpy(mac, dev.getAddress().toString().c_str(), 17);
    mac[17] = '\0';

    // Find or create entry
    DroneInfo* d = nullptr;
    for (uint8_t i = 0; i < _count; i++) {
      if (strcmp(_drones[i].mac, mac) == 0) {
      d = &_drones[i];
      break;
    }
  }
  
  if (!d) {
    if (_count >= MAX_DRONES) return;
    d = &_drones[_count++];
    memset(d, 0, sizeof(DroneInfo));
    strncpy(d->mac, mac, 17);
    strncpy(d->uasId, "Unknown", 20);
  }
  
  d->rssi     = (int8_t)dev.getRSSI();
  d->lastSeen = millis();

  // 3. Parse RemoteID service data via Ameba API methods
  uint8_t serviceDataLen = 0;
  uint8_t* sd = (uint8_t*)dev.getServiceData(&serviceDataLen);
  if (sd != nullptr && serviceDataLen > 0) {
    _parseRID(*d, sd, serviceDataLen);
  }
  }
};

static DroneScanCallback _scanCallback;

// ── Draw ──────────────────────────────────────────────────────────────────────
static void _drawHeader();  // Forward declaration

static void _drawRow(uint8_t idx, bool sel) {
  uint16_t y = CONTENT_Y + (idx-_scrollTop)*ROW_H;
  drawRowBg(y, sel);
  DroneInfo& d = _drones[idx];

  // Drone icon
  uint16_t col = RGB565(80,220,80);
  display.fillRoundRect(ICON_PAD, y+(ROW_H-ICON_SIZE)/2, ICON_SIZE, ICON_SIZE, 5, RGB565(0,25,0));
  display.setTextSize(1); display.setTextColor(col);
  
  // Draw simple drone shape with lines
  uint16_t cx=ICON_PAD+12, cy=y+(ROW_H-ICON_SIZE)/2+12;
  display.drawLine(cx-8,cy-8,cx+8,cy+8,col);
  display.drawLine(cx+8,cy-8,cx-8,cy+8,col);
  display.fillCircle(cx,cy,3,col);

  display.setTextSize(1);
  display.setTextColor(sel ? gAccentColor : TEXT_PRIMARY);
  display.setCursor(LABEL_X, y+7);
  display.print(d.uasId[0] ? d.uasId : "Unknown Drone");

  display.setTextColor(TEXT_MUTED);
  display.setCursor(LABEL_X, y+19);
  if (d.hasLoc) {
    char locbuf[22]; snprintf(locbuf,sizeof(locbuf),"%.4f,%.4f %.0fm",d.lat,d.lon,d.altGeo);
    display.print(locbuf);
  } else {
    display.print(d.mac);
  }

  char rb[10]; snprintf(rb,sizeof(rb),"%ddBm",d.rssi);
  display.setTextColor(TEXT_SECONDARY); display.setCursor(VALUE_X+20,y+7); display.print(rb);
  if (d.speedH > 0) {
    char sb[12]; snprintf(sb,sizeof(sb),"%.1fm/s",d.speedH);
    display.setTextColor(TEXT_MUTED); display.setCursor(VALUE_X+20,y+19); display.print(sb);
  }
}

static void _drawAll() {
  tftFillRect(0,STATUS_BAR_H,SCREEN_WIDTH,SCREEN_HEIGHT-STATUS_BAR_H,COLOR_BLACK);
  tftFillRect(0,STATUS_BAR_H,SCREEN_WIDTH,HEADER_H,RGB565(0,20,0));
  display.setTextSize(2); display.setTextColor(RGB565(80,220,80));
  display.setCursor(20,STATUS_BAR_H+7); display.print("DRONE SCAN");
  tftFillRect(0,STATUS_BAR_H+HEADER_H-2,SCREEN_WIDTH,2,RGB565(80,220,80));
  display.setTextSize(1);
  if (_scanning) { display.setTextColor(RGB565(80,220,80)); display.setCursor(SCREEN_WIDTH-52,STATUS_BAR_H+10); display.print("SCANNING"); }
  else { display.setTextColor(TEXT_MUTED); char b[10]; snprintf(b,sizeof(b),"%d found",_count); display.setCursor(SCREEN_WIDTH-42,STATUS_BAR_H+10); display.print(b); }

  if (_count==0) {
    display.setTextColor(TEXT_SECONDARY); display.setTextSize(1);
    display.setCursor(20,CONTENT_Y+20); display.print(_scanning?"Scanning for RemoteID...":"No drones detected.");
    display.setCursor(20,CONTENT_Y+34); display.print("Detects FAA RemoteID (BLE)");
    display.setCursor(20,CONTENT_Y+48); display.print("MID=rescan  DN=back");
  } else {
    uint8_t lim=min((uint8_t)(_scrollTop+ROWS_VIS),_count);
    for (uint8_t i=_scrollTop;i<lim;i++) _drawRow(i,i==_sel);
    uint16_t hy=CONTENT_Y+ROWS_VIS*ROW_H+4;
    if(hy+8<SCREEN_HEIGHT){display.setTextSize(1);display.setTextColor(TEXT_MUTED);display.setCursor(4,hy);display.print("UP=details  MID=rescan  DN=back");}
  }
  drawStatusBar();
}

static void _drawDetail() {
  if (_count==0) return;
  DroneInfo& d=_drones[_sel];
  tftFillRect(0,STATUS_BAR_H,SCREEN_WIDTH,SCREEN_HEIGHT-STATUS_BAR_H,COLOR_BLACK);
  drawAppHeader("DRONE INFO");
  display.setTextSize(1);
  uint16_t y=CONTENT_Y+4;
  auto row=[&](const char* lbl,const char* val){
    display.setTextColor(TEXT_MUTED); display.setCursor(4,y); display.print(lbl);
    display.setTextColor(TEXT_PRIMARY); display.setCursor(80,y); display.print(val); y+=14;
  };
  char buf[32];
  row("UAS ID:", d.uasId[0]?d.uasId:"Unknown");
  row("Operator:", d.opId[0]?d.opId:"Unknown");
  snprintf(buf,sizeof(buf),"%.6f",d.lat); row("Latitude:", d.hasLoc?buf:"N/A");
  snprintf(buf,sizeof(buf),"%.6f",d.lon); row("Longitude:",d.hasLoc?buf:"N/A");
  snprintf(buf,sizeof(buf),"%.1f m",d.altGeo); row("Altitude:", d.hasLoc?buf:"N/A");
  snprintf(buf,sizeof(buf),"%.1f m/s",d.speedH); row("Speed H:", buf);
  snprintf(buf,sizeof(buf),"%d dBm",d.rssi); row("RSSI:", buf);
  row("MAC:", d.mac);
  display.setTextColor(TEXT_MUTED); display.setCursor(4,SCREEN_HEIGHT-12); display.print("DN=back");
  drawStatusBar();
  
  // Wait for back
  while(true) {
    buttonsUpdate(); BtnEvent e=buttonGetEvent();
    if(e==BTN_DN_TAP||e==BTN_BACK||e==BTN_ENC_CCW){soundBack();_drawAll();return;}
    delay(10);
  }
}

// ── App lifecycle ─────────────────────────────────────────────────────────────
static void _enter() {
  _count=0; _sel=0; _scrollTop=0;
  
  if (!_scan) {
    _scan = BLEDevice::getScan();
    _scan->setAdvertisedDeviceCallbacks(&_scanCallback);
    _scan->setScanInterval(100);
    _scan->setScanWindow(99);
  }
  
  _scanning = true;
  _scanStartTime = millis();
  _scan->startScan(4000); 
  _drawAll();
}

static void _update(BtnEvent e) {
  // Check if scan duration expired
  if (_scanning && (millis() - _scanStartTime > 4200)) {
    _scan->stopScan();
    _scanning = false;
    _drawAll();
  }
  
  if (!_scanning) {
    _scanning = true;
    _scanStartTime = millis();
    _scan->startScan(4000);
    _drawHeader();
    return;
  }
  
  if (e == BTN_NONE) return;
  
  if (e == BTN_DN_TAP || e == BTN_BACK) {
    _scan->stopScan();
    _scanning = false;
    appExit();
    return;
  }
  if (e == BTN_UP_TAP && _count > 0) {
    _scan->stopScan();
    _scanning = false;
    _drawDetail();
    _scanning = true;
    _scanStartTime = millis();
    _scan->startScan(4000);
    return;
  }
  if (e == BTN_MID_TAP) {
    _scan->stopScan();
    _scanning = false;
    _count = 0; _sel = 0; _scrollTop = 0;
    _scanning = true;
    _scanStartTime = millis();
    _scan->startScan(4000);
    _drawAll();
    return;
  }
  if (e == BTN_ENC_CW && _sel + 1 < _count) {
    uint8_t o = _sel++;
    if (_sel >= _scrollTop + ROWS_VIS) _scrollTop++;
    _drawRow(o, false); _drawRow(_sel, true);
  }
  if (e == BTN_ENC_CCW && _sel > 0) {
    uint8_t o = _sel--;
    if (_sel < _scrollTop) _scrollTop--;
    _drawRow(o, false); _drawRow(_sel, true);
  }
}

static void _exit() {
  if (_scan) _scan->stopScan();
  _scanning = false;
}

void _drawHeader() {
  tftFillRect(0, STATUS_BAR_H, SCREEN_WIDTH, HEADER_H, RGB565(0,20,0));
  display.setTextSize(2); display.setTextColor(RGB565(80,220,80));
  display.setCursor(20, STATUS_BAR_H+7); display.print("DRONE SCAN");
  tftFillRect(0, STATUS_BAR_H+HEADER_H-2, SCREEN_WIDTH, 2, RGB565(80,220,80));
  display.setTextSize(1);
  if (_scanning) { 
    display.setTextColor(RGB565(80,220,80)); 
    display.setCursor(SCREEN_WIDTH-52, STATUS_BAR_H+10); 
    display.print("SCANNING"); 
  }
  drawStatusBar();
}

const App appDroneDetector = {"Drone Detect", _enter, _update, _exit};