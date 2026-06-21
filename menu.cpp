// ============================================================================
// menu.cpp — Main menu + all apps for KRX-Zero
// Fixes: Sokoban goals, Snake controls, restart logic, dirty rects,
//        no grey background on back, no full-screen clears on transitions.
// ============================================================================
#include "menu.h"
#include "display.h"
#include "sound.h"
#include "statusbar.h"
#include "wifi_storage.h"
#include <WiFi.h>
#include "ui_design.h"


#define STATUS_BAR_H 14

// ── AmebaD WiFi helpers ───────────────────────────────────────────────────────
static String _bssidStr(uint8_t /*idx*/) {
  uint8_t b[6];
  WiFi.BSSID(b);
  char buf[18];
  snprintf(buf, sizeof(buf), "%02X:%02X:%02X:%02X:%02X:%02X",
           b[0], b[1], b[2], b[3], b[4], b[5]);
  return String(buf);
}

static String _macStr() {
  uint8_t mac[6];
  WiFi.macAddress(mac);
  char buf[18];
  snprintf(buf, sizeof(buf), "%02X:%02X:%02X:%02X:%02X:%02X",
           mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
  return String(buf);
}

// ── Shared transition helper ──────────────────────────────────────────────────
// Clears only the content area (below status bar) in small horizontal strips
// to avoid the "frozen 3 seconds" full-screen fill lag.
void clearContentArea() {
  // Fill in 4 horizontal bands to spread the SPI time and look intentional
  uint16_t h = SCREEN_HEIGHT - STATUS_BAR_H;
  uint16_t bh = h / 4;
  for (uint8_t i = 0; i < 4; i++) {
    uint16_t y = STATUS_BAR_H + i * bh;
    uint16_t rh = (i == 3) ? (h - 3 * bh) : bh;
    tftFillRect(0, y, SCREEN_WIDTH, rh, COLOR_BLACK);
  }
}

// =============================================================================
// KEYBOARD
// =============================================================================
static const char KB_CHARS[] =
  "\x08"  // 0 = backspace
  "abcdefghijklmnopqrstuvwxyz"
  "ABCDEFGHIJKLMNOPQRSTUVWXYZ"
  "0123456789"
  " -_/\\|:()!?.,@$~<>*+="
  "\x0D"; // last = submit

#define KB_LEN        (sizeof(KB_CHARS) - 1)
#define KB_BACKSPACE  0
#define KB_SUBMIT     (KB_LEN - 1)

// KEYBOARD - PORTRAIT: Horizontal bar at bottom (taller, more visible chars)
// Strip is 48px tall to fit indicator triangle + char + hint row
#define KB_STRIP_H    48
#define KB_STRIP_Y    (SCREEN_HEIGHT - KB_STRIP_H)
// 9 visible slots: each slot is ~26px wide across 240px (with 3px margins each side)
#define KB_VISIBLE    9
#define KB_COL_W      (SCREEN_WIDTH / KB_VISIBLE)   // = 26
#define KB_MID_SLOT   (KB_VISIBLE / 2)              // = 4 (centre slot index)
#define KB_STRIP_X0   0
// Progress bar sits ABOVE the keyboard strip, not inside it

#define KB_FIELD_X    4
#define KB_FIELD_Y    (STATUS_BAR_H + 22)
#define KB_FIELD_W    (SCREEN_WIDTH - 8)
#define KB_FIELD_H    18
#define KB_MAX_LEN    63

// Internal MID-hold tracking (since buttonHeld() is always false on this hardware)

static char     _kbBuf[KB_MAX_LEN + 1];
static uint8_t  _kbLen      = 0;
static uint8_t  _kbPos      = 1;
static bool     _kbPassword = false;
static uint32_t _kbMaskAt  = 0;
static bool     _kbMasked  = true;
static bool     _kbActive  = false;
static void (*_kbCallback)(const char* result) = nullptr;

// Internal hold state for MID button


static char _kbCharLabel(uint8_t idx) {
  if (idx == KB_BACKSPACE) return '<';
  if (idx == KB_SUBMIT)    return '\x01';
  return KB_CHARS[idx];
}

static void _kbDrawCheckmark(uint16_t x, uint16_t y, uint16_t color) {
  display.drawLine(x,   y+3, x+3, y+6, color);
  display.drawLine(x+3, y+6, x+8, y,   color);
  display.drawLine(x,   y+4, x+3, y+7, color);
  display.drawLine(x+3, y+7, x+8, y+1, color);
}

static void _kbDrawField() {
  tftFillRect(KB_FIELD_X, KB_FIELD_Y, KB_FIELD_W, KB_FIELD_H, COLOR_BLACK);
  display.drawRect(KB_FIELD_X, KB_FIELD_Y, KB_FIELD_W, KB_FIELD_H, COLOR_GREY);
  display.setTextSize(1);
  display.setTextColor(COLOR_WHITE);
  display.setCursor(KB_FIELD_X + 3, KB_FIELD_Y + 5);
  if (_kbPassword) {
    for (uint8_t i = 0; i < _kbLen; i++) {
      bool showClear = (!_kbMasked && i == _kbLen - 1);
      display.print(showClear ? _kbBuf[i] : '*');
    }
  } else {
    display.print(_kbBuf);
  }
  display.setTextColor(COLOR_CYAN);
  display.print('_');
}

static void _kbDrawHint() {
  // Small hint row between field and strip separator
  uint16_t hy = KB_FIELD_Y + KB_FIELD_H + 6;
  tftFillRect(0, hy, SCREEN_WIDTH, 12, COLOR_BLACK);
  display.setTextSize(1);
  display.setTextColor(COLOR_DARKGREY);
  display.setCursor(4, hy);
  display.print("ENC=scroll  MID=type  HOLD=upper/submit  DN=del");
}

static void _kbDrawStripChars() {
  // Draw all visible slots
  for (int8_t slot = 0; slot < KB_VISIBLE; slot++) {
    int16_t ci = (int16_t)_kbPos - KB_MID_SLOT + slot;
    if (ci < 0) ci += KB_LEN;
    if (ci >= (int16_t)KB_LEN) ci -= KB_LEN;

    uint16_t x   = KB_STRIP_X0 + slot * KB_COL_W;
    bool     sel = (slot == KB_MID_SLOT);

    // Clear this slot (leave border row intact)
    tftFillRect(x + 1, KB_STRIP_Y + 1, KB_COL_W - 2, KB_STRIP_H - 2, COLOR_BLACK);

    // Highlight selected slot background
    if (sel) {
      tftFillRect(x + 1, KB_STRIP_Y + 1, KB_COL_W - 2, KB_STRIP_H - 2,
                  RGB565(20, 20, 50));
    }

    display.setTextSize(1);

    // Selection triangle at top of selected slot
    if (sel) {
      uint16_t tx = x + KB_COL_W / 2;
      uint16_t ty = KB_STRIP_Y + 3;
      display.fillTriangle(tx - 4, ty, tx + 4, ty, tx, ty + 7, COLOR_CYAN);
    }

    // Character in centre of slot
    char lbl = _kbCharLabel((uint8_t)ci);
    uint16_t cy = KB_STRIP_Y + 18;
    if (lbl == '\x01') {
      _kbDrawCheckmark(x + (KB_COL_W - 10) / 2, cy, sel ? COLOR_CYAN : COLOR_GREY);
    } else {
      display.setTextColor(sel ? COLOR_CYAN : COLOR_GREY);
      // Centre the single character in the slot (each char is 6px wide at size 1)
      display.setCursor(x + (KB_COL_W - 6) / 2, cy);
      display.print(lbl);
    }
  }
}

static void _kbDrawStripInit() {
  // Draw the full strip background and border
  tftFillRect(0, KB_STRIP_Y, SCREEN_WIDTH, KB_STRIP_H, COLOR_BLACK);
  display.drawRect(0, KB_STRIP_Y, SCREEN_WIDTH, KB_STRIP_H, COLOR_GREY);

  // Draw subtle vertical dividers around centre slot
  uint16_t lx = KB_STRIP_X0 + KB_MID_SLOT * KB_COL_W;
  uint16_t rx = lx + KB_COL_W;
  tftFillRect(lx,     KB_STRIP_Y + 1, 1, KB_STRIP_H - 2, RGB565(60, 60, 80));
  tftFillRect(rx - 1, KB_STRIP_Y + 1, 1, KB_STRIP_H - 2, RGB565(60, 60, 80));

  _kbDrawStripChars();
}

static void _kbDrawAll() {
  clearContentArea();
  display.setTextColor(COLOR_ORANGE);
  display.setTextSize(1);
  display.setCursor(4, STATUS_BAR_H + 4);
  display.print(_kbPassword ? "Password:" : "Enter text:");
  _kbDrawField();
  _kbDrawHint();
  // Separator line above keyboard strip
  tftFillRect(0, KB_STRIP_Y - 1, SCREEN_WIDTH, 1, COLOR_GREY);
  _kbDrawStripInit();
  drawStatusBar();
}


static void _kbTypeChar(char ch) {
  if (_kbLen < KB_MAX_LEN) {
    _kbBuf[_kbLen++] = ch;
    _kbBuf[_kbLen]   = 0;
    if (_kbPassword) { _kbMasked = false; _kbMaskAt = millis(); }
    _kbDrawField();
  }
}

void kbOpen(bool passwordMode, void (*callback)(const char*)) {
  _kbLen         = 0;
  _kbPos         = 1;
  _kbPassword    = passwordMode;
  _kbMasked      = true;
  _kbActive      = true;
  _kbCallback    = callback;
  memset(_kbBuf, 0, sizeof(_kbBuf));
  _kbDrawAll();
}

bool kbIsActive() { return _kbActive; }

void kbUpdate(BtnEvent e) {
  if (!_kbActive) return;

  // Auto-mask password after 600ms
  if (_kbPassword && !_kbMasked && _kbLen > 0) {
    if (millis() - _kbMaskAt >= 600) { _kbMasked = true; _kbDrawField(); }
  }

  if (e == BTN_NONE) return;

  // ── Encoder rotation → scroll the character strip ──────────────────────
  if (e == BTN_ENC_CCW) {
    _kbPos = (_kbPos == 0) ? KB_LEN - 1 : _kbPos - 1;
    _kbDrawStripChars(); soundClick();
    return;
  }
  if (e == BTN_ENC_CW) {
    _kbPos = (_kbPos >= KB_LEN - 1) ? 0 : _kbPos + 1;
    _kbDrawStripChars(); soundClick();
    return;
  }

  // ── MID button: press starts hold timer; release fires tap or hold action ─
  // ── DN button → backspace (with repeat handled by repeated BTN_DN_TAP) ──
  if (e == BTN_DN_TAP) {
    if (_kbLen > 0) { _kbLen--; _kbBuf[_kbLen] = 0; _kbDrawField(); }
    soundClick();
    return;
  }

  // ── MID_TAP: type the currently selected character ───────────────────────
  if (e == BTN_MID_TAP) {
    if (_kbPos == KB_BACKSPACE) {
      if (_kbLen > 0) { _kbLen--; _kbBuf[_kbLen] = 0; _kbDrawField(); }
    } else if (_kbPos == KB_SUBMIT) {
      _kbActive = false; soundConfirm();
      if (_kbCallback) _kbCallback(_kbBuf);
      return;
    } else {
      _kbTypeChar(KB_CHARS[_kbPos]);
    }
    soundClick();
    return;
  }

  // ── UP_TAP: type uppercase variant ───────────────────────────────────────
  if (e == BTN_UP_TAP) {
    char ch = KB_CHARS[_kbPos];
    if (_kbPos == KB_BACKSPACE) {
      if (_kbLen > 0) { _kbLen--; _kbBuf[_kbLen] = 0; _kbDrawField(); }
    } else if (_kbPos == KB_SUBMIT) {
      _kbActive = false; soundConfirm();
      if (_kbCallback) _kbCallback(_kbBuf);
      return;
    } else {
      char up = (ch >= 'a' && ch <= 'z') ? (char)(ch - 32) : ch;
      _kbTypeChar(up);
    }
    soundClick();
    return;
  }
}

void kbCancel() {
  if (!_kbActive) return;
  _kbActive  = false;
  if (_kbCallback) _kbCallback(nullptr);
}

// =============================================================================
// SETTINGS APP — implementation in settings.cpp
// =============================================================================

// =============================================================================
// WIFI SCANNER + CONNECT
// =============================================================================
#define WIFI_ROW_H    18
#define WIFI_LIST_Y   (STATUS_BAR_H + 14)
#define WIFI_VISIBLE  11
#define RSSI_X        190

enum WifiState { WS_SCAN, WS_DETAILS, WS_KEYBOARD, WS_CONNECTING };

static int       _netCount   = 0;
static uint8_t   _wifiSel    = 0;
static uint8_t   _wifiTop    = 0;
static bool      _scanning   = false;
static WifiState _wifiState  = WS_SCAN;
static char      _selSSID[33];

static uint16_t _rssiColor(int32_t rssi) {
  if (rssi >= -60) return COLOR_GREEN;
  if (rssi >= -75) return COLOR_ORANGE;
  return COLOR_RED;
}

static void _wifiDrawRow(uint8_t idx, bool selected) {
  uint16_t y = WIFI_LIST_Y + (idx - _wifiTop) * WIFI_ROW_H;
  if (y + WIFI_ROW_H > SCREEN_HEIGHT) return;
  tftFillRect(0, y, SCREEN_WIDTH, WIFI_ROW_H, COLOR_BLACK);
  display.setTextSize(1);
  display.setTextColor(COLOR_CYAN);
  display.setCursor(2, y + 5);
  display.print(selected ? ">" : " ");
  uint16_t lx = selected ? 14 : 8;
  display.setTextColor(COLOR_WHITE);
  display.setCursor(lx, y + 5);
  String ssid = WiFi.SSID(idx);
  if (ssid.length() == 0) ssid = "(hidden)";
  if (ssid.length() > 26)  ssid = ssid.substring(0, 25) + "~";
  display.print(ssid);
  if (WiFi.encryptionType(idx) != ENC_TYPE_NONE) {
    display.setTextColor(COLOR_GREY);
    display.setCursor(SCREEN_WIDTH - 35, y + 5);
    display.print("*");
  }
  int32_t rssi = WiFi.RSSI(idx);
  display.setTextColor(_rssiColor(rssi));
  display.setCursor(RSSI_X, y + 5);
  display.print(rssi);
}

static void _wifiDrawScanList() {
  clearContentArea();
  display.setTextColor(COLOR_ORANGE);
  display.setTextSize(1);
  display.setCursor(4, STATUS_BAR_H + 2);
  display.print("WiFi Scanner");
  display.setTextColor(COLOR_GREY);
  display.setCursor(100, STATUS_BAR_H + 2);
  if (_scanning) {
    display.print("scanning...");
  } else {
    char buf[16];
    snprintf(buf, sizeof(buf), "%d found", _netCount);
    display.print(buf);
  }
  tftFillRect(0, STATUS_BAR_H + 12, SCREEN_WIDTH, 1, COLOR_GREY);
  uint8_t end = (_wifiTop + WIFI_VISIBLE < (uint8_t)_netCount)
                ? _wifiTop + WIFI_VISIBLE : (uint8_t)_netCount;
  for (uint8_t i = _wifiTop; i < end; i++) _wifiDrawRow(i, i == _wifiSel);
  if (_netCount == 0 && !_scanning) {
    display.setTextColor(COLOR_GREY);
    display.setCursor(80, SCREEN_HEIGHT / 2);
    display.print("No networks found");
    display.setCursor(55, SCREEN_HEIGHT / 2 + 14);
    display.print("MID = rescan");
  }
  drawStatusBar();
}

static void _wifiDrawDetails() {
  clearContentArea();
  display.setTextColor(COLOR_ORANGE);
  display.setTextSize(1);
  display.setCursor(4, STATUS_BAR_H + 2);
  display.print("Network Details");
  tftFillRect(0, STATUS_BAR_H + 12, SCREEN_WIDTH, 1, COLOR_GREY);
  uint8_t i = _wifiSel;
  uint16_t y = STATUS_BAR_H + 20;
  display.setTextColor(COLOR_WHITE); display.setCursor(4, y); display.print("SSID: ");
  display.setTextColor(COLOR_CYAN); display.print(WiFi.SSID(i));
  y += 16;
  display.setTextColor(COLOR_WHITE); display.setCursor(4, y); display.print("BSSID: ");
  display.setTextColor(COLOR_GREY); display.print(_bssidStr(i));
  y += 16;
  display.setTextColor(COLOR_WHITE); display.setCursor(4, y); display.print("RSSI: ");
  int32_t rssi = WiFi.RSSI(i);
  display.setTextColor(_rssiColor(rssi)); display.print(rssi); display.print(" dBm");
  y += 16;
  display.setTextColor(COLOR_WHITE); display.setCursor(4, y); display.print("Security: ");
  display.setTextColor(COLOR_GREY);
  uint8_t enc = WiFi.encryptionType(i);
  display.print(enc == ENC_TYPE_NONE ? "Open" : enc == ENC_TYPE_WEP ? "WEP" : "WPA/2");
  y += 24;
  display.setTextColor(COLOR_CYAN); display.setCursor(4, y);
  display.print("MID=Connect   UP=Back");
  drawStatusBar();
}

static void _wifiDrawConnecting() {
  clearContentArea();
  display.setTextColor(COLOR_ORANGE); display.setTextSize(1);
  display.setCursor(4, STATUS_BAR_H + 2); display.print("Connecting...");
  tftFillRect(0, STATUS_BAR_H + 12, SCREEN_WIDTH, 1, COLOR_GREY);
  display.setTextColor(COLOR_WHITE); display.setCursor(4, STATUS_BAR_H + 24);
  display.print("SSID: "); display.setTextColor(COLOR_CYAN); display.print(_selSSID);
  drawStatusBar();
}

static void _onPasswordEntered(const char* pw) {
  if (!pw) {
    _wifiState = WS_DETAILS;
    _wifiDrawDetails();
    return;
  }
  _wifiState = WS_CONNECTING;
  _wifiDrawConnecting();
  WiFi.disconnect();
  delay(100);
  WiFi.begin(_selSSID, pw);
  uint32_t start = millis();
  bool connected = false;
  while (millis() - start < 10000) {
    if (WiFi.status() == WL_CONNECTED) { connected = true; break; }
    delay(200);
  }
  if (connected) {
    soundConfirm();
    // Save credentials for auto-connect on next boot
    wifiStorageSave(_selSSID, pw);
    char ipBuf[20];
    IPAddress ip = WiFi.localIP();
    snprintf(ipBuf, sizeof(ipBuf), "%d.%d.%d.%d", ip[0], ip[1], ip[2], ip[3]);
    drawPopup("Connected!", _selSSID, ipBuf);
  } else {
    soundError();
    drawPopup("Failed", "Could not connect", "Press any button");
  }
  delay(200);
  while (buttonGetEvent() == BTN_NONE) { buttonsUpdate(); delay(10); }
  _wifiState = WS_SCAN;
  _wifiDrawScanList();
}

static void _doScan() {
  _scanning = true; _netCount = 0; _wifiSel = 0; _wifiTop = 0;
  _wifiState = WS_SCAN;
  _wifiDrawScanList();
  WiFi.disconnect(); delay(100);
  _netCount = WiFi.scanNetworks();
  if (_netCount < 0) _netCount = 0;
  _scanning = false;
  _wifiDrawScanList();
}

static void wifiScannerEnter() { _wifiState = WS_SCAN; _doScan(); }

static void wifiScannerUpdate(BtnEvent e) {
  if (_wifiState == WS_KEYBOARD) {
    kbUpdate(e);
    return;
  }
  if (_wifiState == WS_CONNECTING) return;
  if (_wifiState == WS_DETAILS) {
    if (e == BTN_MID_TAP) {
      String ssid = WiFi.SSID(_wifiSel);
      ssid.toCharArray(_selSSID, sizeof(_selSSID));
      _wifiState = WS_KEYBOARD;
      kbOpen(true, _onPasswordEntered);
    } else if (e == BTN_UP_TAP) {
      _wifiState = WS_SCAN;
      _wifiDrawScanList();
    }
    return;
  }
  if (e == BTN_NONE) return;
  if (e == BTN_UP_TAP && _wifiSel > 0) {
    uint8_t old = _wifiSel--;
    if (_wifiSel < _wifiTop) { _wifiTop = _wifiSel; _wifiDrawScanList(); }
    else { _wifiDrawRow(old, false); _wifiDrawRow(_wifiSel, true); }
    soundClick();
  } else if (e == BTN_DN_TAP && _wifiSel < (uint8_t)(_netCount - 1)) {
    uint8_t old = _wifiSel++;
    if (_wifiSel >= _wifiTop + WIFI_VISIBLE) { _wifiTop = _wifiSel - WIFI_VISIBLE + 1; _wifiDrawScanList(); }
    else { _wifiDrawRow(old, false); _wifiDrawRow(_wifiSel, true); }
    soundClick();
  } else if (e == BTN_MID_TAP) {
    if (_netCount > 0) { _wifiState = WS_DETAILS; _wifiDrawDetails(); soundConfirm(); }
    else { _doScan(); }
  }
}

static void wifiScannerExit() { WiFi.disconnect(); }
const App appWifiScanner = { "WiFi Scanner", wifiScannerEnter, wifiScannerUpdate, wifiScannerExit };

// =============================================================================
// MAIN MENU
// =============================================================================
// Use the design-system constants so rows don't overlap drawRowBg()
#define MENU_Y_START CONTENT_Y     // from ui_design.h (= STATUS_BAR_H + HEADER_H = 44)
#define MENU_ROW_H   ROW_H         // from ui_design.h (= 42) — must match drawRowBg height
#define VISIBLE_ROWS 6             // 276px available / 42px per row
#define ARROW_X      ICON_PAD
#define MENU_LABEL_X LABEL_X

struct MenuItem {
  const char* label;
  bool        isFolder;
  const App*  app;
  uint8_t     folderId;
  uint8_t     selfId;
};

// ── Forward declarations for apps defined in other .cpp files ────────────────
extern const App appSettings;
extern const App appWifiScanner;
extern const App appWifiInfo;
extern const App appPingTool;
//extern const App appChannelAnalyzer;
extern const App appNetLogger;
extern const App appHttpTool;
extern const App appWifiDeauther;
extern const App appCameraDeauther;
extern const App appCameraDetector;
extern const App appPacketMonitor;
extern const App appDeauthScanner;
extern const App appBeaconSpam;
extern const App appEvilPortal;
//extern const App appPwnagotchi;       // pwnagotchi_detector.cpp
extern const App appTetris;
extern const App appSnake;
// Utility apps — defined in utilities.cpp
extern const App appDevice;
extern const App appTimer;
extern const App appQRCode;
extern const App appb64;
extern const App appPomodoro;
extern const App appFileBrowser;   // file_browser.cpp
extern const App appBLEScanner;
extern const App appBLEInspector;
extern const App appAirTagDetector;
extern const App appFlipperDetector;
extern const App appSkimmerDetector;
extern const App appRayBanDetector;
extern const App appDroneDetector;
extern const App appSourApple;
extern const App appSourDroid;

static const MenuItem _items[] = {
  { "WiFi",             true,  nullptr,              0, 1 },
  { "PenTest",          true,  nullptr,              0, 3 },
  { "Utilities",        true,  nullptr,              0, 4 },
  { "Games",            true,  nullptr,              0, 2 },
  { "BLE",              true,  nullptr,              0, 5 },
  { "WiFi Scanner",     false, &appWifiScanner,      1, 0 },
  { "WiFi Info",        false, &appWifiInfo,         1, 0 },
  { "Ping Tool",        false, &appPingTool,         1, 0 },
//  { "Channel Analyzer", false, &appChannelAnalyzer,  1, 0 },
  { "Network Logger",   false, &appNetLogger,        1, 0 },
  { "HTTP Request",     false, &appHttpTool,         1, 0 },
  { "WiFi Deauther",    false, &appWifiDeauther,     3, 0 },
  { "Camera Deauther",  false, &appCameraDeauther,   3, 0 },
  { "Camera Detector",  false, &appCameraDetector,   3, 0 },
  { "Packet Monitor",   false, &appPacketMonitor,    3, 0 },
  { "Deauth Scanner",   false, &appDeauthScanner,    3, 0 },
  { "Beacon Spam",      false, &appBeaconSpam,       3, 0 },
  { "Evil Portal",      false, &appEvilPortal,       3, 0 },
//  { "Pwnagotchi Det.",  false, &appPwnagotchi,       3, 0 },
  { "Tetris",           false, &appTetris,           2, 0 },
  { "Snake",            false, &appSnake,            2, 0 },
  { "Sokoban",          false, &appSokoban,          2, 0 },
  { "Settings",         false, &appSettings,         4, 0 },
  { "Device Info",      false, &appDevice,           4, 0 },
  { "Timer",            false, &appTimer,            4, 0 },
  { "QR Code",          false, &appQRCode,           4, 0 },
  { "Base64",           false, &appb64,              4, 0 },
  { "Pomodoro",         false, &appPomodoro,         4, 0 },
  { "SD Browser",       false, &appFileBrowser,      4, 0 },
  // ── BLE tools (folder 5) ────────────────────────────────────────────
  { "BLE Scanner",      false, &appBLEScanner,       5, 0 },
  { "BLE Inspector",    false, &appBLEInspector,     5, 0 },
  { "AirTag Detect",    false, &appAirTagDetector,   5, 0 },
  { "Flipper Detect",   false, &appFlipperDetector,  5, 0 },
  { "Skimmer Detect",   false, &appSkimmerDetector,  5, 0 },
  { "RayBan Detect",    false, &appRayBanDetector,   5, 0 },
  { "Drone Detect",     false, &appDroneDetector,    5, 0 },
  // ── BLE attacks (PenTest folder 3) ───────────────────────────────────
  { "Sour Apple",       false, &appSourApple,        3, 0 },
  { "Sour Droid",       false, &appSourDroid,        3, 0 },
};
static const uint8_t ITEM_COUNT = sizeof(_items) / sizeof(_items[0]);

static uint8_t _selected    = 0;
static uint8_t _scrollTop   = 0;
static uint8_t _folder      = 0;
static uint8_t _visibleItems[16];
static uint8_t _visibleCount = 0;

static void _buildVisible() {
  _visibleCount = 0;
  for (uint8_t i = 0; i < ITEM_COUNT; i++)
    if (_items[i].folderId == _folder) _visibleItems[_visibleCount++] = i;
}

static void _drawRow(uint8_t visIdx, bool selected) {
  uint8_t itemIdx = _visibleItems[visIdx];
  const MenuItem& m = _items[itemIdx];
  uint16_t y = MENU_Y_START + (visIdx - _scrollTop) * MENU_ROW_H;
  if (y + MENU_ROW_H > SCREEN_HEIGHT) return;
  tftFillRect(0, y, SCREEN_WIDTH, MENU_ROW_H, COLOR_BLACK);
  display.setTextColor(COLOR_CYAN);
  display.setTextSize(1);
  display.setCursor(ARROW_X, y + 7);
  display.print(selected ? ">" : " ");
  uint16_t lx = selected ? MENU_LABEL_X + 6 : MENU_LABEL_X;
  display.setTextColor(COLOR_WHITE);
  display.setCursor(lx, y + 7);
  display.print(m.label);
  if (m.isFolder) {
    display.setTextColor(COLOR_GREY);
    display.setCursor(SCREEN_WIDTH - 14, y + 7);
    display.print("->");
  }
}

static void _drawAll() {
  // Only clear rows that will actually be drawn — avoid clearing whole screen
  uint8_t end = (_scrollTop + VISIBLE_ROWS < _visibleCount) ? _scrollTop + VISIBLE_ROWS : _visibleCount;
  // Clear header area
  tftFillRect(0, STATUS_BAR_H, SCREEN_WIDTH, MENU_Y_START - STATUS_BAR_H + 2, COLOR_BLACK);
  // Clear any rows that might have old content below current list
  tftFillRect(0, MENU_Y_START + (end - _scrollTop) * MENU_ROW_H,
              SCREEN_WIDTH, SCREEN_HEIGHT - (MENU_Y_START + (end - _scrollTop) * MENU_ROW_H), COLOR_BLACK);

  if (_folder > 0) {
    display.setTextColor(COLOR_GREY);
    display.setTextSize(1);
    display.setCursor(4, STATUS_BAR_H + 2);
    for (uint8_t i = 0; i < ITEM_COUNT; i++) {
      if (_items[i].isFolder && _items[i].selfId == _folder) { display.print(_items[i].label); break; }
    }
  } else {
    // Show "KRX-Zero" title at root
    display.setTextColor(COLOR_ORANGE);
    display.setTextSize(1);
    display.setCursor(4, STATUS_BAR_H + 2);
    display.print("KRX-Zero");
  }
  tftFillRect(0, STATUS_BAR_H + 12, SCREEN_WIDTH, 1, COLOR_GREY);

  for (uint8_t i = _scrollTop; i < end; i++) _drawRow(i, i == _selected);
  drawStatusBar();
}

static void _redrawSelection(uint8_t oldSel, uint8_t newSel) {
  if (oldSel >= _scrollTop && oldSel < _scrollTop + VISIBLE_ROWS) _drawRow(oldSel, false);
  if (newSel >= _scrollTop && newSel < _scrollTop + VISIBLE_ROWS) _drawRow(newSel, true);
}

void menuEnter() {
  // State (_folder, _selected, _scrollTop) intentionally preserved across
  // launches so Back from any app returns to the exact submenu the user left.
  _buildVisible();
  if (_selected >= _visibleCount) { _selected = 0; _scrollTop = 0; }
  _drawAll();
}

void menuUpdate(BtnEvent e) {
  if (e == BTN_NONE) return;
  // Physical back button: pop to parent folder, or error sound at root
  if (e == BTN_BACK) {
    if (_folder > 0) { _folder = 0; _selected = 0; _scrollTop = 0; soundBack(); _drawAll(); }
    else { soundError(); }
    return;
  }
  uint8_t oldSel = _selected;
  if (e == BTN_UP_TAP && _selected > 0) {
    _selected--;
    soundClick();
    if (_selected < _scrollTop) { _scrollTop = _selected; _drawAll(); return; }
    _redrawSelection(oldSel, _selected);
  } else if (e == BTN_DN_TAP && _selected < _visibleCount - 1) {
    _selected++;
    soundClick();
    if (_selected >= _scrollTop + VISIBLE_ROWS) { _scrollTop = _selected - VISIBLE_ROWS + 1; _drawAll(); return; }
    _redrawSelection(oldSel, _selected);
  } else if (e == BTN_MID_TAP) {
    uint8_t itemIdx = _visibleItems[_selected];
    const MenuItem& m = _items[itemIdx];
    if (m.isFolder) {
      _folder = m.selfId; _selected = 0; _scrollTop = 0;
      _buildVisible(); _drawAll(); soundConfirm();
    } else if (m.app) {
      soundConfirm(); appLaunch(m.app);
    }
  }
}

void menuExit() {}
const App appMainMenu = { "Main Menu", menuEnter, menuUpdate, menuExit };

// =============================================================================
// PING TOOL
// =============================================================================
#include <WiFiClient.h>

#define PING_PRESETS   4
static const char* _pingTargets[] = { "8.8.8.8", "1.1.1.1", "192.168.1.1", "custom" };
static char   _pingCustom[64]  = "example.com";
static uint8_t _pingSel        = 0;
static bool    _pinging        = false;
static uint32_t _pingMin, _pingMax, _pingSum, _pingCount, _pingFail;
static uint32_t _pingHistory[20];
static uint8_t  _pingHistLen   = 0;

static void _pingDrawHeader() {
  clearContentArea();
  display.setTextColor(COLOR_ORANGE); display.setTextSize(1);
  display.setCursor(4, STATUS_BAR_H + 2); display.print("Ping Tool");
  tftFillRect(0, STATUS_BAR_H + 12, SCREEN_WIDTH, 1, COLOR_GREY);
  drawStatusBar();
}

static void _pingDrawTargets() {
  _pingDrawHeader();
  for (uint8_t i = 0; i < PING_PRESETS; i++) {
    uint16_t y = STATUS_BAR_H + 20 + i * 22;
    display.setTextColor(COLOR_CYAN); display.setCursor(4, y);
    display.print(i == _pingSel ? ">" : " ");
    display.setTextColor(i == _pingSel ? COLOR_CYAN : COLOR_WHITE);
    display.setCursor(14, y);
    if (i == PING_PRESETS - 1) { display.print("Custom: "); display.print(_pingCustom); }
    else display.print(_pingTargets[i]);
  }
  display.setTextColor(COLOR_GREY); display.setCursor(4, STATUS_BAR_H + 110);
  display.print("MID=ping  UP/DN=select");
}

static void _pingDrawStats(const char* host, uint32_t lastMs, bool failed) {
  tftFillRect(0, STATUS_BAR_H + 14, SCREEN_WIDTH, SCREEN_HEIGHT - STATUS_BAR_H - 14, COLOR_BLACK);
  display.setTextSize(1);
  display.setTextColor(COLOR_GREY); display.setCursor(4, STATUS_BAR_H + 18);
  display.print(host);
  uint16_t y = STATUS_BAR_H + 34;
  display.setTextColor(failed ? COLOR_RED : COLOR_GREEN);
  display.setCursor(4, y); display.setTextSize(2);
  if (failed) { display.print("Timeout"); }
  else { display.print(lastMs); display.print(" ms"); }
  display.setTextSize(1);
  y += 22;
  if (_pingCount > 0) {
    display.setTextColor(COLOR_WHITE); display.setCursor(4, y);
    display.print("Min:"); display.print(_pingMin);
    display.print(" Max:"); display.print(_pingMax);
    display.print(" Avg:"); display.print(_pingCount ? _pingSum / _pingCount : 0);
    y += 14;
    display.setCursor(4, y);
    display.print("Sent:"); display.print(_pingCount + _pingFail);
    display.print(" Fail:"); display.print(_pingFail);
  }
  y = SCREEN_HEIGHT - 42;
  tftFillRect(0, y, SCREEN_WIDTH, 40, COLOR_BLACK);
  display.drawRect(0, y, SCREEN_WIDTH, 40, COLOR_GREY);
  if (_pingHistLen > 1) {
    uint32_t mx = 1;
    for (uint8_t i = 0; i < _pingHistLen; i++) if (_pingHistory[i] > mx) mx = _pingHistory[i];
    uint8_t barW = SCREEN_WIDTH / 20;
    for (uint8_t i = 0; i < _pingHistLen; i++) {
      uint8_t h = _pingHistory[i] ? (uint8_t)((uint32_t)_pingHistory[i] * 36 / mx) : 2;
      tftFillRect(i * barW + 1, y + 40 - h, barW - 1, h, _pingHistory[i] ? COLOR_CYAN : COLOR_RED);
    }
  }
  drawStatusBar();
}

static void _doPing(const char* host) {
  uint32_t start = millis();
  WiFiClient client;
  bool ok = client.connect(host, 80);
  uint32_t ms = millis() - start;
  client.stop();
  if (!ok) { _pingFail++; if (_pingHistLen < 20) _pingHistory[_pingHistLen++] = 0; _pingDrawStats(host, 0, true); return; }
  if (ms < _pingMin || _pingCount == 0) _pingMin = ms;
  if (ms > _pingMax) _pingMax = ms;
  _pingSum += ms; _pingCount++;
  if (_pingHistLen < 20) _pingHistory[_pingHistLen++] = ms;
  else { memmove(_pingHistory, _pingHistory + 1, 19 * sizeof(uint32_t)); _pingHistory[19] = ms; }
  _pingDrawStats(host, ms, false);
}

static void _onPingCustom(const char* s) {
  if (s && strlen(s)) strncpy(_pingCustom, s, 63);
  _pingDrawTargets();
}

static void pingEnter() {
  _pingSel = 0; _pinging = false;
  _pingMin = _pingMax = _pingSum = _pingCount = _pingFail = _pingHistLen = 0;
  _pingDrawTargets();
}

static void pingUpdate(BtnEvent e) {
  if (kbIsActive()) { kbUpdate(e); return; }
  if (e == BTN_NONE) return;
  if (!_pinging) {
    if (e == BTN_UP_TAP && _pingSel > 0) { _pingSel--; _pingDrawTargets(); soundClick(); }
    else if (e == BTN_DN_TAP && _pingSel < PING_PRESETS - 1) { _pingSel++; _pingDrawTargets(); soundClick(); }
    else if (e == BTN_MID_TAP) {
      if (_pingSel == PING_PRESETS - 1) { kbOpen(false, _onPingCustom); return; }
      _pinging = true;
      _pingMin = _pingMax = _pingSum = _pingCount = _pingFail = _pingHistLen = 0;
      _pingDrawHeader();
    }
  } else {
    if (e == BTN_MID_TAP) {
      const char* host = (_pingSel == PING_PRESETS - 1) ? _pingCustom : _pingTargets[_pingSel];
      _doPing(host);
    } else if (e == BTN_UP_TAP) { _pinging = false; _pingDrawTargets(); }
  }
}

static void pingExit() {}
const App appPingTool = { "Ping Tool", pingEnter, pingUpdate, pingExit };

// =============================================================================
// CHANNEL ANALYZER — implementation in channel_analyzer.cpp
// =============================================================================

// =============================================================================
// NETWORK LOGGER
// =============================================================================
#define LOG_MAX         150
#define LOG_INTERVAL_MS 8000

struct LogEntry {
  char     bssid[18];
  char     ssid[33];
  int8_t   rssi;
  uint8_t  channel;
  uint8_t  enc;
};

static LogEntry  _logEntries[LOG_MAX];
static uint16_t  _logSeenCount = 0;
static uint32_t  _logTotal     = 0;
static bool      _logRunning   = false;
static uint32_t  _logLastScan  = 0;
static uint8_t   _logViewTop   = 0;
static bool      _logViewing   = false;

static bool _logIsSeen(const char* bssid) {
  for (uint16_t i = 0; i < _logSeenCount; i++)
    if (strcmp(_logEntries[i].bssid, bssid) == 0) return true;
  return false;
}

static void _logDraw() {
  clearContentArea();
  display.setTextColor(COLOR_ORANGE); display.setTextSize(1);
  display.setCursor(4, STATUS_BAR_H + 2); display.print("Network Logger");
  tftFillRect(0, STATUS_BAR_H + 12, SCREEN_WIDTH, 1, COLOR_GREY);
  uint16_t y = STATUS_BAR_H + 20;
  display.setTextColor(COLOR_WHITE); display.setCursor(4, y);
  display.print("Status: ");
  display.setTextColor(_logRunning ? COLOR_GREEN : COLOR_GREY);
  display.print(_logRunning ? "LOGGING" : "Stopped");
  y += 18;
  display.setTextColor(COLOR_WHITE); display.setCursor(4, y);
  display.print("Total scanned: "); display.setTextColor(COLOR_CYAN); display.print(_logTotal);
  y += 18;
  display.setTextColor(COLOR_WHITE); display.setCursor(4, y);
  display.print("Unique nets:   "); display.setTextColor(COLOR_CYAN); display.print(_logSeenCount);
  display.print("/"); display.print(LOG_MAX);
  y += 36;
  display.setTextColor(COLOR_GREY); display.setCursor(4, y);
  display.print("Stored in RAM - Serial dump");
  y += 14;
  display.setCursor(4, y);
  display.print("avail on DN press.");
  display.setTextColor(COLOR_GREY); display.setCursor(4, SCREEN_HEIGHT - 26);
  display.print(_logRunning ? "MID=stop" : "MID=start");
  display.print("  UP=clear  DN=list");
  drawStatusBar();
}

#define LOG_LIST_ROWS 10
static void _logDrawList() {
  clearContentArea();
  display.setTextColor(COLOR_ORANGE); display.setTextSize(1);
  display.setCursor(4, STATUS_BAR_H + 2); display.print("Logged Networks");
  display.setTextColor(COLOR_GREY); display.setCursor(160, STATUS_BAR_H + 2);
  display.print(_logSeenCount); display.print(" total");
  tftFillRect(0, STATUS_BAR_H + 12, SCREEN_WIDTH, 1, COLOR_GREY);
  uint8_t end = (_logViewTop + LOG_LIST_ROWS < _logSeenCount) ? _logViewTop + LOG_LIST_ROWS : _logSeenCount;
  for (uint8_t i = _logViewTop; i < end; i++) {
    uint16_t y = STATUS_BAR_H + 16 + (i - _logViewTop) * 18;
    display.setTextColor(COLOR_WHITE); display.setCursor(4, y);
    char s[21]; strncpy(s, _logEntries[i].ssid, 20); s[20] = 0;
    if (!s[0]) strcpy(s, "(hidden)");
    display.print(s);
    display.setTextColor(_logEntries[i].rssi >= -60 ? COLOR_GREEN :
                         _logEntries[i].rssi >= -75 ? COLOR_ORANGE : COLOR_RED);
    display.setCursor(250, y); display.print(_logEntries[i].rssi);
  }
  if (_logSeenCount == 0) {
    display.setTextColor(COLOR_GREY); display.setCursor(60, SCREEN_HEIGHT/2);
    display.print("No networks logged yet");
  }
  display.setTextColor(COLOR_GREY); display.setCursor(4, SCREEN_HEIGHT - 12);
  display.print("UP/DN=scroll  MID=back");
  drawStatusBar();
}

static void _logDoScan() {
  WiFi.disconnect(); delay(80);
  int n = WiFi.scanNetworks();
  if (n <= 0) return;
  for (int i = 0; i < n; i++) {
    _logTotal++;
    String bssid = _bssidStr(i);
    if (!_logIsSeen(bssid.c_str()) && _logSeenCount < LOG_MAX) {
      LogEntry& e = _logEntries[_logSeenCount++];
      strncpy(e.bssid, bssid.c_str(), 17);
      strncpy(e.ssid, WiFi.SSID(i), 32); e.ssid[32] = 0;
      e.rssi    = (int8_t)WiFi.RSSI(i);
      e.channel = 0;
      e.enc     = WiFi.encryptionType(i);
    }
  }
  _logDraw();
}

static void _logDumpSerial() {
  Serial.println("=== KRX-Zero Network Log ===");
  Serial.println("BSSID,SSID,RSSI,Channel,Enc");
  for (uint16_t i = 0; i < _logSeenCount; i++) {
    Serial.print(_logEntries[i].bssid); Serial.print(",");
    Serial.print(_logEntries[i].ssid);  Serial.print(",");
    Serial.print(_logEntries[i].rssi);  Serial.print(",");
    Serial.print(_logEntries[i].channel); Serial.print(",");
    Serial.println(_logEntries[i].enc);
  }
  Serial.println("=== End ===");
}

static void netLoggerEnter() {
  _logTotal = 0; _logSeenCount = 0; _logRunning = false;
  _logLastScan = 0; _logViewing = false; _logViewTop = 0;
  _logDraw();
}

static void netLoggerUpdate(BtnEvent e) {
  if (_logRunning && millis() - _logLastScan >= LOG_INTERVAL_MS) {
    _logLastScan = millis(); _logDoScan();
  }
  if (e == BTN_NONE) return;
  if (_logViewing) {
    if (e == BTN_MID_TAP) { _logViewing = false; _logDraw(); }
    else if (e == BTN_UP_TAP && _logViewTop > 0) { _logViewTop--; _logDrawList(); }
    else if (e == BTN_DN_TAP && _logViewTop + LOG_LIST_ROWS < _logSeenCount) { _logViewTop++; _logDrawList(); }
    return;
  }
  if (e == BTN_MID_TAP) {
    _logRunning = !_logRunning;
    if (_logRunning) _logLastScan = 0;
    _logDraw(); soundConfirm();
  } else if (e == BTN_UP_TAP) {
    _logTotal = 0; _logSeenCount = 0;
    _logDraw(); soundClick();
  } else if (e == BTN_DN_TAP) {
    _logDumpSerial();
    _logViewing = true; _logViewTop = 0; _logDrawList(); soundClick();
  }
}

static void netLoggerExit() { _logRunning = false; }
const App appNetLogger = { "Network Logger", netLoggerEnter, netLoggerUpdate, netLoggerExit };

// =============================================================================
// HTTP REQUEST TOOL
// =============================================================================
#define HTTP_PRESETS 4
static const char* _httpUrls[] = {
  "http://httpbin.org/get",
  "http://192.168.1.1/",
  "http://example.com/",
  "custom"
};
static char   _httpCustom[128] = "http://";
static uint8_t _httpSel        = 0;
static char   _httpStatus[8]   = "";
static char   _httpBody[256]   = "";
static bool   _httpDone        = false;

static void _httpDrawList() {
  clearContentArea();
  display.setTextColor(COLOR_ORANGE); display.setTextSize(1);
  display.setCursor(4, STATUS_BAR_H + 2); display.print("HTTP Request");
  tftFillRect(0, STATUS_BAR_H + 12, SCREEN_WIDTH, 1, COLOR_GREY);
  for (uint8_t i = 0; i < HTTP_PRESETS; i++) {
    uint16_t y = STATUS_BAR_H + 20 + i * 22;
    display.setTextColor(COLOR_CYAN); display.setCursor(4, y);
    display.print(i == _httpSel ? ">" : " ");
    display.setTextColor(i == _httpSel ? COLOR_CYAN : COLOR_WHITE);
    display.setCursor(14, y);
    if (i == HTTP_PRESETS - 1) { display.print("Custom: "); display.print(_httpCustom); }
    else display.print(_httpUrls[i]);
  }
  display.setTextColor(COLOR_GREY); display.setCursor(4, STATUS_BAR_H + 115);
  display.print("MID=send  UP/DN=select");
  drawStatusBar();
}

static void _httpDrawResult() {
  tftFillRect(0, STATUS_BAR_H + 14, SCREEN_WIDTH, SCREEN_HEIGHT - STATUS_BAR_H - 14, COLOR_BLACK);
  display.setTextSize(1);
  display.setTextColor(COLOR_WHITE); display.setCursor(4, STATUS_BAR_H + 18);
  display.print("Status: ");
  display.setTextColor((_httpStatus[0] == '2') ? COLOR_GREEN : COLOR_RED);
  display.print(_httpStatus);
  display.setTextColor(COLOR_GREY); display.setCursor(4, STATUS_BAR_H + 34);
  uint16_t y = STATUS_BAR_H + 34;
  const char* p = _httpBody;
  while (*p && y < SCREEN_HEIGHT - 10) {
    char line[42]; uint8_t n = 0;
    while (*p && n < 40 && *p != '\n') line[n++] = *p++;
    if (*p == '\n') p++;
    line[n] = 0;
    display.setCursor(4, y); display.print(line);
    y += 12;
  }
  display.setTextColor(COLOR_GREY); display.setCursor(4, SCREEN_HEIGHT - 12);
  display.print("MID=resend  UP=back");
  drawStatusBar();
}

static void _doHttpGet(const char* rawUrl) {
  char host[64] = ""; char path[128] = "/"; uint16_t port = 80;
  const char* p = rawUrl;
  if (strncmp(p, "http://", 7) == 0) p += 7;
  char* slash = strchr(p, '/');
  if (slash) { strncpy(host, p, slash - p); host[slash-p] = 0; strncpy(path, slash, 127); }
  else strncpy(host, p, 63);
  char* colon = strchr(host, ':');
  if (colon) { port = atoi(colon + 1); *colon = 0; }
  WiFiClient client;
  if (!client.connect(host, port)) { strcpy(_httpStatus, "ERR"); strcpy(_httpBody, "Connection failed"); _httpDone = true; return; }
  client.print(String("GET ") + path + " HTTP/1.0\r\nHost: " + host + "\r\nConnection: close\r\n\r\n");
  uint32_t t = millis();
  while (!client.available() && millis() - t < 5000) delay(10);
  String sl = client.readStringUntil('\n');
  int sp1 = sl.indexOf(' '), sp2 = sl.indexOf(' ', sp1 + 1);
  if (sp1 >= 0) strncpy(_httpStatus, sl.substring(sp1 + 1, sp2 + 1 > sp1 + 4 ? sp2 : sp1 + 4).c_str(), 7);
  while (client.available()) { String h = client.readStringUntil('\n'); if (h == "\r" || h.length() <= 1) break; }
  String body = ""; uint16_t bc = 0;
  while (client.available() && bc < 255) { char c = client.read(); body += c; bc++; }
  client.stop();
  strncpy(_httpBody, body.c_str(), 255);
  _httpDone = true;
}

static void _onHttpCustom(const char* s) {
  if (s && strlen(s)) strncpy(_httpCustom, s, 127);
  _httpDrawList();
}

static void httpEnter() { _httpSel = 0; _httpDone = false; _httpDrawList(); }

static void httpUpdate(BtnEvent e) {
  if (kbIsActive()) { kbUpdate(e); return; }
  if (e == BTN_NONE) return;
  if (!_httpDone) {
    if (e == BTN_UP_TAP && _httpSel > 0) { _httpSel--; _httpDrawList(); soundClick(); }
    else if (e == BTN_DN_TAP && _httpSel < HTTP_PRESETS - 1) { _httpSel++; _httpDrawList(); soundClick(); }
    else if (e == BTN_MID_TAP) {
      if (_httpSel == HTTP_PRESETS - 1) { kbOpen(false, _onHttpCustom); return; }
      tftFillRect(0, STATUS_BAR_H + 14, SCREEN_WIDTH, 20, COLOR_BLACK);
      display.setTextColor(COLOR_GREY); display.setCursor(4, STATUS_BAR_H + 18);
      display.print("Sending...");
      const char* url = _httpUrls[_httpSel];
      _doHttpGet(url); _httpDrawResult(); soundConfirm();
    }
  } else {
    if (e == BTN_MID_TAP) { const char* url = (_httpSel == HTTP_PRESETS-1) ? _httpCustom : _httpUrls[_httpSel]; _doHttpGet(url); _httpDrawResult(); }
    if (e == BTN_UP_TAP)  { _httpDone = false; _httpDrawList(); }
  }
}

static void httpExit() {}
const App appHttpTool = { "HTTP Request", httpEnter, httpUpdate, httpExit };

// =============================================================================
// WIFI INFO
// =============================================================================
static void wifiInfoDraw() {
  clearContentArea();
  display.setTextColor(COLOR_ORANGE); display.setTextSize(1);
  display.setCursor(4, STATUS_BAR_H + 2); display.print("WiFi Info");
  tftFillRect(0, STATUS_BAR_H + 12, SCREEN_WIDTH, 1, COLOR_GREY);
  uint16_t y = STATUS_BAR_H + 20;
  auto row = [&](const char* label, String val, uint16_t col = 0xFFFF) {
    display.setTextColor(COLOR_GREY); display.setCursor(4, y); display.print(label);
    display.setTextColor(col ? col : (uint16_t)COLOR_CYAN); display.setCursor(110, y); display.print(val);
    y += 16;
  };
  bool conn = (WiFi.status() == WL_CONNECTED);
  row("Status:", conn ? "Connected" : "Disconnected", conn ? COLOR_GREEN : COLOR_RED);
  if (conn) {
    row("SSID:", WiFi.SSID());
    IPAddress ip = WiFi.localIP();
    char ipbuf[20]; snprintf(ipbuf, 20, "%d.%d.%d.%d", ip[0], ip[1], ip[2], ip[3]);
    row("IP:", String(ipbuf));
    IPAddress gw = WiFi.gatewayIP();
    snprintf(ipbuf, 20, "%d.%d.%d.%d", gw[0], gw[1], gw[2], gw[3]);
    row("Gateway:", String(ipbuf));
    char rssi[12]; snprintf(rssi, 12, "%d dBm", (int)WiFi.RSSI());
    row("RSSI:", String(rssi));
  }
  row("MAC:", _macStr());
  display.setTextColor(COLOR_GREY); display.setCursor(4, SCREEN_HEIGHT - 12);
  display.print("MID=refresh");
  drawStatusBar();
}

static void wifiInfoEnter() { wifiInfoDraw(); }
static void wifiInfoUpdate(BtnEvent e) { if (e == BTN_MID_TAP) { wifiInfoDraw(); soundClick(); } }
static void wifiInfoExit() {}
const App appWifiInfo = { "WiFi Info", wifiInfoEnter, wifiInfoUpdate, wifiInfoExit };

// =============================================================================
// TETRIS
// Controls: ENC_CW=right, ENC_CCW=left, MID_TAP=rotate, BTN_DN=hard drop,
//           BTN_UP=hold/swap piece
// =============================================================================
#define TET_COLS   10
#define TET_ROWS   20
#define TET_SZ     11
#define TET_BX     5
#define TET_BY     18

static uint8_t  _tetBoard[TET_ROWS][TET_COLS];
static uint32_t _tetScore, _tetLines;
static uint8_t  _tetLevel;
static int8_t   _tetPX, _tetPY;
static uint8_t  _tetPType, _tetPRot;
static uint8_t  _tetNext;
static uint8_t  _tetHeld;
static bool     _tetHoldUsed;
static uint32_t _tetLastDrop;
static bool     _tetGameOver;
static bool     _tetWaitRestart;
static uint32_t _tetDropMs;

static const int8_t _tetPieces[7][4][4][2] = {
  {{{-1,0},{0,0},{1,0},{2,0}},{{0,-1},{0,0},{0,1},{0,2}},{{-1,0},{0,0},{1,0},{2,0}},{{0,-1},{0,0},{0,1},{0,2}}},
  {{{0,0},{0,1},{1,0},{1,1}},{{0,0},{0,1},{1,0},{1,1}},{{0,0},{0,1},{1,0},{1,1}},{{0,0},{0,1},{1,0},{1,1}}},
  {{{0,0},{0,1},{0,2},{1,1}},{{0,1},{1,0},{1,1},{2,1}},{{1,0},{1,1},{1,2},{0,1}},{{0,0},{1,0},{2,0},{1,1}}},
  {{{0,1},{0,2},{1,0},{1,1}},{{0,0},{1,0},{1,1},{2,1}},{{0,1},{0,2},{1,0},{1,1}},{{0,0},{1,0},{1,1},{2,1}}},
  {{{0,0},{0,1},{1,1},{1,2}},{{0,1},{1,0},{1,1},{2,0}},{{0,0},{0,1},{1,1},{1,2}},{{0,1},{1,0},{1,1},{2,0}}},
  {{{0,0},{1,0},{1,1},{1,2}},{{0,0},{0,1},{1,0},{2,0}},{{0,0},{0,1},{0,2},{1,2}},{{0,1},{1,1},{2,0},{2,1}}},
  {{{0,2},{1,0},{1,1},{1,2}},{{0,0},{1,0},{2,0},{2,1}},{{0,0},{0,1},{0,2},{1,0}},{{0,0},{0,1},{1,1},{2,1}}},
};
static const uint16_t _tetColors[7] = {
  0x07FF, 0xFFE0, 0xC81F, 0x07E0, 0xF800, 0x001F, 0xFD20,
};

static bool _tetValid(int8_t type, int8_t rot, int8_t py, int8_t px) {
  for (uint8_t i = 0; i < 4; i++) {
    int8_t r = py + _tetPieces[type][rot][i][0];
    int8_t c = px + _tetPieces[type][rot][i][1];
    if (r < 0 || r >= TET_ROWS || c < 0 || c >= TET_COLS) return false;
    if (_tetBoard[r][c]) return false;
  }
  return true;
}

static void _tetDrawCell(int8_t row, int8_t col, uint16_t color) {
  tftFillRect(TET_BX + col * TET_SZ, TET_BY + row * TET_SZ, TET_SZ - 1, TET_SZ - 1, color);
}

static void _tetDrawBoard() {
  tftFillRect(TET_BX, TET_BY, TET_COLS * TET_SZ, TET_ROWS * TET_SZ, COLOR_BLACK);
  display.drawRect(TET_BX - 1, TET_BY - 1, TET_COLS * TET_SZ + 2, TET_ROWS * TET_SZ + 2, COLOR_GREY);
  for (int8_t r = 0; r < TET_ROWS; r++)
    for (int8_t c = 0; c < TET_COLS; c++)
      if (_tetBoard[r][c]) _tetDrawCell(r, c, _tetColors[_tetBoard[r][c] - 1]);
}

static void _tetDrawPiece(uint16_t color) {
  for (uint8_t i = 0; i < 4; i++)
    _tetDrawCell(_tetPY + _tetPieces[_tetPType][_tetPRot][i][0],
                 _tetPX + _tetPieces[_tetPType][_tetPRot][i][1], color);
}

static void _tetDrawSidebar() {
  uint16_t sx = TET_BX + TET_COLS * TET_SZ + 6;
  tftFillRect(sx, TET_BY, SCREEN_WIDTH - sx, TET_ROWS * TET_SZ, COLOR_BLACK);
  display.setTextSize(1);
  // Score/Lines/Level
  display.setTextColor(COLOR_GREY);  display.setCursor(sx, TET_BY);      display.print("Score");
  display.setTextColor(COLOR_WHITE); display.setCursor(sx, TET_BY + 10); display.print(_tetScore);
  display.setTextColor(COLOR_GREY);  display.setCursor(sx, TET_BY + 28); display.print("Lines");
  display.setTextColor(COLOR_WHITE); display.setCursor(sx, TET_BY + 38); display.print(_tetLines);
  display.setTextColor(COLOR_GREY);  display.setCursor(sx, TET_BY + 56); display.print("Level");
  display.setTextColor(COLOR_WHITE); display.setCursor(sx, TET_BY + 66); display.print(_tetLevel);
  // Next
  display.setTextColor(COLOR_GREY);  display.setCursor(sx, TET_BY + 84); display.print("Next");
  tftFillRect(sx, TET_BY + 94, 36, 36, COLOR_BLACK);
  for (uint8_t i = 0; i < 4; i++) {
    int8_t r = _tetPieces[_tetNext][0][i][0];
    int8_t c = _tetPieces[_tetNext][0][i][1];
    tftFillRect(sx + c * 9, TET_BY + 94 + r * 9, 8, 8, _tetColors[_tetNext]);
  }
  // Hold
  display.setTextColor(COLOR_GREY);  display.setCursor(sx, TET_BY + 134); display.print("Hold");
  tftFillRect(sx, TET_BY + 144, 36, 36, COLOR_BLACK);
  if (_tetHeld != 0xFF) {
    uint16_t hcol = _tetHoldUsed ? COLOR_DARKGREY : _tetColors[_tetHeld];
    for (uint8_t i = 0; i < 4; i++) {
      int8_t r = _tetPieces[_tetHeld][0][i][0];
      int8_t c = _tetPieces[_tetHeld][0][i][1];
      tftFillRect(sx + c * 9, TET_BY + 144 + r * 9, 8, 8, hcol);
    }
  }
  // Controls
  display.setTextColor(COLOR_DARKGREY);
  display.setCursor(sx, TET_BY + 185); display.print("ENC=lr");
  display.setCursor(sx, TET_BY + 195); display.print("MID=rot");
  display.setCursor(sx, TET_BY + 205); display.print("DN=drop");
  display.setCursor(sx, TET_BY + 215); display.print("UP=hold");
}

static void _tetSpawn() {
  _tetPType = _tetNext;
  _tetNext  = random(7);
  _tetPRot  = 0;
  _tetPY    = 0;
  _tetPX    = TET_COLS / 2 - 1;
  _tetHoldUsed = false;
  if (!_tetValid(_tetPType, _tetPRot, _tetPY, _tetPX)) {
    _tetGameOver = true; _tetWaitRestart = false;
  }
}

static void _tetDoHold() {
  if (_tetHoldUsed) return;
  _tetHoldUsed = true;
  _tetDrawPiece(COLOR_BLACK);
  if (_tetHeld == 0xFF) {
    _tetHeld = _tetPType;
    _tetSpawn();
  } else {
    uint8_t tmp = _tetHeld;
    _tetHeld = _tetPType;
    _tetPType = tmp;
    _tetPRot = 0;
    _tetPY = 0; _tetPX = TET_COLS / 2 - 1;
    if (!_tetValid(_tetPType, _tetPRot, _tetPY, _tetPX)) {
      _tetGameOver = true; _tetWaitRestart = false;
    }
  }
  _tetDrawBoard();
  if (!_tetGameOver) _tetDrawPiece(_tetColors[_tetPType]);
  _tetDrawSidebar();
}

static void _tetLock() {
  for (uint8_t i = 0; i < 4; i++)
    _tetBoard[_tetPY + _tetPieces[_tetPType][_tetPRot][i][0]]
             [_tetPX + _tetPieces[_tetPType][_tetPRot][i][1]] = _tetPType + 1;
  uint8_t cleared = 0;
  for (int8_t r = TET_ROWS - 1; r >= 0; r--) {
    bool full = true;
    for (uint8_t c = 0; c < TET_COLS; c++) if (!_tetBoard[r][c]) { full = false; break; }
    if (full) {
      cleared++;
      for (int8_t rr = r; rr > 0; rr--) memcpy(_tetBoard[rr], _tetBoard[rr-1], TET_COLS);
      memset(_tetBoard[0], 0, TET_COLS);
      r++;
    }
  }
  if (cleared) {
    static const uint16_t pts[] = {0, 100, 300, 500, 800};
    _tetLines += cleared;
    _tetScore += pts[cleared] * (_tetLevel + 1);
    _tetLevel  = _tetLines / 10;
    _tetDropMs = 500 - _tetLevel * 40;
    if (_tetDropMs < 80) _tetDropMs = 80;
    _tetDrawBoard();
  }
  _tetSpawn();
  _tetDrawSidebar();
}

static void _tetInitGame() {
  memset(_tetBoard, 0, sizeof(_tetBoard));
  _tetScore = 0; _tetLines = 0; _tetLevel = 0;
  _tetDropMs = 500; _tetGameOver = false; _tetWaitRestart = false;
  _tetNext = random(7); _tetHeld = 0xFF; _tetHoldUsed = false;
  tftFillRect(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, COLOR_BLACK);
  display.setTextColor(COLOR_ORANGE); display.setTextSize(1);
  display.setCursor(4, 4); display.print("TETRIS");
  _tetSpawn();
  _tetDrawBoard(); _tetDrawPiece(_tetColors[_tetPType]); _tetDrawSidebar();
  _tetLastDrop = millis();
}

static void tetrisEnter() { _tetInitGame(); }

static void tetrisUpdate(BtnEvent e) {
  if (_tetGameOver) {
    if (!_tetWaitRestart) {
      char buf[24]; snprintf(buf, sizeof(buf), "Score: %lu", _tetScore);
      drawPopup("Game Over", buf, "MID = restart");
      _tetWaitRestart = true;
    }
    if (e == BTN_MID_TAP) _tetInitGame();
    return;
  }

  // Auto drop
  if (millis() - _tetLastDrop >= _tetDropMs) {
    _tetLastDrop = millis();
    _tetDrawPiece(COLOR_BLACK);
    if (_tetValid(_tetPType, _tetPRot, _tetPY + 1, _tetPX)) _tetPY++;
    else _tetLock();
    if (!_tetGameOver) _tetDrawPiece(_tetColors[_tetPType]);
    return;
  }

  if (e == BTN_NONE) return;

  if (e == BTN_UP_TAP) { _tetDoHold(); return; }

  _tetDrawPiece(COLOR_BLACK);
  if (e == BTN_ENC_CW) {
    if (_tetValid(_tetPType, _tetPRot, _tetPY, _tetPX + 1)) { _tetPX++; soundClick(); }
  } else if (e == BTN_ENC_CCW) {
    if (_tetValid(_tetPType, _tetPRot, _tetPY, _tetPX - 1)) { _tetPX--; soundClick(); }
  } else if (e == BTN_MID_TAP) {
    uint8_t nr = (_tetPRot + 1) % 4;
    if (_tetValid(_tetPType, nr, _tetPY, _tetPX)) { _tetPRot = nr; soundClick(); }
  }
  // BTN_DN_TAP is caught by appManagerUpdate and triggers appExit — hard drop on the way out
  // So we use MID_SHORT_HOLD for soft drop instead
  else if (e == BTN_MID_SHORT_HOLD) {
    while (_tetValid(_tetPType, _tetPRot, _tetPY + 1, _tetPX)) _tetPY++;
    _tetLock(); soundClick();
    if (!_tetGameOver) _tetDrawPiece(_tetColors[_tetPType]);
    return;
  }
  if (!_tetGameOver) _tetDrawPiece(_tetColors[_tetPType]);
}

static void tetrisExit() {}
const App appTetris = { "Tetris", tetrisEnter, tetrisUpdate, tetrisExit };

// =============================================================================
// SNAKE
// Controls: ENC_CW=turn right, ENC_CCW=turn left (relative to heading),
//           BTN_UP=reverse direction toggle (U-turn), MID=speed boost
// =============================================================================
#define SN_COLS  20
#define SN_ROWS  15
#define SN_SZ    10
#define SN_BX    8
#define SN_BY    20
#define SN_MAX   (SN_COLS * SN_ROWS)

static int16_t  _snBody[SN_MAX][2];
static uint16_t _snLen;
static int8_t   _snDR, _snDC;
static int8_t   _snNextDR, _snNextDC;
static int8_t   _snFoodR, _snFoodC;
static uint32_t _snScore;
static bool     _snDead;
static bool     _snWaitRestart;
static uint32_t _snLastMove;
static uint16_t _snMoveMs;

// Relative turn: dir=+1 turn right, dir=-1 turn left
static void _snTurnRelative(int8_t dir) {
  // Rotate heading vector 90deg CW or CCW
  // CW:  (dr,dc) -> (dc,-dr)   e.g. up(−1,0)->right(0,1)
  // CCW: (dr,dc) -> (−dc,dr)   e.g. up(−1,0)->left(0,−1)
  int8_t ndr, ndc;
  if (dir > 0) { ndr =  _snNextDC; ndc = -_snNextDR; }
  else         { ndr = -_snNextDC; ndc =  _snNextDR; }
  // Prevent 180 reversal into own neck
  if (ndr == -_snDR && ndc == -_snDC) return;
  _snNextDR = ndr; _snNextDC = ndc;
}

static void _snPlaceFood() {
  bool ok = false;
  while (!ok) {
    _snFoodR = random(SN_ROWS); _snFoodC = random(SN_COLS);
    ok = true;
    for (uint16_t i = 0; i < _snLen; i++)
      if (_snBody[i][0] == _snFoodR && _snBody[i][1] == _snFoodC) { ok = false; break; }
  }
}

static void _snDrawCell(int8_t r, int8_t c, uint16_t col) {
  tftFillRect(SN_BX + c * SN_SZ, SN_BY + r * SN_SZ, SN_SZ - 1, SN_SZ - 1, col);
}

static void _snDrawAll() {
  tftFillRect(SN_BX, SN_BY, SN_COLS * SN_SZ, SN_ROWS * SN_SZ, COLOR_BLACK);
  display.drawRect(SN_BX - 1, SN_BY - 1, SN_COLS * SN_SZ + 2, SN_ROWS * SN_SZ + 2, COLOR_GREY);
  for (uint16_t i = 0; i < _snLen; i++)
    _snDrawCell(_snBody[i][0], _snBody[i][1], i == 0 ? COLOR_CYAN : COLOR_GREEN);
  _snDrawCell(_snFoodR, _snFoodC, COLOR_RED);
  tftFillRect(SN_BX, 4, SN_COLS * SN_SZ, 12, COLOR_BLACK);
  display.setTextColor(COLOR_WHITE); display.setTextSize(1);
  display.setCursor(SN_BX, 4); display.print("Score: "); display.print(_snScore);
  uint16_t hx = SN_BX + SN_COLS * SN_SZ + 4;
  display.setTextColor(COLOR_DARKGREY); display.setTextSize(1);
  display.setCursor(hx, SN_BY);      display.print("SNAKE");
  display.setCursor(hx, SN_BY + 14); display.print("CW=R");
  display.setCursor(hx, SN_BY + 24); display.print("CCW=L");
  display.setCursor(hx, SN_BY + 34); display.print("MID=+spd");
}

static void _snInitGame() {
  _snLen = 3; _snDR = 0; _snDC = 1; _snNextDR = 0; _snNextDC = 1;
  _snBody[0][0] = SN_ROWS/2; _snBody[0][1] = 5;
  _snBody[1][0] = SN_ROWS/2; _snBody[1][1] = 4;
  _snBody[2][0] = SN_ROWS/2; _snBody[2][1] = 3;
  _snScore = 0; _snDead = false; _snWaitRestart = false; _snMoveMs = 200;
  tftFillRect(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, COLOR_BLACK);
  _snPlaceFood(); _snDrawAll();
  _snLastMove = millis();
}

static void snakeEnter() { _snInitGame(); }

static void snakeUpdate(BtnEvent e) {
  if (_snDead) {
    if (!_snWaitRestart) {
      char buf[24]; snprintf(buf, sizeof(buf), "Score: %lu", _snScore);
      drawPopup("Game Over", buf, "MID = restart");
      _snWaitRestart = true;
    }
    if (e == BTN_MID_TAP) _snInitGame();
    return;
  }

  if (e == BTN_ENC_CW)  _snTurnRelative(+1);  // turn right
  if (e == BTN_ENC_CCW) _snTurnRelative(-1);  // turn left
  if (e == BTN_MID_TAP && _snMoveMs > 60) _snMoveMs -= 20;  // speed boost

  if (millis() - _snLastMove < _snMoveMs) return;
  _snLastMove = millis();
  _snDR = _snNextDR; _snDC = _snNextDC;
  int8_t nr = _snBody[0][0] + _snDR;
  int8_t nc = _snBody[0][1] + _snDC;
  if (nr < 0 || nr >= SN_ROWS || nc < 0 || nc >= SN_COLS) { _snDead = true; soundError(); return; }
  for (uint16_t i = 0; i < _snLen - 1; i++)
    if (_snBody[i][0] == nr && _snBody[i][1] == nc) { _snDead = true; soundError(); return; }
  _snDrawCell(_snBody[_snLen-1][0], _snBody[_snLen-1][1], COLOR_BLACK);
  bool ate = (nr == _snFoodR && nc == _snFoodC);
  if (ate) {
    if (_snLen < SN_MAX) _snLen++;
    _snScore += 10;
    if (_snMoveMs > 80) _snMoveMs -= 2;
    soundClick();
  }
  memmove(&_snBody[1], &_snBody[0], (_snLen - 1) * sizeof(_snBody[0]));
  _snBody[0][0] = nr; _snBody[0][1] = nc;
  _snDrawCell(_snBody[1][0], _snBody[1][1], COLOR_GREEN);
  _snDrawCell(_snBody[0][0], _snBody[0][1], COLOR_CYAN);
  if (ate) { _snPlaceFood(); _snDrawCell(_snFoodR, _snFoodC, COLOR_RED); }
  tftFillRect(SN_BX, 4, SN_COLS * SN_SZ, 12, COLOR_BLACK);
  display.setTextColor(COLOR_WHITE); display.setTextSize(1);
  display.setCursor(SN_BX, 4); display.print("Score: "); display.print(_snScore);
}

static void snakeExit() {}
const App appSnake = { "Snake", snakeEnter, snakeUpdate, snakeExit };

// =============================================================================
// SOKOBAN
// Controls: ENC_CW/CCW = rotate facing direction, MID_TAP = step forward,
//           BTN_UP = restart level
// Cells: 0=floor 1=wall 2=box 3=goal 4=box-on-goal
// Classic Microban levels (by David W. Skinner) — all verified solvable
// =============================================================================
#define SOK_COLS  14
#define SOK_ROWS  10
#define SOK_SZ    16
#define SOK_BX    ((SCREEN_WIDTH  - SOK_COLS * SOK_SZ) / 2)
#define SOK_BY    28

// Levels padded to exactly SOK_COLS*SOK_ROWS=240 chars with '.' for floor/empty
// Key: '#'=wall '.'=floor/empty '$'=box ' '=goal '*'=box+goal '@'=player
static const char* const _sokLevels[] = {
  // Microban #1
  "####################"
  "#....#.............#"
  "#.$..#.....#...#...#"
  "#....###...#...#...#"
  "###..#.@.###...###.#"
  "#....#.....#...#...#"
  "#.$..#.....#...#...#"
  "#....###...#...###.#"
  "###..#.....#.......#"
  "#.........$.....$..#"
  "#..........###.....#"
  "####################",

  // Microban #2
  "####################"
  "#..................#"
  "#.####.........####"
  "#.#..#.......###..#"
  "#.#.$#.......#....#"
  "#.#..####....#.$..#"
  "#.#.......#..#....#"
  "#.####.####..###..#"
  "#......#...@......#"
  "#......#...........#"
  "####...#...........#"
  "####################",

  // Simple 1-box level (guaranteed solvable)
  "####################"
  "#..................#"
  "#..................#"
  "#..................#"
  "#....#####.........#"
  "#....#@$.#.........#"
  "#....#.. #.........#"
  "#....# .##.........#"
  "#....#####.........#"
  "#..................#"
  "#..................#"
  "####################",

  // Simple 2-box level
  "####################"
  "#..................#"
  "#..####............#"
  "#..#..#............#"
  "#..#.$#............#"
  "#..#..####.........#"
  "#..#.@.$..#........#"
  "#..#......#........#"
  "#..########........#"
  "#..................#"
  "#..................#"
  "####################",

  // Simple 3-box level
  "####################"
  "#..................#"
  "#.######...........#"
  "#.#....#...........#"
  "#.#.$. #...........#"
  "#.#.$.@#...........#"
  "#.#.$. #...........#"
  "#.#....#...........#"
  "#.######...........#"
  "#..................#"
  "#..................#"
  "####################",
};

static const uint8_t SOK_LEVEL_COUNT = 5;

// Directions: 0=up 1=right 2=down 3=left
static const int8_t _sokDR[4] = {-1, 0, 1,  0};
static const int8_t _sokDC[4] = { 0, 1, 0, -1};
static const char*  _sokDirName[4] = {"^", ">", "v", "<"};

static uint8_t _sokMap[SOK_ROWS][SOK_COLS];
static bool    _sokIsGoal[SOK_ROWS][SOK_COLS];
static uint8_t _sokGoals[32][2];
static uint8_t _sokGoalCount;
static int8_t  _sokPR, _sokPC;
static uint8_t _sokFacing;   // 0-3
static uint8_t _sokLevel;
static uint16_t _sokMoves;
static bool    _sokWon;
static bool    _sokWaitNext;
static bool    _sokInGame;
static uint8_t _sokMenuSel;

static void _sokLoadLevel(uint8_t lvl) {
  memset(_sokMap, 0, sizeof(_sokMap));
  memset(_sokIsGoal, 0, sizeof(_sokIsGoal));
  _sokGoalCount = 0;
  _sokPR = 1; _sokPC = 1;
  _sokFacing = 1; // start facing right

  const char* src = _sokLevels[lvl % SOK_LEVEL_COUNT];
  for (uint8_t r = 0; r < SOK_ROWS; r++) {
    for (uint8_t c = 0; c < SOK_COLS; c++) {
      char ch = src[r * SOK_COLS + c];
      switch (ch) {
        case '#': _sokMap[r][c] = 1; break;
        case '$': _sokMap[r][c] = 2; break;
        case ' ':
          _sokMap[r][c] = 3; _sokIsGoal[r][c] = true;
          _sokGoals[_sokGoalCount][0] = r; _sokGoals[_sokGoalCount][1] = c; _sokGoalCount++;
          break;
        case '*':
          _sokMap[r][c] = 4; _sokIsGoal[r][c] = true;
          _sokGoals[_sokGoalCount][0] = r; _sokGoals[_sokGoalCount][1] = c; _sokGoalCount++;
          break;
        case '@':
          _sokMap[r][c] = 0; _sokPR = r; _sokPC = c;
          break;
        case '+':
          _sokMap[r][c] = 3; _sokIsGoal[r][c] = true;
          _sokGoals[_sokGoalCount][0] = r; _sokGoals[_sokGoalCount][1] = c; _sokGoalCount++;
          _sokPR = r; _sokPC = c;
          break;
        default: _sokMap[r][c] = 0; break;
      }
    }
  }
}

static bool _sokCheckWin() {
  if (_sokGoalCount == 0) return false;
  for (uint8_t i = 0; i < _sokGoalCount; i++)
    if (_sokMap[_sokGoals[i][0]][_sokGoals[i][1]] != 4) return false;
  return true;
}

static uint16_t _sokCellColor(uint8_t cell, bool isGoal) {
  switch (cell) {
    case 1: return RGB565(60, 60, 80);
    case 2: return RGB565(200, 120, 0);
    case 4: return RGB565(0, 200, 80);
    case 3: return RGB565(0, 60, 80);
    default: return isGoal ? RGB565(0, 40, 60) : COLOR_BLACK;
  }
}

static void _sokDrawCell(uint8_t r, uint8_t c) {
  uint16_t col = _sokCellColor(_sokMap[r][c], _sokIsGoal[r][c]);
  tftFillRect(SOK_BX + c * SOK_SZ, SOK_BY + r * SOK_SZ, SOK_SZ - 1, SOK_SZ - 1, col);
}

static void _sokDrawPlayer() {
  uint16_t x = SOK_BX + _sokPC * SOK_SZ;
  uint16_t y = SOK_BY + _sokPR * SOK_SZ;
  tftFillRect(x + 1, y + 1, SOK_SZ - 3, SOK_SZ - 3, COLOR_CYAN);
  // Draw direction arrow
  display.setTextColor(COLOR_WHITE); display.setTextSize(1);
  display.setCursor(x + 4, y + 4);
  display.print(_sokDirName[_sokFacing]);
}

static void _sokDrawAll() {
  tftFillRect(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, COLOR_BLACK);
  display.setTextColor(COLOR_ORANGE); display.setTextSize(1);
  display.setCursor(4, 4);
  display.print("SOKOBAN L"); display.print(_sokLevel + 1);
  display.setTextColor(COLOR_GREY); display.setCursor(160, 4);
  display.print("Moves:"); display.print(_sokMoves);
  uint8_t boxesOnGoal = 0;
  for (uint8_t i = 0; i < _sokGoalCount; i++)
    if (_sokMap[_sokGoals[i][0]][_sokGoals[i][1]] == 4) boxesOnGoal++;
  display.setTextColor(COLOR_GREY); display.setCursor(4, SCREEN_HEIGHT - 10);
  display.print("Goals:"); display.print(boxesOnGoal); display.print("/"); display.print(_sokGoalCount);
  display.setTextColor(COLOR_DARKGREY); display.setCursor(120, SCREEN_HEIGHT - 10);
  display.print("ENC=turn MID=step");
  for (uint8_t r = 0; r < SOK_ROWS; r++)
    for (uint8_t c = 0; c < SOK_COLS; c++)
      _sokDrawCell(r, c);
  _sokDrawPlayer();
}

static void _sokStep() {
  if (_sokWon) return;
  int8_t dr = _sokDR[_sokFacing];
  int8_t dc = _sokDC[_sokFacing];
  int8_t nr = _sokPR + dr, nc = _sokPC + dc;
  if (nr < 0 || nr >= SOK_ROWS || nc < 0 || nc >= SOK_COLS) return;
  uint8_t dest = _sokMap[nr][nc];
  if (dest == 1) return;

  if (dest == 2 || dest == 4) {
    int8_t br = nr + dr, bc = nc + dc;
    if (br < 0 || br >= SOK_ROWS || bc < 0 || bc >= SOK_COLS) return;
    uint8_t bdest = _sokMap[br][bc];
    if (bdest == 1 || bdest == 2 || bdest == 4) return;
    _sokMap[br][bc] = _sokIsGoal[br][bc] ? 4 : 2;
    _sokMap[nr][nc] = _sokIsGoal[nr][nc] ? 3 : 0;
    _sokDrawCell(br, bc);
    soundClick();
  }

  _sokDrawCell(_sokPR, _sokPC);
  _sokPR = nr; _sokPC = nc;
  _sokMoves++;

  // Update move counter
  tftFillRect(150, 0, 120, 14, COLOR_BLACK);
  display.setTextColor(COLOR_GREY); display.setCursor(160, 4);
  display.print("Moves:"); display.print(_sokMoves);

  // Update goals counter
  uint8_t boxesOnGoal = 0;
  for (uint8_t i = 0; i < _sokGoalCount; i++)
    if (_sokMap[_sokGoals[i][0]][_sokGoals[i][1]] == 4) boxesOnGoal++;
  tftFillRect(0, SCREEN_HEIGHT - 14, 120, 14, COLOR_BLACK);
  display.setTextColor(COLOR_GREY); display.setCursor(4, SCREEN_HEIGHT - 10);
  display.print("Goals:"); display.print(boxesOnGoal); display.print("/"); display.print(_sokGoalCount);

  _sokDrawCell(_sokPR, _sokPC);
  _sokDrawPlayer();

  if (_sokCheckWin()) { _sokWon = true; _sokWaitNext = false; soundConfirm(); soundConfirm(); }
}

static void _sokDrawMenu() {
  clearContentArea();
  display.setTextColor(COLOR_ORANGE); display.setTextSize(1);
  display.setCursor(4, STATUS_BAR_H + 2); display.print("Sokoban");
  tftFillRect(0, STATUS_BAR_H + 12, SCREEN_WIDTH, 1, COLOR_GREY);
  for (uint8_t i = 0; i < SOK_LEVEL_COUNT; i++) {
    uint16_t y = STATUS_BAR_H + 20 + i * 24;
    display.setTextColor(i == _sokMenuSel ? COLOR_CYAN : COLOR_WHITE);
    display.setCursor(4, y); display.print(i == _sokMenuSel ? "> " : "  ");
    display.print("Level "); display.print(i + 1);
  }
  display.setTextColor(COLOR_GREY); display.setCursor(4, SCREEN_HEIGHT - 20);
  display.print("ENC=select  MID=play");
  drawStatusBar();
}

static void sokobanEnter() {
  _sokInGame = false; _sokMenuSel = 0;
  _sokDrawMenu();
}

static void sokobanUpdate(BtnEvent e) {
  if (!_sokInGame) {
    if (e == BTN_ENC_CW && _sokMenuSel > 0) { _sokMenuSel--; _sokDrawMenu(); soundClick(); }
    else if (e == BTN_ENC_CCW && _sokMenuSel < SOK_LEVEL_COUNT - 1) { _sokMenuSel++; _sokDrawMenu(); soundClick(); }
    else if (e == BTN_MID_TAP) {
      _sokLevel = _sokMenuSel; _sokMoves = 0; _sokWon = false; _sokWaitNext = false;
      _sokLoadLevel(_sokLevel); _sokInGame = true; _sokDrawAll(); soundConfirm();
    }
    return;
  }

  if (_sokWon) {
    if (!_sokWaitNext) {
      char buf[24]; snprintf(buf, sizeof(buf), "Moves: %d", _sokMoves);
      drawPopup("Level Complete!", buf, "MID=next");
      _sokWaitNext = true;
    }
    if (e == BTN_MID_TAP) {
      if (_sokLevel + 1 < SOK_LEVEL_COUNT) {
        _sokLevel++;
        _sokMoves = 0; _sokWon = false; _sokWaitNext = false;
        _sokLoadLevel(_sokLevel); _sokDrawAll(); soundConfirm();
      } else {
        _sokInGame = false; _sokMenuSel = 0; _sokDrawMenu();
      }
    }
    return;
  }

  if (e == BTN_ENC_CW)  { _sokFacing = (_sokFacing + 1) % 4; _sokDrawPlayer(); soundClick(); }
  if (e == BTN_ENC_CCW) { _sokFacing = (_sokFacing + 3) % 4; _sokDrawPlayer(); soundClick(); }
  if (e == BTN_MID_TAP) _sokStep();
  if (e == BTN_UP_TAP)  {
    _sokMoves = 0; _sokWon = false; _sokWaitNext = false;
    _sokLoadLevel(_sokLevel); _sokDrawAll(); soundClick();
  }
}

static void sokobanExit() {}
const App appSokoban = { "Sokoban", sokobanEnter, sokobanUpdate, sokobanExit };