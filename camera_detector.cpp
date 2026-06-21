// ============================================================================
// camera_detector.cpp — Continuous wireless camera detection via fingerprinting
// ============================================================================
#include "app.h"
#include "display.h"
#include "sound.h"
#include "statusbar.h"
#include <WiFi.h>
#include <wifi_conf.h>
#include <wifi_util.h>
#include <wifi_structures.h>
#include <vector>

#define STATUS_BAR_H 14
#define ROW_H 18
#define LIST_Y (STATUS_BAR_H + 14)
#define VISIBLE_ROWS 10
#define SCAN_INTERVAL 5000  // Rescan every 5 seconds
#define MAX_DEVICES 100

typedef struct {
  uint8_t bssid[6];
  String ssid;
  String brand;
  int8_t rssi;
  uint8_t channel;
  unsigned long lastSeen;
} CameraInfo;

static std::vector<CameraInfo> _detectedCams;
static uint8_t _selected = 0;
static uint8_t _scrollTop = 0;
static unsigned long _lastScan = 0;
static bool _isDetailView = false;
static bool _isScanning = true;

// Camera brand database
static const struct {
  const char* keyword;
  const char* brand;
} CAMERA_BRANDS[] = {
  {"ring", "Ring"},
  {"wyze", "Wyze"},
  {"nest", "Nest"},
  {"arlo", "Arlo"},
  {"cam", "Generic"},
  {"webcam", "WebCam"},
  {"ipcam", "IPCam"},
  {"security", "Security"},
};

static String _detectCameraBrand(const String& ssid) {
  String ssidLower = ssid;
  ssidLower.toLowerCase();
  
  for (size_t i = 0; i < sizeof(CAMERA_BRANDS) / sizeof(CAMERA_BRANDS[0]); i++) {
    if (ssidLower.indexOf(CAMERA_BRANDS[i].keyword) >= 0) {
      return String(CAMERA_BRANDS[i].brand);
    }
  }
  return "Unknown";
}

// Update device or add new one
static void _updateOrAddCamera(uint8_t* bssid, const String& ssid, int8_t rssi, uint8_t channel) {
  // Check if device already exists
  for (size_t i = 0; i < _detectedCams.size(); i++) {
    if (memcmp(_detectedCams[i].bssid, bssid, 6) == 0) {
      _detectedCams[i].rssi = rssi;
      _detectedCams[i].lastSeen = millis();
      return;
    }
  }
  
  // Add new device if under limit
  if (_detectedCams.size() >= MAX_DEVICES) return;
  
  CameraInfo cam;
  memcpy(cam.bssid, bssid, 6);
  cam.ssid = ssid;
  cam.brand = _detectCameraBrand(ssid);
  cam.rssi = rssi;
  cam.channel = channel;
  cam.lastSeen = millis();
  
  _detectedCams.push_back(cam);
}

// Perform active WiFi scan
static void _performScan() {
  _isScanning = true;
  WiFi.disconnect();
  delay(100);
  
  int n = WiFi.scanNetworks();
  for (int i = 0; i < n; i++) {
    uint8_t bssidBuffer[6] = {0};
    WiFi.BSSID(bssidBuffer);  // Get BSSID into buffer
    String ssid = WiFi.SSID(i);
    int8_t rssi = WiFi.RSSI(i);
    uint8_t channel = 0;  // BW16 doesn't expose channel in scanNetworks
    
    // Check if SSID has content and contains camera keywords
    if (ssid.length() > 0 && _detectCameraBrand(ssid) != "Unknown") {
      _updateOrAddCamera(bssidBuffer, ssid, rssi, channel);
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
  display.print("Camera Detector");
  
  display.setTextColor(COLOR_GREY);
  display.setCursor(150, STATUS_BAR_H + 2);
  char buf[16];
  snprintf(buf, sizeof(buf), "%d", (int)_detectedCams.size());
  display.print(buf);
  
  tftFillRect(0, STATUS_BAR_H + 12, SCREEN_WIDTH, 1, COLOR_GREY);
  
  if (_detectedCams.size() == 0) {
    display.setTextColor(COLOR_GREY);
    display.setCursor(30, SCREEN_HEIGHT / 2 - 10);
    if (_isScanning) {
      display.print("Scanning for cameras...");
    } else {
      display.print("No cameras detected");
      display.setCursor(20, SCREEN_HEIGHT / 2 + 20);
      display.print("Press MID to scan");
    }
    return;
  }
  
  uint8_t end = (_scrollTop + VISIBLE_ROWS < (uint8_t)_detectedCams.size())
                ? _scrollTop + VISIBLE_ROWS
                : (uint8_t)_detectedCams.size();
  
  for (uint8_t i = _scrollTop; i < end; i++) {
    uint16_t y = LIST_Y + (i - _scrollTop) * ROW_H;
    uint16_t bg = (i == _selected) ? COLOR_DARKGREY : COLOR_BLACK;
    tftFillRect(0, y, SCREEN_WIDTH, ROW_H, bg);
    
    display.setTextColor((i == _selected) ? COLOR_CYAN : COLOR_YELLOW);
    display.setCursor(4, y + 2);
    display.print(_detectedCams[i].brand);
    
    display.setTextColor(COLOR_GREEN);
    display.setCursor(4, y + 12);
    snprintf(buf, sizeof(buf), "RSSI:%d dBm", _detectedCams[i].rssi);
    display.print(buf);
  }
  
  drawStatusBar();
}

static void _drawDetail() {
  tftFillRect(0, STATUS_BAR_H, SCREEN_WIDTH, SCREEN_HEIGHT - STATUS_BAR_H, COLOR_BLACK);
  
  if (_selected >= _detectedCams.size()) return;
  
  CameraInfo& cam = _detectedCams[_selected];
  
  display.setTextColor(COLOR_ORANGE);
  display.setTextSize(1);
  display.setCursor(4, STATUS_BAR_H + 5);
  display.print("Camera Details");
  
  tftFillRect(0, STATUS_BAR_H + 12, SCREEN_WIDTH, 1, COLOR_GREY);
  
  // Brand
  display.setTextColor(COLOR_YELLOW);
  display.setCursor(4, 40);
  display.print("Brand: ");
  display.setTextColor(COLOR_CYAN);
  display.print(cam.brand);
  
  // SSID
  display.setTextColor(COLOR_YELLOW);
  display.setCursor(4, 60);
  display.print("SSID: ");
  display.setTextColor(COLOR_CYAN);
  display.print(cam.ssid.substring(0, 20));
  
  // BSSID
  display.setTextColor(COLOR_YELLOW);
  display.setCursor(4, 80);
  display.print("BSSID: ");
  display.setTextColor(COLOR_CYAN);
  char bssidStr[18];
  snprintf(bssidStr, sizeof(bssidStr), "%02X:%02X:%02X:%02X:%02X:%02X",
    cam.bssid[0], cam.bssid[1], cam.bssid[2],
    cam.bssid[3], cam.bssid[4], cam.bssid[5]);
  display.print(bssidStr);
  
  // RSSI
  display.setTextColor(COLOR_YELLOW);
  display.setCursor(4, 100);
  display.print("RSSI: ");
  display.setTextColor(COLOR_GREEN);
  char rssiStr[32];
  snprintf(rssiStr, sizeof(rssiStr), "%d dBm", cam.rssi);
  display.print(rssiStr);
  
  // Last seen
  display.setTextColor(COLOR_GREY);
  display.setCursor(4, 140);
  unsigned long ageMs = millis() - cam.lastSeen;
  char ageStr[32];
  snprintf(ageStr, sizeof(ageStr), "Seen: %lus ago", ageMs / 1000);
  display.print(ageStr);
  
  display.setTextColor(COLOR_GREY);
  display.setCursor(4, 210);
  display.print("MID: Back");
  
  drawStatusBar();
}

static void camDetectorEnter() {
  _detectedCams.clear();
  _selected = 0;
  _scrollTop = 0;
  _isDetailView = false;
  _isScanning = true;
  _lastScan = 0;
  _drawList();
}

static void camDetectorUpdate(BtnEvent e) {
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
      else if (e == BTN_DN_TAP && _selected < (uint8_t)(_detectedCams.size() - 1)) {
        _selected++;
        if (_selected >= _scrollTop + VISIBLE_ROWS) {
          _scrollTop = _selected - VISIBLE_ROWS + 1;
        }
        soundClick();
        _drawList();
      }
      else if (e == BTN_MID_TAP && !_detectedCams.empty()) {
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

static void camDetectorExit() {
  _detectedCams.clear();
}

extern const App appCameraDetector = {
  "Camera Detector",
  camDetectorEnter,
  camDetectorUpdate,
  camDetectorExit
};

void cameraDetectorLoop() {
  // Integrated into camDetectorUpdate
}