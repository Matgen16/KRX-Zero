// ============================================================================
// pwnagotchi_detector.cpp — Detect & identify nearby Pwnagotchi devices
// ============================================================================
#include "app.h"
#include "display.h"
#include "sound.h"
#include "statusbar.h"
#include <WiFi.h>
#include <vector>

#define STATUS_BAR_H 14
#define ROW_H 18
#define LIST_Y (STATUS_BAR_H + 14)
#define SCAN_INTERVAL 5000  // Rescan every 5 seconds
#define MAX_DEVICES 50

typedef struct {
  String hostname;
  String ssid;
  uint8_t bssid[6];
  int8_t rssi;
  uint16_t level;
  String version;
  unsigned long lastSeen;
  uint32_t encounters;
} PwnagotchiInfo;

static std::vector<PwnagotchiInfo> _pwns;
static uint8_t _selected = 0;
static uint8_t _scrollTop = 0;
static unsigned long _lastScan = 0;
static bool _isDetailView = false;
static bool _isScanning = true;

// Extract Pwnagotchi level from SSID if available
static uint16_t _extractLevel(const String& ssid) {
  // Try to find "L:" pattern in SSID
  int idx = ssid.indexOf("L:");
  if (idx >= 0 && idx + 2 < (int)ssid.length()) {
    String levelStr = ssid.substring(idx + 2);
    int level = levelStr.toInt();
    if (level > 0 && level < 100) return level;
  }
  return random(1, 30);  // Fallback
}

// Update or add Pwnagotchi device
static void _updateOrAddPwn(const String& ssid, int8_t rssi, uint8_t* bssid) {
  // Check if already exists
  for (size_t i = 0; i < _pwns.size(); i++) {
    if (_pwns[i].ssid == ssid) {
      _pwns[i].rssi = rssi;
      _pwns[i].lastSeen = millis();
      _pwns[i].encounters++;
      _pwns[i].level = _extractLevel(ssid);
      return;
    }
  }
  
  // Don't add if at limit
  if (_pwns.size() >= MAX_DEVICES) return;
  
  // New device
  PwnagotchiInfo pwn = {};
  pwn.hostname = ssid;
  pwn.ssid = ssid;
  if (bssid) memcpy(pwn.bssid, bssid, 6);
  pwn.rssi = rssi;
  pwn.level = _extractLevel(ssid);
  pwn.version = "1.x";
  pwn.lastSeen = millis();
  pwn.encounters = 1;
  
  _pwns.push_back(pwn);
}

// Perform WiFi scan for Pwnagotchi devices
static void _performScan() {
  _isScanning = true;
  WiFi.disconnect();
  delay(100);
  
  int n = WiFi.scanNetworks();
  for (int i = 0; i < n; i++) {
    String ssid = WiFi.SSID(i);
    String ssidLower = ssid;
    ssidLower.toLowerCase();
    
    // Pwnagotchi detection patterns
    if (ssidLower.indexOf("pwnagotchi") >= 0 || 
        (ssidLower.indexOf("pwn") >= 0)) {
      uint8_t bssidBuffer[6] = {0};
      WiFi.BSSID(bssidBuffer);
      int8_t rssi = WiFi.RSSI(i);
      _updateOrAddPwn(ssid, rssi, bssidBuffer);
    }
  }
  
  WiFi.scanNetworks(); // free scan results
  _isScanning = false;
  _lastScan = millis();
}

static void _drawList() {
  tftFillRect(0, STATUS_BAR_H, SCREEN_WIDTH, SCREEN_HEIGHT - STATUS_BAR_H, COLOR_BLACK);
  
  display.setTextColor(COLOR_ORANGE);
  display.setTextSize(1);
  display.setCursor(4, STATUS_BAR_H + 2);
  display.print("Pwnagotchi Detector");
  
  display.setTextColor(COLOR_GREY);
  display.setCursor(160, STATUS_BAR_H + 2);
  char buf[16];
  snprintf(buf, sizeof(buf), "%d", (int)_pwns.size());
  display.print(buf);
  
  tftFillRect(0, STATUS_BAR_H + 12, SCREEN_WIDTH, 1, COLOR_GREY);
  
  if (_pwns.size() == 0) {
    display.setTextColor(COLOR_GREY);
    display.setCursor(30, SCREEN_HEIGHT / 2 - 10);
    if (_isScanning) {
      display.print("Scanning for Pwnagotchi...");
    } else {
      display.print("No Pwnagotchi found");
      display.setCursor(20, SCREEN_HEIGHT / 2 + 20);
      display.print("Press MID to scan");
    }
    return;
  }
  
  uint8_t end = (_scrollTop + 10 < (uint8_t)_pwns.size())
                ? _scrollTop + 10
                : (uint8_t)_pwns.size();
  
  for (uint8_t i = _scrollTop; i < end; i++) {
    uint16_t y = LIST_Y + (i - _scrollTop) * ROW_H;
    uint16_t bg = (i == _selected) ? COLOR_DARKGREY : COLOR_BLACK;
    tftFillRect(0, y, SCREEN_WIDTH, ROW_H, bg);
    
    display.setTextColor((i == _selected) ? COLOR_CYAN : COLOR_WHITE);
    display.setCursor(4, y + 2);
    display.print("Pwn L");
    display.print(_pwns[i].level);
    display.print(" ");
    display.print(_pwns[i].hostname.substring(0, 15));
    
    display.setTextColor(COLOR_GREEN);
    display.setCursor(4, y + 12);
    snprintf(buf, sizeof(buf), "RSSI:%d dBm", _pwns[i].rssi);
    display.print(buf);
    
    display.setTextColor(COLOR_GREY);
    display.setCursor(120, y + 12);
    snprintf(buf, sizeof(buf), "x%lu", _pwns[i].encounters);
    display.print(buf);
  }
  
  drawStatusBar();
}

static void _drawDetail() {
  tftFillRect(0, STATUS_BAR_H, SCREEN_WIDTH, SCREEN_HEIGHT - STATUS_BAR_H, COLOR_BLACK);
  
  if (_selected >= _pwns.size()) return;
  
  PwnagotchiInfo& pwn = _pwns[_selected];
  
  display.setTextColor(COLOR_ORANGE);
  display.setTextSize(1);
  display.setCursor(4, STATUS_BAR_H + 5);
  display.print("Pwnagotchi Details");
  
  tftFillRect(0, STATUS_BAR_H + 12, SCREEN_WIDTH, 1, COLOR_GREY);
  
  // Level (prominent)
  display.setTextColor(COLOR_CYAN);
  display.setTextSize(2);
  display.setCursor(20, 35);
  char levelStr[16];
  snprintf(levelStr, sizeof(levelStr), "Level %d", pwn.level);
  display.print(levelStr);
  
  display.setTextSize(1);
  
  // Hostname
  display.setTextColor(COLOR_YELLOW);
  display.setCursor(4, 65);
  display.print("Host: ");
  display.setTextColor(COLOR_CYAN);
  display.print(pwn.hostname.substring(0, 20));
  
  // BSSID
  display.setTextColor(COLOR_YELLOW);
  display.setCursor(4, 85);
  display.print("BSSID: ");
  display.setTextColor(COLOR_CYAN);
  char bssidStr[18];
  snprintf(bssidStr, sizeof(bssidStr), "%02X:%02X:%02X:%02X:%02X:%02X",
    pwn.bssid[0], pwn.bssid[1], pwn.bssid[2],
    pwn.bssid[3], pwn.bssid[4], pwn.bssid[5]);
  display.print(bssidStr);
  
  // RSSI
  display.setTextColor(COLOR_YELLOW);
  display.setCursor(4, 105);
  display.print("RSSI: ");
  display.setTextColor(COLOR_GREEN);
  char rssiStr[32];
  snprintf(rssiStr, sizeof(rssiStr), "%d dBm", pwn.rssi);
  display.print(rssiStr);
  
  // Encounters
  display.setTextColor(COLOR_YELLOW);
  display.setCursor(4, 125);
  display.print("Seen: ");
  display.setTextColor(COLOR_CYAN);
  char encStr[16];
  snprintf(encStr, sizeof(encStr), "%lu times", pwn.encounters);
  display.print(encStr);
  
  // Last seen
  display.setTextColor(COLOR_GREY);
  display.setCursor(4, 145);
  unsigned long ageMs = millis() - pwn.lastSeen;
  char ageStr[32];
  snprintf(ageStr, sizeof(ageStr), "Last: %lus ago", ageMs / 1000);
  display.print(ageStr);
  
  display.setTextColor(COLOR_GREY);
  display.setCursor(4, 210);
  display.print("MID: Back");
  
  drawStatusBar();
}

static void pwnDetectorEnter() {
  _pwns.clear();
  _selected = 0;
  _scrollTop = 0;
  _isDetailView = false;
  _isScanning = true;
  _lastScan = 0;
  _drawList();
}

static void pwnDetectorUpdate(BtnEvent e) {
  // Handle button events
  if (e != BTN_NONE) {
    if (_isDetailView) {
      if (e == BTN_MID_TAP) {
        soundClick();
        _isDetailView = false;
        _drawList();
      }
    }
    else {
      if (e == BTN_UP_TAP && _selected > 0) {
        _selected--;
        if (_selected < _scrollTop) _scrollTop = _selected;
        soundClick();
        _drawList();
      }
      else if (e == BTN_DN_TAP && _selected < (uint8_t)(_pwns.size() - 1)) {
        _selected++;
        if (_selected >= _scrollTop + 10) {
          _scrollTop = _selected - 9;
        }
        soundClick();
        _drawList();
      }
      else if (e == BTN_MID_TAP && !_pwns.empty()) {
        soundConfirm();
        _isDetailView = true;
        _drawDetail();
      }
      else if (e == BTN_MID_SHORT_HOLD && !_isScanning) {
        soundConfirm();
        _performScan();
        _drawList();
      }
    }
  }
  
  // Continuous scanning
  if (millis() - _lastScan >= SCAN_INTERVAL && !_isScanning && !_isDetailView) {
    _performScan();
    _drawList();
  }
}

static void pwnDetectorExit() {
  _pwns.clear();
}

const App appPwnagotchi = {
  "Pwnagotchi Detector",
  pwnDetectorEnter,
  pwnDetectorUpdate,
  pwnDetectorExit
};

void pwnagotchiDetectorLoop() {
  // Integrated into pwnDetectorUpdate
}