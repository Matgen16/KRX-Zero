// ============================================================================
// statusbar.cpp — Time, WiFi, and battery for KRX-Zero
// ============================================================================
#include "statusbar.h"
#include "buttons.h"
#include <WiFi.h>

#define CMD_GET_BATT  0x60
#define CMD_GET_TIME  0x70
#define CMD_SET_TIME  0x72

#define BATT_POLL_MS  30000
#define TIME_POLL_MS  3600000UL   // re-sync Feather RTC every hour

static uint32_t _baseEpoch    = 0;
static uint32_t _baseSyncedAt = 0;
static bool     _timeSynced   = false;
static uint32_t _lastBattPoll = 0;
static uint32_t _lastTimePoll = 0;

void statusBarInit() {
  _lastBattPoll = 0;
  _lastTimePoll = 0;
  _timeSynced   = false;

  // Ask Feather for current time (it maintains RTC across BW16 power cycles)
  coprocSendPkt(CMD_GET_TIME);
  uint32_t deadline = millis() + 600;
  while (millis() < deadline) {
    uint8_t pkt[8];
    if (coprocRecvPkt(pkt, 100)) {
      if (pkt[1] == 0x71) {   // CMD_TIME_RESP
        uint32_t t = ((uint32_t)pkt[2]<<24)|((uint32_t)pkt[3]<<16)
                   | ((uint32_t)pkt[4]<<8) | pkt[5];
        if (t > 0) { statusBarSetEpoch(t); break; }
      }
    }
  }
}

void statusBarUpdate() {
  uint32_t now = millis();
  if (now - _lastBattPoll >= BATT_POLL_MS || _lastBattPoll == 0) {
    _lastBattPoll = now;
    coprocSendPkt(CMD_GET_BATT);
  }
  if (now - _lastTimePoll >= TIME_POLL_MS) {
    _lastTimePoll = now;
    coprocSendPkt(CMD_GET_TIME);
  }
}

void statusBarSetEpoch(uint32_t epoch) {
  _baseEpoch    = epoch;
  _baseSyncedAt = millis();
  _timeSynced   = true;
}

// Push new HH:MM to the Feather's RTC so it persists across power cycles
void statusBarPushTime(uint8_t h, uint8_t m) {
  uint32_t t = (uint32_t)h * 3600 + (uint32_t)m * 60;
  statusBarSetEpoch(t);
  // Tell Feather: pkt[2]=hours, pkt[3]=minutes
  coprocSendPkt(CMD_SET_TIME, h, m, 0, 0, 0);
}

void statusBarGetTime(char* buf, uint8_t len) {
  if (!_timeSynced) { snprintf(buf, len, "--:--"); return; }
  uint32_t t  = (_baseEpoch + (millis() - _baseSyncedAt) / 1000) % 86400;
  uint8_t  hr = (t / 3600) % 24;
  uint8_t  mn = (t % 3600) / 60;
  bool     pm = hr >= 12;
  if (hr == 0) hr = 12; else if (hr > 12) hr -= 12;
  snprintf(buf, len, "%d:%02d%s", hr, mn, pm ? "p" : "a");
}

void statusBarGetHHMM(uint8_t* h, uint8_t* m) {
  uint32_t t = _timeSynced
    ? (_baseEpoch + (millis() - _baseSyncedAt) / 1000) % 86400
    : 0;
  *h = (t / 3600) % 24;
  *m = (t % 3600) / 60;
}

uint8_t statusBarGetWifi() {
  if (WiFi.status() != WL_CONNECTED) return 0;
  int32_t r = WiFi.RSSI();
  return (r >= -60) ? 3 : (r >= -75) ? 2 : 1;
}

uint8_t statusBarGetBattery() { return coprocGetBattPct(); }
