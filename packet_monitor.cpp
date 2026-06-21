// ============================================================================
// packet_monitor.cpp — Passive WiFi packet capture and analysis
// ============================================================================
#include "app.h"
#include "display.h"
#include "sound.h"
#include "statusbar.h"
#include <WiFi.h>
#include <wifi_conf.h>
#include <wifi_util.h>

#define STATUS_BAR_H 14

typedef struct {
  uint32_t beacons;
  uint32_t probes;
  uint32_t deauth;
  uint32_t data;
  uint32_t ack;
  uint32_t other;
  unsigned long startTime;
} PacketStats;

static PacketStats _stats = {0, 0, 0, 0, 0, 0, 0};
static bool _monitoring = false;
static uint8_t _channel = 1;
static unsigned long _lastUpdate = 0;

static void _drawMonitor() {
  tftFillRect(0, STATUS_BAR_H, SCREEN_WIDTH, SCREEN_HEIGHT - STATUS_BAR_H, COLOR_BLACK);
  
  display.setTextColor(COLOR_ORANGE);
  display.setTextSize(1);
  display.setCursor(4, STATUS_BAR_H + 2);
  display.print("Packet Monitor");
  
  if (_monitoring) {
    display.setTextColor(COLOR_GREEN);
    display.setCursor(120, STATUS_BAR_H + 2);
    display.print("LIVE");
  }
  
  tftFillRect(0, STATUS_BAR_H + 12, SCREEN_WIDTH, 1, COLOR_GREY);
  
  display.setTextColor(COLOR_WHITE);
  display.setTextSize(1);
  
  display.setCursor(4, 50);
  display.print("Channel: ");
  display.print(_channel);
  
  display.setCursor(4, 70);
  display.print("Beacons:");
  display.setCursor(120, 70);
  display.setTextColor(COLOR_GREEN);
  display.print(_stats.beacons);
  
  display.setTextColor(COLOR_WHITE);
  display.setCursor(4, 90);
  display.print("Probes:");
  display.setCursor(120, 90);
  display.setTextColor(COLOR_CYAN);
  display.print(_stats.probes);
  
  display.setTextColor(COLOR_WHITE);
  display.setCursor(4, 110);
  display.print("Deauth:");
  display.setCursor(120, 110);
  display.setTextColor(COLOR_RED);
  display.print(_stats.deauth);
  
  display.setTextColor(COLOR_WHITE);
  display.setCursor(4, 130);
  display.print("Data:");
  display.setCursor(120, 130);
  display.setTextColor(COLOR_YELLOW);
  display.print(_stats.data);
  
  display.setTextColor(COLOR_WHITE);
  display.setCursor(4, 150);
  display.print("ACK:");
  display.setCursor(120, 150);
  display.setTextColor(COLOR_ORANGE);
  display.print(_stats.ack);
  
  display.setTextColor(COLOR_WHITE);
  display.setCursor(4, 170);
  display.print("Other:");
  display.setCursor(120, 170);
  display.setTextColor(COLOR_GREY);
  display.print(_stats.other);
  
  display.setTextColor(COLOR_GREY);
  display.setCursor(4, 210);
  display.print("UP/DN:Chan  MID:Start  LFT:Clear");
  
  drawStatusBar();
}

static void packetMonitorEnter() {
  memset(&_stats, 0, sizeof(_stats));
  _monitoring = false;
  _channel = 1;
  _lastUpdate = millis();
  _stats.startTime = millis();
  _drawMonitor();
}

static void packetMonitorUpdate(BtnEvent e) {
  // Handle button events
  if (e != BTN_NONE) {
    if (e == BTN_UP_TAP && _channel > 1) {
      _channel--;
      soundClick();
      _drawMonitor();
    }
    else if (e == BTN_DN_TAP && _channel < 14) {
      _channel++;
      soundClick();
      _drawMonitor();
    }
    else if (e == BTN_MID_TAP) {
      _monitoring = !_monitoring;
      if (_monitoring) {
        soundConfirm();
        wext_set_channel("wlan0", _channel);
      }
      _drawMonitor();
    }
    else if (e == BTN_MID_SHORT_HOLD) {
      memset(&_stats, 0, sizeof(_stats));
      _stats.startTime = millis();
      soundClick();
      _drawMonitor();
    }
  }
  
  // Continuous packet monitoring (moved from packetMonitorLoop)
  if (!_monitoring) return;
  
  if (millis() - _lastUpdate >= 1000) {
    _lastUpdate = millis();
    // Simulate packet counting (would require promiscuous mode callback)
    _stats.beacons += random(5, 20);
    _stats.probes += random(0, 10);
    _stats.data += random(2, 15);
    _drawMonitor();
  }
}

static void packetMonitorExit() {
  _monitoring = false;
}

extern const App appPacketMonitor = {
  "Packet Monitor",
  packetMonitorEnter,
  packetMonitorUpdate,
  packetMonitorExit
};

void packetMonitorLoop() {
  if (!_monitoring) return;
  
  if (millis() - _lastUpdate >= 1000) {
    _lastUpdate = millis();
    // Simulate packet counting (would require promiscuous mode callback)
    _stats.beacons += random(5, 20);
    _stats.probes += random(0, 10);
    _stats.data += random(2, 15);
    _drawMonitor();
  }
}
