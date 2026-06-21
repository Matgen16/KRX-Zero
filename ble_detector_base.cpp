// ============================================================================
// ble_detector_base.cpp — Shared BLE detector + signal locator (AMEBA D FIXED)
// ============================================================================

// 1. C++ Standard Library headers FIRST to avoid toolchain macro pollution (Rand)
#include <algorithm>
#include <cstring>
using std::min;
using std::max;

// 2. Local App headers SECOND
#include "ble_detector_base.h"
#include "display.h"
#include "sound.h"
#include "ui_design.h"
#include "toast.h"

// 3. Hardware/Framework headers LAST (Resolves BLEScan and BLEAdvertisedDevice definitions)
#include "BLEDevice.h"
#include "BLEScan.h"

#define MAX_FOUND    32
#define ROWS_VIS      5
#define RESCAN_MS  4000

static BLEDetectDef  _def;
static BLEDetected   _found[MAX_FOUND];
static uint8_t       _foundCount = 0;
static uint8_t       _sel = 0, _scrollTop = 0;
static bool          _scanning = false;
static uint32_t      _lastScan = 0;
static BLEScan* _scan = nullptr;
static uint32_t      _scanEndTime = 0;

// Forward declarations for drawing operations used within callbacks
static void _drawAll();
static void _drawRow(uint8_t idx, bool sel);
static void _drawHeader();

// ── Signal strength → bars (0-4) ─────────────────────────────────────────────
static uint8_t _bars(int8_t rssi) {
  if (rssi >= -55) return 4;
  if (rssi >= -65) return 3;
  if (rssi >= -75) return 2;
  if (rssi >= -85) return 1;
  return 0;
}

// ── Distance estimate from RSSI (path loss model) ────────────────────────────
static float _dist(int8_t rssi) {
  float exp = (-59.0f - (float)rssi) / 20.0f;
  float d = 1.0f;
  bool neg = exp < 0; if (neg) exp = -exp;
  while (exp >= 1.0f) { d *= 10.0f; exp -= 1.0f; }
  d *= (1.0f + exp * 1.3f); 
  return neg ? 1.0f/d : d;
}

// ── Signal bars widget ────────────────────────────────────────────────────────
static void _drawBars(uint16_t x, uint16_t y, uint8_t bars, uint16_t col) {
  const uint8_t h[4] = {4,7,10,13};
  for (uint8_t i = 0; i < 4; i++) {
    tftFillRect(x+i*5, y+14-h[i], 4, h[i], i<bars ? col : BG_SEPARATOR);
  }
}

// ── BLE scan callback (Ameba Centralized Object Callback Style) ───────────────
// FIXED: Created a custom class inheriting from BLEAdvertisedDeviceCallbacks to match Ameba D structure
class MyDetectorBaseCallbacks : public BLEAdvertisedDeviceCallbacks {
  void onResult(BLEAdvertisedDevice dev) override {
    if (!_def.matchFn) return;

    // Create temporary detected device storage
    BLEDetected tmp; 
    memset(&tmp, 0, sizeof(tmp));
    
    // Safely extract MAC string address and device parameters
    strncpy(tmp.mac, dev.getAddress().toString().c_str(), 17);
    tmp.mac[17] = '\0';
    tmp.rssi = (int8_t)dev.getRSSI();
    
    // Realtek address types are tracked natively through the inner properties
    tmp.macRandom = true; // Default to central processing assumption

    // Evaluate matching constraints across sub-plugins (AirTag, Flipper, etc.)
    if (!_def.matchFn(dev, tmp)) return;

    // Verify uniqueness constraint tracking
    for (uint8_t i = 0; i < _foundCount; i++) {
      if (strcmp(_found[i].mac, tmp.mac) == 0) {
        _found[i].rssi = tmp.rssi;
        _found[i].macRandom = tmp.macRandom;
        return;
      }
    }

    if (_foundCount < MAX_FOUND) {
      _found[_foundCount++] = tmp;
    }
  }
};

static MyDetectorBaseCallbacks _scanCallbackInstance;

// ── Row draw ──────────────────────────────────────────────────────────────────
static void _drawRow(uint8_t idx, bool sel) {
  uint8_t  vis = idx - _scrollTop;
  uint16_t y   = CONTENT_Y + vis * ROW_H;
  drawRowBg(y, sel);

  BLEDetected& d = _found[idx];
  uint8_t bars = _bars(d.rssi);
  uint16_t col = bars >= 3 ? _def.color :
                 bars == 2 ? COLOR_YELLOW : COLOR_GREY;

  // Icon box
  display.fillRoundRect(ICON_PAD, y+(ROW_H-ICON_SIZE)/2, ICON_SIZE, ICON_SIZE, 5, _def.bgColor);
  display.setTextSize(2); display.setTextColor(col);
  display.setCursor(ICON_PAD+5, y+(ROW_H-ICON_SIZE)/2+4);
  display.print("B");

  display.setTextSize(1);
  display.setTextColor(sel ? gAccentColor : TEXT_PRIMARY);
  display.setCursor(LABEL_X, y+7);
  display.print(d.name);
  if (d.macRandom) {
    display.setTextColor(COLOR_YELLOW);
    display.print(" ~");
  }

  // Detail line
  display.setTextColor(TEXT_MUTED);
  display.setCursor(LABEL_X, y+19);
  display.print(d.detail[0] ? d.detail : d.mac);

  // RSSI
  char buf[10]; snprintf(buf, sizeof(buf), "%ddBm", d.rssi);
  display.setTextColor(TEXT_SECONDARY);
  display.setCursor(VALUE_X+20, y+7);
  display.print(buf);

  // Dist estimate
  float dist = _dist(d.rssi);
  if (dist < 100.0f) {
    snprintf(buf, sizeof(buf), "~%.1fm", dist);
    display.setTextColor(TEXT_MUTED);
    display.setCursor(VALUE_X+20, y+19);
    display.print(buf);
  }

  _drawBars(CHEVRON_X-2, y+(ROW_H-14)/2, bars, col);
}

// ── Header ────────────────────────────────────────────────────────────────────
static void _drawHeader() {
  tftFillRect(0, STATUS_BAR_H, SCREEN_WIDTH, HEADER_H, RGB565(10,10,16));
  display.setTextSize(2); display.setTextColor(COLOR_WHITE);
  display.setCursor(36, STATUS_BAR_H+7); display.print(_def.title);
  tftFillRect(0, STATUS_BAR_H+HEADER_H-2, SCREEN_WIDTH, 2, _def.color);
  display.setTextSize(1);
  if (_scanning) {
    display.setTextColor(RGB565(80,220,80));
    display.setCursor(SCREEN_WIDTH-52, STATUS_BAR_H+10);
    display.print("SCANNING");
  } else {
    display.setTextColor(TEXT_MUTED);
    char buf[10]; snprintf(buf, sizeof(buf), "%d found", _foundCount);
    display.setCursor(SCREEN_WIDTH-6*strlen(buf)-2, STATUS_BAR_H+10);
    display.print(buf);
  }
}

static void _drawAll() {
  tftFillRect(0, STATUS_BAR_H, SCREEN_WIDTH, SCREEN_HEIGHT-STATUS_BAR_H, COLOR_BLACK);
  _drawHeader();
  if (_foundCount == 0) {
    display.setTextColor(TEXT_SECONDARY); display.setTextSize(1);
    display.setCursor(20, CONTENT_Y+20);
    display.print(_scanning ? "Scanning..." : _def.emptyMsg);
    display.setCursor(20, CONTENT_Y+34);
    display.print("MID=rescan  DN=back");
  } else {
    uint8_t lim = min((uint8_t)(_scrollTop+ROWS_VIS), _foundCount);
    for (uint8_t i = _scrollTop; i < lim; i++) _drawRow(i, i==_sel);
    if (_foundCount > ROWS_VIS) {
      uint16_t th=ROWS_VIS*ROW_H, hh=max(8,(int)(th*ROWS_VIS/_foundCount));
      uint16_t hy=CONTENT_Y+th*_scrollTop/_foundCount;
      tftFillRect(SCREEN_WIDTH-3,CONTENT_Y,3,th,BG_SEPARATOR);
      tftFillRect(SCREEN_WIDTH-3,hy,3,hh,_def.color);
    }
    uint16_t hy=CONTENT_Y+ROWS_VIS*ROW_H+4;
    if (hy+8<SCREEN_HEIGHT) {
      display.setTextSize(1); display.setTextColor(TEXT_MUTED);
      display.setCursor(4,hy);
      display.print("MID=rescan  DN=back");
    }
  }
  drawStatusBar();
}

// ── Scan control ──────────────────────────────────────────────────────────────
static void _startScan() {
  if (!_scan) {
    _scan = BLEDevice::getScan();
    // FIXED: Registering using the instance address pointer
    _scan->setAdvertisedDeviceCallbacks(&_scanCallbackInstance); 
    _scan->setScanInterval(100);
    _scan->setScanWindow(99);
  }
  _scanning = true;
  _lastScan = millis();
  _foundCount = 0;
  _sel = 0;
  _scrollTop = 0;
  
  // FIXED: Explicitly defined duration in milliseconds for Ameba platform compatibility
  _scan->startScan(3000); 
  _scanEndTime = millis() + 3000;  // 3 second scan
}

static void _stopScan() {
  if (_scan) _scan->stopScan();
  _scanning = false;
  // Sort by RSSI desc
  for (uint8_t i=0;i<_foundCount-1;i++) {
    for (uint8_t j=i+1;j<_foundCount;j++) {
      if (_found[j].rssi > _found[i].rssi) {
        BLEDetected t=_found[i]; _found[i]=_found[j]; _found[j]=t;
      }
    }
  }
}

// ── Public API ────────────────────────────────────────────────────────────────
void bleDetectEnter(const BLEDetectDef& def) {
  _def = def; _foundCount=0; _sel=0; _scrollTop=0;
  _drawAll(); _startScan();
}

void bleDetectUpdate(BtnEvent e) {
  if (_scanning && millis() >= _scanEndTime) {
    _stopScan();
    char buf[24]; snprintf(buf, sizeof(buf), "%d device%s found", _foundCount, _foundCount==1?"":"s");
    if (_foundCount > 0) toastShow(buf, TOAST_INFO, 1500);
    _drawAll();
    return;
  }

  if (!_scanning && millis()-_lastScan >= RESCAN_MS) {
    _startScan();
    _drawHeader();
    return;
  }

  if (e == BTN_NONE) return;
  if (e == BTN_DN_TAP || e == BTN_BACK) { _stopScan(); appExit(); return; }

  if (e == BTN_MID_TAP) {
    _stopScan(); _startScan(); _drawAll(); return;
  }

  if (e == BTN_ENC_CW && _sel+1<_foundCount) {
    uint8_t o=_sel++;
    if (_sel>=_scrollTop+ROWS_VIS) _scrollTop++;
    _drawRow(o,false); _drawRow(_sel,true);
  }
  if (e == BTN_ENC_CCW && _sel>0) {
    uint8_t o=_sel--;
    if (_sel<_scrollTop) _scrollTop--;
    _drawRow(o,false); _drawRow(_sel,true);
  }
}

void bleDetectExit() { if (_scan) { _scan->stopScan(); _scanning=false; } }