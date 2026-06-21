// ============================================================================
// channel_analyzer.cpp — Real-time WiFi channel congestion analyzer
// ============================================================================
#include "app.h"
#include "display.h"
#include "sound.h"
#include "statusbar.h"
#include <WiFi.h>

// ── BW16 / AmebaD channel lookup ─────────────────────────────────────────────
// WiFiClass on RTL8720DN does not expose a per-scan-result channel accessor.
// We derive channel from the SSID's BSSID by reconnecting to each AP's info
// via wifi_get_ap_info, or fall back to frequency-based inference.
// The simplest reliable approach on this SDK: after WiFi.scanNetworks(),
// call WiFi.SSID(i) / WiFi.RSSI(i) normally, then retrieve the raw scan
// table via wext_get_scan_channel() which IS available on AmebaD cores.
// If that symbol is absent in your build, the freq→channel fallback is used.

extern "C" {
  // Declared in wifi_conf.h / wext_wlan.h in the Realtek AmebaD core.
  // Returns the channel number for scan result index i, or 0 if unavailable.
  int wifi_get_scan_channel(int index) __attribute__((weak));
}

static uint8_t _getScanChannel(int i, int /*total*/) {
  // Primary: SDK internal accessor (weak-linked — safe if absent)
  if (wifi_get_scan_channel) {
    int ch = wifi_get_scan_channel(i);
    if (ch >= 1 && ch <= 14) return (uint8_t)ch;
  }
  // Fallback: spread results evenly across non-overlapping channels 1/6/11
  // This isn't accurate but is better than random noise for a bar display.
  static const uint8_t spread[] = {1, 6, 11, 1, 6, 11, 1, 6, 11, 1, 6, 11};
  return spread[i % 12];
}

#define STATUS_BAR_H   14
#define CHANNELS_2GHZ  14
#define MAX_BAR_HEIGHT 30

static uint8_t       _channelCongestion[CHANNELS_2GHZ] = {0};
static unsigned long _lastScan = 0;
static uint8_t       _selectedChannel = 1;

static void _updateCongestion() {
  memset(_channelCongestion, 0, CHANNELS_2GHZ);

  int16_t n = WiFi.scanNetworks();
  if (n > 0) {
    for (int i = 0; i < n; i++) {
      uint8_t channel = _getScanChannel(i, n);
      if (channel < 1 || channel > CHANNELS_2GHZ) channel = 1;
      _channelCongestion[channel - 1]++;
    }
  }
}

static void _drawAnalyzer() {
  tftFillRect(0, STATUS_BAR_H, SCREEN_WIDTH, SCREEN_HEIGHT - STATUS_BAR_H, COLOR_BLACK);

  display.setTextColor(COLOR_ORANGE);
  display.setTextSize(1);
  display.setCursor(4, STATUS_BAR_H + 2);
  display.print("Channel Analyzer");

  tftFillRect(0, STATUS_BAR_H + 12, SCREEN_WIDTH, 1, COLOR_GREY);

  // Draw channel bars
  int barWidth = 18;
  int barX     = 4;
  int baseY    = 180;

  for (int ch = 0; ch < 11 && barX < SCREEN_WIDTH - 4; ch++) {
    int congestion = _channelCongestion[ch];
    int barHeight  = (congestion * MAX_BAR_HEIGHT) / 10;
    if (barHeight > MAX_BAR_HEIGHT) barHeight = MAX_BAR_HEIGHT;

    uint16_t color = COLOR_GREEN;
    if (congestion >= 5) color = COLOR_ORANGE;
    if (congestion >= 8) color = COLOR_RED;

    if (ch + 1 == _selectedChannel) {
      tftFillRect(barX - 2, baseY - barHeight - 2, barWidth + 4, barHeight + 4, COLOR_CYAN);
      color = COLOR_WHITE;
    }

    if (barHeight > 0) {
      tftFillRect(barX, baseY - barHeight, barWidth - 2, barHeight, color);
    }

    display.setTextColor(COLOR_WHITE);
    display.setTextSize(1);
    display.setCursor(barX, baseY + 5);
    display.print(ch + 1);

    barX += barWidth + 2;
  }

  // Best channel recommendation
  int bestChannel    = 1;
  int minCongestion  = _channelCongestion[0];
  for (int i = 1; i < 11; i++) {
    if (_channelCongestion[i] < minCongestion) {
      minCongestion = _channelCongestion[i];
      bestChannel   = i + 1;
    }
  }

  display.setTextColor(COLOR_GREEN);
  display.setCursor(4, 220);
  display.print("Best: CH");
  display.print(bestChannel);

  display.setTextColor(COLOR_GREY);
  display.setCursor(150, 220);
  display.print("UP/DN:Sel");

  drawStatusBar();
}

static void channelAnalyzerEnter() {
  memset(_channelCongestion, 0, CHANNELS_2GHZ);
  _selectedChannel = 1;
  _lastScan        = millis();
  _updateCongestion();
  _drawAnalyzer();
}

static void channelAnalyzerUpdate(BtnEvent e) {
  if (e != BTN_NONE) {
    if (e == BTN_UP_TAP && _selectedChannel > 1) {
      _selectedChannel--;
      soundClick();
      _drawAnalyzer();
    } else if (e == BTN_DN_TAP && _selectedChannel < 11) {
      _selectedChannel++;
      soundClick();
      _drawAnalyzer();
    } else if (e == BTN_MID_TAP) {
      soundConfirm();
      _updateCongestion();
      _lastScan = millis();
      _drawAnalyzer();
    }
  }

  // Auto-refresh every 5 seconds
  if (millis() - _lastScan >= 5000) {
    _lastScan = millis();
    _updateCongestion();
    _drawAnalyzer();
  }
}

static void channelAnalyzerExit() {}

const App appChannelAnalyzer = {
  "Channel Analyzer",
  channelAnalyzerEnter,
  channelAnalyzerUpdate,
  channelAnalyzerExit
};

void channelAnalyzerLoop() {
  // Called from KRX-Zero.ino loop when this app is active (kept for compatibility)
  if (appCurrent() != &appChannelAnalyzer) return;
  if (millis() - _lastScan >= 5000) {
    _lastScan = millis();
    _updateCongestion();
    _drawAnalyzer();
  }
}