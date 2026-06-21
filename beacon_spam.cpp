// ============================================================================
// beacon_spam.cpp — Beacon Spam tool (broadcast fake WiFi networks)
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
#define BEACONS_PER_CYCLE 5

extern uint8_t* rltk_wlan_info;
extern "C" void* alloc_mgtxmitframe(void* ptr);
extern "C" int dump_mgntframe(void* ptr, void* frame_control);
extern "C" void update_mgntframe_attrib(void* ptr, void* frame_control);

typedef struct {
  uint8_t bssid[6];
  char ssid[33];
  uint8_t channel;
  uint8_t strength;
} BeaconConfig;

static std::vector<BeaconConfig> _beacons;
static bool _spamActive = false;
static unsigned long _lastBeaconTime = 0;
static uint16_t _beaconCount = 0;
static uint8_t _currentChannel = 1;
static uint8_t _menuMode = 0;  // 0=main, 1=add network, 2=running

static const char* _exampleNetworks[] = {
  "Free WiFi",
  "Starbucks WiFi",
  "Airport WiFi",
  "Hotel Guest",
  "McDonald's WiFi",
  "FBI Van",
  "NSA_Monitoring",
  "Virus_Update",
  "Loading_Error",
  "Network_Error"
};

static const uint8_t _exampleCount = sizeof(_exampleNetworks) / sizeof(_exampleNetworks[0]);
static uint8_t _selectedExample = 0;

// ── Random MAC address ─────────────────────────────────────────────────────
static void _randomMAC(uint8_t* mac) {
  for (int i = 0; i < 6; i++) {
    mac[i] = random(0, 256);
  }
  mac[0] = (mac[0] & 0xFE) | 0x02;  // Set locally administered bit
}

// ── Beacon frame builder ───────────────────────────────────────────────────
static void _sendBeaconFrame(BeaconConfig* cfg) {
  uint8_t beacon[256];
  uint8_t* ptr = beacon;
  
  // Frame control (beacon)
  *(uint16_t*)ptr = 0x8041;  // Beacon frame, flags
  ptr += 2;
  
  // Duration
  *(uint16_t*)ptr = 0;
  ptr += 2;
  
  // BSSID
  memcpy(ptr, cfg->bssid, 6);
  ptr += 6;
  
  // Source address (same as BSSID)
  memcpy(ptr, cfg->bssid, 6);
  ptr += 6;
  
  // Destination (broadcast)
  memset(ptr, 0xFF, 6);
  ptr += 6;
  
  // Sequence
  *(uint16_t*)ptr = random(0, 4096) << 4;
  ptr += 2;
  
  // Timestamp
  *(uint64_t*)ptr = millis() * 1000;
  ptr += 8;
  
  // Beacon interval
  *(uint16_t*)ptr = 100;
  ptr += 2;
  
  // Capability
  *(uint16_t*)ptr = 0x0431;  // ESS, Privacy, Short preamble
  ptr += 2;
  
  // SSID tag
  *ptr++ = 0;  // Tag: SSID
  *ptr++ = strlen(cfg->ssid);
  memcpy(ptr, cfg->ssid, strlen(cfg->ssid));
  ptr += strlen(cfg->ssid);
  
  // Rates tag
  *ptr++ = 1;  // Tag: Supported rates
  *ptr++ = 8;
  memcpy(ptr, (uint8_t*)"\x82\x84\x8B\x96\x0C\x12\x16\x24", 8);
  ptr += 8;
  
  // Current channel
  *ptr++ = 3;  // Tag: DS parameter set
  *ptr++ = 1;
  *ptr++ = cfg->channel;
  
  size_t frameLen = ptr - beacon;
  
  // Send raw frame
  void* fw = (void*)**(uint32_t**)(rltk_wlan_info + 0x10);
  void* fc = alloc_mgtxmitframe(fw + 0xae0);
  if (fc != 0) {
    update_mgntframe_attrib(fw, fc + 8);
    memset((void*)*(uint32_t*)(fc + 0x80), 0, 0x68);
    uint8_t* fd = (uint8_t*)*(uint32_t*)(fc + 0x80) + 0x28;
    memcpy(fd, beacon, frameLen);
    *(uint32_t*)(fc + 0x14) = frameLen;
    *(uint32_t*)(fc + 0x18) = frameLen;
    dump_mgntframe(fw, fc);
  }
}

// ── Drawing ───────────────────────────────────────────────────────────────
static void _drawMenu() {
  tftFillRect(0, STATUS_BAR_H, SCREEN_WIDTH, SCREEN_HEIGHT - STATUS_BAR_H, COLOR_BLACK);
  
  display.setTextColor(COLOR_ORANGE);
  display.setTextSize(1);
  display.setCursor(4, STATUS_BAR_H + 2);
  display.print("Beacon Spam");
  
  display.setTextColor(COLOR_GREY);
  display.setCursor(100, STATUS_BAR_H + 2);
  char buf[20];
  snprintf(buf, sizeof(buf), "%d networks", (int)_beacons.size());
  display.print(buf);
  
  tftFillRect(0, STATUS_BAR_H + 12, SCREEN_WIDTH, 1, COLOR_GREY);
  
  display.setTextColor(COLOR_WHITE);
  display.setCursor(20, 50);
  display.print("Fake Networks Added:");
  
  display.setCursor(30, 80);
  for (int i = 0; i < _beacons.size() && i < 5; i++) {
    display.setTextColor(COLOR_CYAN);
    display.setCursor(30, 80 + i * 20);
    display.print(_beacons[i].ssid);
  }
  
  display.setTextColor(COLOR_GREY);
  display.setCursor(4, 200);
  display.print("UP/DN: Select  MID: Add");
  
  drawStatusBar();
}

static void _drawAddNetwork() {
  tftFillRect(0, STATUS_BAR_H, SCREEN_WIDTH, SCREEN_HEIGHT - STATUS_BAR_H, COLOR_BLACK);
  
  display.setTextColor(COLOR_ORANGE);
  display.setTextSize(1);
  display.setCursor(4, STATUS_BAR_H + 2);
  display.print("Add Fake Network");
  
  tftFillRect(0, STATUS_BAR_H + 12, SCREEN_WIDTH, 1, COLOR_GREY);
  
  display.setTextColor(COLOR_WHITE);
  display.setCursor(20, 60);
  display.print("Select network to add:");
  
  int start = _selectedExample > 4 ? _selectedExample - 4 : 0;
  int end = start + 5;
  if (end > _exampleCount) end = _exampleCount;
  if (end - start < 5) start = end - 5;
  if (start < 0) start = 0;
  
  for (int i = start; i < end; i++) {
    uint16_t y = 90 + (i - start) * 20;
    uint16_t color = (i == _selectedExample) ? COLOR_CYAN : COLOR_WHITE;
    display.setTextColor(color);
    display.setCursor(30, y);
    if (i == _selectedExample) display.print(">> ");
    display.print(_exampleNetworks[i]);
  }
  
  display.setTextColor(COLOR_GREY);
  display.setCursor(4, 200);
  display.print("UP/DN: Select  MID: Add  LFT: Back");
  
  drawStatusBar();
}

static void _drawRunning() {
  tftFillRect(0, STATUS_BAR_H, SCREEN_WIDTH, SCREEN_HEIGHT - STATUS_BAR_H, COLOR_BLACK);
  
  display.setTextColor(COLOR_RED);
  display.setTextSize(1);
  display.setCursor(4, STATUS_BAR_H + 2);
  display.print("Beacon Spam - RUNNING");
  
  tftFillRect(0, STATUS_BAR_H + 12, SCREEN_WIDTH, 1, COLOR_RED);
  
  display.setTextColor(COLOR_ORANGE);
  display.setCursor(4, 50);
  display.print("Broadcasting:");
  
  display.setTextColor(COLOR_WHITE);
  int y = 70;
  for (int i = 0; i < _beacons.size() && i < 4; i++) {
    display.setCursor(20, y);
    display.print(_beacons[i].ssid);
    y += 20;
  }
  
  display.setTextColor(COLOR_GREEN);
  display.setCursor(4, 150);
  char buf[32];
  snprintf(buf, sizeof(buf), "Beacons sent: %u", _beaconCount);
  display.print(buf);
  
  display.setTextColor(COLOR_RED);
  display.setCursor(4, 170);
  snprintf(buf, sizeof(buf), "Channel: %d", _currentChannel);
  display.print(buf);
  
  display.setTextColor(COLOR_GREY);
  display.setCursor(4, 210);
  display.print("MID: Stop");
  
  drawStatusBar();
}

// ── App lifecycle ──────────────────────────────────────────────────────────
static void beaconSpamEnter() {
  _beacons.clear();
  _spamActive = false;
  _beaconCount = 0;
  _selectedExample = 0;
  _menuMode = 0;
  randomSeed(analogRead(0));
  _drawMenu();
}

static void beaconSpamUpdate(BtnEvent e) {
  // Handle button events
  if (e != BTN_NONE) {
    if (_menuMode == 0) {
      // Main menu
      if (e == BTN_MID_TAP && _beacons.size() > 0) {
        soundConfirm();
        _menuMode = 2;
        _spamActive = true;
        _lastBeaconTime = millis();
        _beaconCount = 0;
        _currentChannel = 1;
        _drawRunning();
      } else if (e == BTN_UP_TAP) {
        soundClick();
        _menuMode = 1;
        _selectedExample = 0;
        _drawAddNetwork();
      } else if (e == BTN_DN_TAP) {
        soundClick();
        _menuMode = 1;
        _selectedExample = 0;
        _drawAddNetwork();
      }
    }
    else if (_menuMode == 1) {
      // Add network menu
      if (e == BTN_UP_TAP && _selectedExample > 0) {
        _selectedExample--;
        soundClick();
        _drawAddNetwork();
      }
      else if (e == BTN_DN_TAP && _selectedExample < _exampleCount - 1) {
        _selectedExample++;
        soundClick();
        _drawAddNetwork();
      }
      else if (e == BTN_MID_TAP) {
        // Add selected network
        BeaconConfig cfg;
        _randomMAC(cfg.bssid);
        strncpy(cfg.ssid, _exampleNetworks[_selectedExample], 32);
        cfg.channel = (random(0, 2) == 0) ? (random(1, 12)) : (36 + random(0, 33) * 4);
        _beacons.push_back(cfg);
        soundConfirm();
        _menuMode = 0;
        _drawMenu();
      }
      else if (e == BTN_MID_SHORT_HOLD || e == BTN_DN_TAP) {
        soundClick();
        _menuMode = 0;
        _drawMenu();
      }
    }
    else if (_menuMode == 2) {
      // Running
      if (e == BTN_MID_TAP) {
        soundConfirm();
        _spamActive = false;
        _menuMode = 0;
        _beaconCount = 0;
        _drawMenu();
      }
    }
  }
  
  // Continuous beacon transmission (moved from beaconSpamLoop)
  if (!_spamActive || _beacons.size() == 0) return;
  
  if (millis() - _lastBeaconTime >= 100) {
    _lastBeaconTime = millis();
    
    // Cycle channels
    _currentChannel++;
    if (_currentChannel > 14) _currentChannel = 1;
    wext_set_channel("wlan0", _currentChannel);
    
    // Send beacons
    for (int i = 0; i < BEACONS_PER_CYCLE && i < _beacons.size(); i++) {
      _beacons[i].channel = _currentChannel;
      _sendBeaconFrame(&_beacons[i]);
      _beaconCount++;
      delay(10);
    }
    
    _drawRunning();
  }
}

static void beaconSpamExit() {
  _spamActive = false;
  _beacons.clear();
}

extern const App appBeaconSpam = {
  "Beacon Spam",
  beaconSpamEnter,
  beaconSpamUpdate,
  beaconSpamExit
};

// Called from app manager loop
void beaconSpamLoop() {
  if (!_spamActive || _beacons.size() == 0) return;
  
  if (millis() - _lastBeaconTime >= 100) {
    _lastBeaconTime = millis();
    
    // Cycle channels
    _currentChannel++;
    if (_currentChannel > 14) _currentChannel = 1;
    wext_set_channel("wlan0", _currentChannel);
    
    // Send beacons
    for (int i = 0; i < BEACONS_PER_CYCLE && i < _beacons.size(); i++) {
      _beacons[i].channel = _currentChannel;
      _sendBeaconFrame(&_beacons[i]);
      _beaconCount++;
      delay(10);
    }
    
    _drawRunning();
  }
}
