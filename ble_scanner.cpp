// ============================================================================
// ble_scanner.cpp — Bluetooth LE device scanner for KRX-Zero (AMEBA D FIXED v4)
// Uses the RTL8720DN's onboard BLE radio
// Scans for advertising devices, sorts by RSSI, displays name + MAC + bars.
// ============================================================================

// 1. C++ Standard Library headers FIRST to avoid toolchain macro pollution
#include <algorithm>
#include <cstring>

// 2. Local App headers SECOND
#include "ble_scanner.h"
#include "app.h"
#include "display.h"
#include "sound.h"
#include "ui_design.h"
#include "toast.h"

// 3. Hardware/Framework headers LAST (Resolves BLEAdvertisedDevice class definition)
#include "BLEDevice.h"
#include "BLEScan.h"

// ── Config ────────────────────────────────────────────────────────────────────
#define BLE_MAX_DEVICES   32
#define BLE_SCAN_SECS     3     // scan window per cycle
#define BLE_ROWS_VISIBLE  6
#define BLE_RESCAN_MS     4000  // auto rescan interval when active

// ── Device record ─────────────────────────────────────────────────────────────
struct BLEDevice_t {
  char     name[24];
  char     mac[18];   // "AA:BB:CC:DD:EE:FF\0"
  int8_t   rssi;
  bool     connectable;
};

static BLEDevice_t _devs[BLE_MAX_DEVICES];
static uint8_t     _devCount   = 0;
static uint8_t     _sel        = 0;
static uint8_t     _scrollTop  = 0;
static bool        _scanning   = false;
static uint32_t    _lastScan   = 0;
static bool        _needRedraw = true;
static BLEScan* _bleScan    = nullptr;
static uint32_t    _scanEndTime = 0;

// Forward declaration for drawing operations used within lifecycle routines
static void _drawAll();
static void _drawRow(uint8_t idx, bool sel);
static void _drawHeader();

// ── BLE scan callback (Ameba D style) ─────────────────────────────────────────
// FIXED: Changed argument type from raw T_GAP_BOND_EVT_DATA to framework BLEAdvertisedDevice
class MyAdvertisedDeviceCallbacks: public BLEAdvertisedDeviceCallbacks {
    void onResult(BLEAdvertisedDevice& dev) override {
      // Safely extract MAC Address string
      char mac[18];
      strncpy(mac, dev.getAddress().toString().c_str(), 17);
      mac[17] = '\0';

      // Check if MAC already tracked
      for (uint8_t i = 0; i < _devCount; i++) {
        if (strcmp(_devs[i].mac, mac) == 0) {
          _devs[i].rssi = (int8_t)dev.getRSSI();
          return;
        }
      }

      if (_devCount >= BLE_MAX_DEVICES) return;

      BLEDevice_t& d = _devs[_devCount];
      strncpy(d.mac, mac, sizeof(d.mac) - 1);
      d.rssi = (int8_t)dev.getRSSI();
      d.connectable = dev.isConnectable();
      
      // Parse name safely using Ameba API string pointer
      if (dev.hasName()) {
        const char* devName = dev.getName();
        if (devName != nullptr) {
          strncpy(d.name, devName, sizeof(d.name) - 1);
          d.name[sizeof(d.name) - 1] = '\0';
        } else {
          strncpy(d.name, "Unknown", sizeof(d.name) - 1);
        }
      } else {
        strncpy(d.name, "Unknown", sizeof(d.name) - 1);
      }

      _devCount++;
    }
};

static MyAdvertisedDeviceCallbacks _scanCallback;

// ── Sort by RSSI descending ───────────────────────────────────────────────────
static void _sortByRSSI() {
  for (uint8_t i = 0; i < _devCount - 1; i++) {
    for (uint8_t j = i + 1; j < _devCount; j++) {
      if (_devs[j].rssi > _devs[i].rssi) {
        BLEDevice_t tmp = _devs[i]; 
        _devs[i] = _devs[j]; 
        _devs[j] = tmp;
      }
    }
  }
}

// ── RSSI → signal bar count (0-4) ────────────────────────────────────────────
static uint8_t _rssiToBar(int8_t rssi) {
  if (rssi >= -55) return 4;
  if (rssi >= -65) return 3;
  if (rssi >= -75) return 2;
  if (rssi >= -85) return 1;
  return 0;
}

// ── Draw signal bars at (x,y) ────────────────────────────────────────────────
static void _drawBars(uint16_t x, uint16_t y, uint8_t bars, uint16_t col) {
  const uint8_t heights[4] = {4, 7, 10, 13};
  for (uint8_t i = 0; i < 4; i++) {
    uint8_t  h   = heights[i];
    uint16_t by  = y + 14 - h;
    uint16_t col2 = (i < bars) ? col : BG_SEPARATOR;
    tftFillRect(x + i*5, by, 4, h, col2);
  }
}

// ── Draw one device row ───────────────────────────────────────────────────────
static void _drawRow(uint8_t idx, bool sel) {
  uint8_t  vis = idx - _scrollTop;
  uint16_t y   = CONTENT_Y + vis * ROW_H;

  drawRowBg(y, sel);

  BLEDevice_t& d = _devs[idx];
  uint8_t  bars  = _rssiToBar(d.rssi);

  // BLE icon 
  uint16_t iconCol = (bars >= 3) ? gHighlightColor :
                     (bars == 2) ? COLOR_YELLOW : COLOR_GREY;
  display.fillRoundRect(ICON_PAD, y+(ROW_H-ICON_SIZE)/2, ICON_SIZE, ICON_SIZE, 5, RGB565(10,10,30));
  display.setTextColor(iconCol);
  display.setTextSize(2);
  display.setCursor(ICON_PAD+5, y+(ROW_H-ICON_SIZE)/2+4);
  display.print("B");

  // Name
  display.setTextSize(1);
  display.setTextColor(sel ? gAccentColor : TEXT_PRIMARY);
  display.setCursor(LABEL_X, y+8);
  char nameBuf[18]; strncpy(nameBuf, d.name, 17); nameBuf[17]=0;
  display.print(nameBuf);

  // MAC address
  display.setTextColor(TEXT_MUTED);
  display.setCursor(LABEL_X, y+20);
  display.print(d.mac);

  // RSSI value
  display.setTextColor(TEXT_SECONDARY);
  display.setCursor(VALUE_X + 24, y+8);
  char rssiBuf[8]; snprintf(rssiBuf, sizeof(rssiBuf), "%ddBm", d.rssi);
  display.print(rssiBuf);

  // Signal bars
  _drawBars(CHEVRON_X - 2, y + (ROW_H-14)/2, bars, iconCol);
}

// ── Header ────────────────────────────────────────────────────────────────────
static void _drawHeader() {
  tftFillRect(0, STATUS_BAR_H, SCREEN_WIDTH, HEADER_H, RGB565(12,12,18));
  display.setTextSize(2);
  display.setTextColor(COLOR_WHITE);
  display.setCursor(36, STATUS_BAR_H+7);
  display.print("BLE SCAN");
  tftFillRect(0, STATUS_BAR_H+HEADER_H-2, SCREEN_WIDTH, 2, RGB565(80,0,200));

  display.setTextSize(1);
  if (_scanning) {
    display.setTextColor(RGB565(80,220,80));
    display.setCursor(SCREEN_WIDTH-52, STATUS_BAR_H+10);
    display.print("SCANNING");
  } else {
    display.setTextColor(TEXT_MUTED);
    display.setCursor(SCREEN_WIDTH-42, STATUS_BAR_H+10);
    char buf[8]; snprintf(buf, sizeof(buf), "%d devs", _devCount);
    display.print(buf);
  }
}

// ── Full redraw ───────────────────────────────────────────────────────────────
static void _drawAll() {
  tftFillRect(0, STATUS_BAR_H, SCREEN_WIDTH, SCREEN_HEIGHT-STATUS_BAR_H, COLOR_BLACK);
  _drawHeader();

  if (_devCount == 0) {
    display.setTextColor(TEXT_SECONDARY);
    display.setTextSize(1);
    display.setCursor(20, CONTENT_Y+20);
    display.print(_scanning ? "Scanning for devices..." : "No devices found.");
    display.setCursor(20, CONTENT_Y+34);
    display.print("Press MID to start scan.");
  } else {
    uint8_t limit = std::min((uint8_t)(_scrollTop + BLE_ROWS_VISIBLE), _devCount);
    for (uint8_t i = _scrollTop; i < limit; i++) _drawRow(i, i==_sel);

    if (_devCount > BLE_ROWS_VISIBLE) {
      uint16_t trackH = BLE_ROWS_VISIBLE * ROW_H;
      uint16_t thumbH = std::max(8, (int)(trackH * BLE_ROWS_VISIBLE / _devCount));
      uint16_t thumbY = CONTENT_Y + trackH * _scrollTop / _devCount;
      tftFillRect(SCREEN_WIDTH-3, CONTENT_Y, 3, trackH, BG_SEPARATOR);
      tftFillRect(SCREEN_WIDTH-3, thumbY, 3, thumbH, RGB565(80,0,200));
    }
  }

  uint16_t hy = CONTENT_Y + BLE_ROWS_VISIBLE * ROW_H + 4;
  if (hy+8 < SCREEN_HEIGHT) {
    display.setTextSize(1); display.setTextColor(TEXT_MUTED);
    display.setCursor(4, hy);
    display.print("MID=scan  DN=back  ROT=scroll");
  }

  drawStatusBar();
}

// ── Scan control ──────────────────────────────────────────────────────────────
static void _startScan() {
  _scanning  = true;
  _lastScan  = millis();
  _devCount  = 0;
  _sel       = 0;
  _scrollTop = 0;

  if (!_bleScan) {
    _bleScan = BLEDevice::getScan(); 
    _bleScan->setAdvertisedDeviceCallbacks(&_scanCallback); 
  }

  _bleScan->startScan(BLE_SCAN_SECS * 1000);
  _scanEndTime = millis() + (BLE_SCAN_SECS * 1000);
  soundClick();
}

static void _stopScan() {
  if (_bleScan) _bleScan->stopScan();
  _scanning = false;
  _sortByRSSI();
  soundConfirm();
  char buf[24]; snprintf(buf, sizeof(buf), "Found %d device%s", _devCount, _devCount==1?"":"s");
  toastShow(buf, _devCount>0?TOAST_SUCCESS:TOAST_WARN);
}

// ── App lifecycle ─────────────────────────────────────────────────────────────
static void bleEnter() {
  _sel = 0; _scrollTop = 0;
  _devCount = 0;
  _needRedraw = true;
  _drawAll();
  _startScan();
}

static void bleUpdate(BtnEvent e) {
  if (_scanning && millis() >= _scanEndTime) {
    _stopScan();
    _drawAll();
    return;
  }

  if (!_scanning && _devCount > 0 && (millis() - _lastScan) >= BLE_RESCAN_MS) {
    _startScan();
    _drawHeader();
    return;
  }

  if (e == BTN_NONE) return;

  if (e == BTN_DN_TAP || e == BTN_BACK) {
    _stopScan();
    appExit(); return;
  }

  if (e == BTN_MID_TAP) {
    if (_scanning) { _stopScan(); _drawAll(); }
    else           { _startScan(); _drawAll(); }
    return;
  }

  if (e == BTN_ENC_CW && _sel+1 < _devCount) {
    uint8_t old=_sel++;
    if (_sel >= _scrollTop+BLE_ROWS_VISIBLE) _scrollTop++;
    _drawRow(old, false); _drawRow(_sel, true);
  }
  if (e == BTN_ENC_CCW && _sel > 0) {
    uint8_t old=_sel--;
    if (_sel < _scrollTop) _scrollTop--;
    _drawRow(old, false); _drawRow(_sel, true);
  }
}

static void bleExit() {
  if (_bleScan) { _bleScan->stopScan(); _scanning=false; }
}

const App appBLEScanner = { "BLE Scanner", bleEnter, bleUpdate, bleExit };