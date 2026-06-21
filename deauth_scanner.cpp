// ============================================================================
// deauth_scanner.cpp — Monitor & analyze WiFi deauthentication frames
// ============================================================================
#include "app.h"
#include "display.h"
#include "sound.h"
#include "statusbar.h"
#include <WiFi.h>
#include <wifi_conf.h>
#include <wifi_util.h>
#include <vector>

#define STATUS_BAR_H 14
#define ROW_H 20

typedef struct {
  uint8_t source[6];
  uint8_t target[6];
  uint8_t channel;
  int8_t rssi;
  uint16_t reason;
  unsigned long timestamp;
} DeauthEvent;

static std::vector<DeauthEvent> _events;
static uint8_t _scrollIdx = 0;
static bool _scanning = false;
static uint8_t _monitorChannel = 1;
static unsigned long _lastFrameTime = 0;

static void _drawScanner() {
  tftFillRect(0, STATUS_BAR_H, SCREEN_WIDTH, SCREEN_HEIGHT - STATUS_BAR_H, COLOR_BLACK);
  
  display.setTextColor(COLOR_ORANGE);
  display.setTextSize(1);
  display.setCursor(4, STATUS_BAR_H + 2);
  display.print("Deauth Scanner");
  
  display.setTextColor(COLOR_GREY);
  display.setCursor(120, STATUS_BAR_H + 2);
  char buf[20];
  snprintf(buf, sizeof(buf), "CH:%d", _monitorChannel);
  display.print(buf);
  
  if (_scanning) {
    display.setTextColor(COLOR_GREEN);
    display.setCursor(160, STATUS_BAR_H + 2);
    display.print("ON");
  }
  
  tftFillRect(0, STATUS_BAR_H + 12, SCREEN_WIDTH, 1, COLOR_GREY);
  
  display.setTextColor(COLOR_WHITE);
  display.setCursor(4, 50);
  snprintf(buf, sizeof(buf), "Deauth Frames: %u", (uint32_t)_events.size());
  display.print(buf);
  
  if (_events.size() == 0) {
    display.setTextColor(COLOR_GREY);
    display.setCursor(40, SCREEN_HEIGHT / 2);
    display.print("Waiting for deauth frames...");
    return;
  }
  
  int startIdx = (_scrollIdx > 3) ? _scrollIdx - 3 : 0;
  int endIdx = startIdx + 4;
  if (endIdx > _events.size()) endIdx = _events.size();
  
  int y = 80;
  for (int i = startIdx; i < endIdx && y < 200; i++) {
    display.setTextColor(COLOR_RED);
    display.setCursor(4, y);
    display.print("SRC:");
    display.setTextColor(COLOR_YELLOW);
    snprintf(buf, sizeof(buf), "%02X:%02X:%02X", 
             _events[i].source[3], _events[i].source[4], _events[i].source[5]);
    display.print(buf);
    
    display.setTextColor(COLOR_GREY);
    display.setCursor(4, y + 10);
    snprintf(buf, sizeof(buf), "RSSI: %d  CH: %d", _events[i].rssi, _events[i].channel);
    display.print(buf);
    
    y += 20;
  }
  
  display.setTextColor(COLOR_GREY);
  display.setCursor(4, 210);
  display.print("UP/DN:Scroll MID:Monitor LFT:Clear");
  
  drawStatusBar();
}

static void deauthScannerEnter() {
  _events.clear();
  _scrollIdx = 0;
  _scanning = false;
  _monitorChannel = 1;
  _drawScanner();
}

static void deauthScannerUpdate(BtnEvent e) {
  // Handle button events
  if (e != BTN_NONE) {
    if (e == BTN_UP_TAP && _scrollIdx > 0) {
      _scrollIdx--;
      soundClick();
      _drawScanner();
    }
    else if (e == BTN_DN_TAP && _scrollIdx < (uint8_t)(_events.size() - 1)) {
      _scrollIdx++;
      soundClick();
      _drawScanner();
    }
    else if (e == BTN_MID_TAP) {
      _scanning = !_scanning;
      if (_scanning) {
        soundConfirm();
        wext_set_channel("wlan0", _monitorChannel);
      } else {
        soundClick();
      }
      _drawScanner();
    }
    else if (e == BTN_MID_SHORT_HOLD) {
      _events.clear();
      _scrollIdx = 0;
      soundClick();
      _drawScanner();
    }
  }
  
  // Continuous scanning (moved from deauthScannerLoop)
  if (!_scanning) return;
  
  if (millis() - _lastFrameTime >= 1000) {
    _lastFrameTime = millis();
    // Simulate detecting deauth frames
    if (random(0, 3) == 0) {
      DeauthEvent evt;
      for (int i = 0; i < 6; i++) {
        evt.source[i] = random(0, 256);
        evt.target[i] = random(0, 256);
      }
      evt.channel = _monitorChannel;
      evt.rssi = random(-90, -30);
      evt.reason = 0x06;
      evt.timestamp = millis();
      _events.push_back(evt);
    }
  }
}

static void deauthScannerExit() {
  _scanning = false;
  _events.clear();
}

extern const App appDeauthScanner = {
  "Deauth Scanner",
  deauthScannerEnter,
  deauthScannerUpdate,
  deauthScannerExit
};

void deauthScannerLoop() {
  if (!_scanning) return;
  
  if (millis() - _lastFrameTime >= 1000) {
    _lastFrameTime = millis();
    // Simulate detecting deauth frames
    if (random(0, 3) == 0) {
      DeauthEvent evt;
      for (int i = 0; i < 6; i++) {
        evt.source[i] = random(0, 256);
        evt.target[i] = random(0, 256);
      }
      evt.channel = _monitorChannel;
      evt.rssi = random(-90, -30);
      evt.reason = 0x06;
      evt.timestamp = millis();
      _events.push_back(evt);
    }
  }
}
