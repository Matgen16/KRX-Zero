#include "toast.h"
// ============================================================================
// onboarding.cpp — First-boot setup wizard for KRX-Zero
// ============================================================================
// Wizard steps:
//   0 – Welcome           (any button to continue)
//   1 – Device name       (keyboard entry)
//   2 – WiFi scan         (scanning animation)
//   3 – WiFi select       (scroll list, MID to pick, DN to skip)
//   4 – WiFi password     (keyboard entry, or skip if open network)
//   5 – Theme picker      (encoder to scroll, MID to confirm)
//   6 – Done              (saving animation → returns)
// ============================================================================
#include "onboarding.h"
#include "display.h"
#include "buttons.h"
#include "sound.h"
#include "menu.h"       // kbOpen / kbIsActive / kbUpdate
#include <FlashMemory.h>
#include <WiFi.h>

// ── FlashMemory layout ───────────────────────────────────────────────────────
// FlashMemory.buf is a flat byte array backed by a dedicated flash sector.
// We use ONBOARD_FLASH_OFFSET as the byte offset into that buffer where the
// OnboardConfig struct is stored.  Call FlashMemory.read() before any get and
// FlashMemory.update() after any put — these are the BW16 equivalents of
// EEPROM.begin() and EEPROM.commit().

static inline void flashGet(uint16_t offset, void* dst, size_t len) {
  FlashMemory.read();
  memcpy(dst, &FlashMemory.buf[offset], len);
}

static inline void flashPut(uint16_t offset, const void* src, size_t len) {
  // Read first so we don't clobber bytes outside our region
  FlashMemory.read();
  memcpy(&FlashMemory.buf[offset], src, len);
  FlashMemory.update();
}

// ── Theme table ──────────────────────────────────────────────────────────────
// RGB565(r,g,b) macro is in display.h
const ThemeDef gThemes[THEME_COUNT] = {
  { "Hacker",   RGB565(255, 165,   0), RGB565(  0, 255, 255) }, // orange / cyan
  { "Ghost",    RGB565(220, 220, 220), RGB565(160, 160, 160) }, // white / grey
  { "Blood",    RGB565(220,  20,  20), RGB565(180,   0,   0) }, // red / dark red
  { "Electric", RGB565(255, 255,   0), RGB565( 80,  80, 255) }, // yellow / blue
  { "Matrix",   RGB565(  0, 220,   0), RGB565(  0, 140,   0) }, // green / dark green
  { "Midnight", RGB565(180,   0, 255), RGB565( 50,  50, 220) }, // purple / blue
};

// ── Live config ──────────────────────────────────────────────────────────────
static OnboardConfig _cfg;

// ── Helpers ──────────────────────────────────────────────────────────────────
static void _waitMs(uint32_t ms) {
  uint32_t end = millis() + ms;
  while (millis() < end) { delay(1); }
}

// Poll buttons until any event arrives, return it
static BtnEvent _pollAny() {
  while (true) {
    buttonsUpdate();
    BtnEvent e = buttonGetEvent();
    if (e != BTN_NONE) return e;
    delay(10);
  }
}

// Run the keyboard to completion — blocks until callback fires
static char _kbResult[128];
static bool _kbDone = false;

static void _kbCallback(const char* text) {
  strncpy(_kbResult, text, sizeof(_kbResult) - 1);
  _kbResult[sizeof(_kbResult) - 1] = 0;
  _kbDone = true;
}

static void _runKeyboard(bool passwordMode) {
  _kbDone = false;
  memset(_kbResult, 0, sizeof(_kbResult));
  kbOpen(passwordMode, _kbCallback);
  while (!_kbDone) {
    buttonsUpdate();
    BtnEvent e = buttonGetEvent();
    if (e != BTN_NONE) kbUpdate(e);
    delay(10);
  }
}

// ── Shared drawing helpers ────────────────────────────────────────────────────
#define OB_TITLE_Y   6
#define OB_SEP_Y    22
#define OB_BODY_Y   30
#define OB_HINT_Y   (SCREEN_HEIGHT - 14)

static void _header(const char* title) {
  tftFillRect(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, COLOR_BLACK);
  display.setTextSize(1);
  display.setTextColor(gAccentColor);
  display.setCursor(8, OB_TITLE_Y);
  display.print(title);
  tftFillRect(0, OB_SEP_Y, SCREEN_WIDTH, 1, COLOR_GREY);
}

static void _hint(const char* text) {
  tftFillRect(0, OB_HINT_Y - 2, SCREEN_WIDTH, 16, COLOR_BLACK);
  display.setTextColor(COLOR_GREY);
  display.setTextSize(1);
  display.setCursor(8, OB_HINT_Y);
  display.print(text);
}

// ── Step 0: Welcome ──────────────────────────────────────────────────────────
static void _stepWelcome() {
  tftFillRect(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, COLOR_BLACK);

  // Big device name banner
  display.setTextSize(3);
  display.setTextColor(gAccentColor);
  display.setCursor(30, 50);
  display.print("KRX-Zero");

  display.setTextSize(1);
  display.setTextColor(COLOR_WHITE);
  display.setCursor(8, 110);
  display.print("Welcome! Let's get you set up.");
  display.setCursor(8, 128);
  display.print("This will only take a minute.");

  display.setTextColor(COLOR_GREY);
  display.setCursor(8, SCREEN_HEIGHT - 14);
  display.print("Press any button to begin");

  _pollAny();
  soundClick();
}

// ── Step 1: Device Name ───────────────────────────────────────────────────────
static void _stepDeviceName() {
  _header("Device Name");

  display.setTextColor(COLOR_WHITE);
  display.setTextSize(1);
  display.setCursor(8, OB_BODY_Y + 4);
  display.print("What should we call this device?");

  display.setTextColor(COLOR_GREY);
  display.setCursor(8, OB_BODY_Y + 20);
  display.print("Current: ");
  display.setTextColor(gHighlightColor);
  display.print(_cfg.deviceName[0] ? _cfg.deviceName : "(none)");

  _hint("MID = open keyboard");

  // Wait for mid tap to open keyboard
  while (true) {
    buttonsUpdate();
    BtnEvent e = buttonGetEvent();
    if (e == BTN_MID_TAP) break;
    delay(10);
  }

  _runKeyboard(false);

  if (_kbResult[0] != 0) {
    strncpy(_cfg.deviceName, _kbResult, 31);
    _cfg.deviceName[31] = 0;
  }
  if (_cfg.deviceName[0] == 0) {
    strncpy(_cfg.deviceName, "KRX-Zero", 31);
  }

  soundConfirm();
}

// ── Step 2+3+4: WiFi Setup ────────────────────────────────────────────────────
#define WIFI_MAX_NETS 12

static char _wifiSSIDs[WIFI_MAX_NETS][33];
static int8_t _wifiEncType[WIFI_MAX_NETS]; // 0=open, 1=secured
static int    _wifiCount = 0;

static void _stepWifiScan() {
  _header("WiFi Setup");

  display.setTextColor(COLOR_WHITE);
  display.setTextSize(1);
  display.setCursor(8, OB_BODY_Y + 4);
  display.print("Scanning for networks...");

  WiFi.disconnect();
  delay(100);
  int n = WiFi.scanNetworks();
  _wifiCount = 0;

  if (n > 0) {
    for (int i = 0; i < n && _wifiCount < WIFI_MAX_NETS; i++) {
      strncpy(_wifiSSIDs[_wifiCount], WiFi.SSID(i), 32);
      _wifiSSIDs[_wifiCount][32] = 0;
      _wifiEncType[_wifiCount] = (WiFi.encryptionType(i) == ENC_TYPE_NONE) ? 0 : 1;
      _wifiCount++;
    }
  }
}

static bool _stepWifiSelect() {
  // Returns false if user skipped
  _header("WiFi Setup");

  if (_wifiCount == 0) {
    display.setTextColor(COLOR_GREY);
    display.setTextSize(1);
    display.setCursor(8, OB_BODY_Y + 10);
    display.print("No networks found.");
    display.setCursor(8, OB_BODY_Y + 26);
    display.print("You can connect later in Settings.");
    _hint("MID = skip");
    while (true) {
      buttonsUpdate();
      BtnEvent e = buttonGetEvent();
      if (e == BTN_MID_TAP || e == BTN_DN_TAP) break;
      delay(10);
    }
    soundClick();
    return false;
  }

  int8_t sel = 0;
  const uint8_t VISIBLE = 6;

  auto drawList = [&]() {
    tftFillRect(0, OB_BODY_Y, SCREEN_WIDTH, OB_HINT_Y - OB_BODY_Y, COLOR_BLACK);
    for (uint8_t i = 0; i < VISIBLE; i++) {
      int8_t idx = sel - (VISIBLE / 2) + i;
      if (idx < 0 || idx >= _wifiCount) continue;
      uint16_t y = OB_BODY_Y + i * 18;
      bool active = (idx == sel);
      if (active) tftFillRect(0, y - 1, SCREEN_WIDTH, 17, COLOR_DARKGREY);
      display.setTextColor(active ? gAccentColor : COLOR_WHITE);
      display.setTextSize(1);
      display.setCursor(10, y + 4);
      display.print(_wifiSSIDs[idx]);
      display.setTextColor(COLOR_GREY);
      display.setCursor(SCREEN_WIDTH - 30, y + 4);
      display.print(_wifiEncType[idx] ? "[*]" : "[ ]");
    }
    _hint("ENC=scroll  MID=pick  DN=skip");
  };

  drawList();

  while (true) {
    buttonsUpdate();
    BtnEvent e = buttonGetEvent();
    if (e == BTN_ENC_CW && sel < _wifiCount - 1) { sel++; drawList(); soundClick(); }
    if (e == BTN_ENC_CCW && sel > 0)              { sel--; drawList(); soundClick(); }
    if (e == BTN_MID_TAP) {
      strncpy(_cfg.wifiSSID, _wifiSSIDs[sel], 32);
      soundConfirm();
      return true;
    }
    if (e == BTN_DN_TAP) {
      soundClick();
      return false;
    }
    delay(10);
  }
}

static void _stepWifiPassword(bool needPassword) {
  if (!needPassword) {
    _cfg.wifiPass[0] = 0;
    return;
  }

  _header("WiFi Password");

  display.setTextColor(COLOR_WHITE);
  display.setTextSize(1);
  display.setCursor(8, OB_BODY_Y + 4);
  display.print("Network: ");
  display.setTextColor(gHighlightColor);
  display.print(_cfg.wifiSSID);

  display.setTextColor(COLOR_GREY);
  display.setCursor(8, OB_BODY_Y + 22);
  display.print("Press MID to enter password");
  display.setCursor(8, OB_BODY_Y + 38);
  display.print("or DN to skip WiFi setup");

  _hint("MID = enter password  DN = skip");

  while (true) {
    buttonsUpdate();
    BtnEvent e = buttonGetEvent();
    if (e == BTN_MID_TAP) {
      _runKeyboard(true);
      strncpy(_cfg.wifiPass, _kbResult, 64);
      _cfg.wifiPass[64] = 0;
      soundConfirm();
      return;
    }
    if (e == BTN_DN_TAP) {
      _cfg.wifiSSID[0] = 0;
      _cfg.wifiPass[0] = 0;
      soundClick();
      return;
    }
    delay(10);
  }
}

// ── Step 5: Theme Picker ──────────────────────────────────────────────────────
static void _stepTheme() {
  int8_t sel = _cfg.themeIdx;

  auto drawTheme = [&]() {
    tftFillRect(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, COLOR_BLACK);

    // Title using current preview accent
    display.setTextColor(gThemes[sel].accent);
    display.setTextSize(1);
    display.setCursor(8, OB_TITLE_Y);
    display.print("Choose a Theme");
    tftFillRect(0, OB_SEP_Y, SCREEN_WIDTH, 1, gThemes[sel].highlight);

    // Theme name
    display.setTextSize(2);
    display.setTextColor(gThemes[sel].accent);
    display.setCursor(12, 42);
    display.print(gThemes[sel].name);

    // Accent swatch
    tftFillRect(12,  84, 60, 30, gThemes[sel].accent);
    tftFillRect(80,  84, 60, 30, gThemes[sel].highlight);
    tftFillRect(148, 84, 60, 30, COLOR_DARKGREY);

    display.setTextSize(1);
    display.setTextColor(COLOR_GREY);
    display.setCursor(12,  118); display.print("Accent");
    display.setCursor(80,  118); display.print("Highlight");
    display.setCursor(148, 118); display.print("BG");

    // Fake mini status bar with theme colours
    tftFillRect(0, 200, SCREEN_WIDTH, 20, COLOR_DARKGREY);
    display.setTextColor(gThemes[sel].accent);
    display.setCursor(8, 207);  display.print(_cfg.deviceName);
    display.setTextColor(gThemes[sel].highlight);
    display.setCursor(SCREEN_WIDTH - 60, 207); display.print("12:34");

    // Progress dots
    uint16_t dotX = (SCREEN_WIDTH - THEME_COUNT * 14) / 2;
    for (uint8_t i = 0; i < THEME_COUNT; i++) {
      uint16_t col = (i == (uint8_t)sel) ? gThemes[sel].accent : COLOR_GREY;
      tftFillRect(dotX + i * 14, 235, 8, 8, col);
    }

    display.setTextColor(COLOR_GREY);
    display.setTextSize(1);
    display.setCursor(8, SCREEN_HEIGHT - 14);
    display.print("ENC=scroll  MID=select");
  };

  drawTheme();

  while (true) {
    buttonsUpdate();
    BtnEvent e = buttonGetEvent();
    if (e == BTN_ENC_CW && sel < THEME_COUNT - 1) { sel++; drawTheme(); soundClick(); }
    if (e == BTN_ENC_CCW && sel > 0)               { sel--; drawTheme(); soundClick(); }
    if (e == BTN_MID_TAP) {
      _cfg.themeIdx = sel;
      themeApply(sel);
      soundConfirm();
      return;
    }
    delay(10);
  }
}

// ── Step 6: Done ──────────────────────────────────────────────────────────────
static void _stepDone() {
  tftFillRect(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, COLOR_BLACK);

  display.setTextSize(2);
  display.setTextColor(gAccentColor);
  display.setCursor(20, 60);
  display.print("All done!");

  display.setTextSize(1);
  display.setTextColor(COLOR_WHITE);
  display.setCursor(8, 110);
  display.print("Device: "); display.print(_cfg.deviceName);

  if (_cfg.wifiSSID[0]) {
    display.setCursor(8, 128);
    display.print("WiFi:   "); display.print(_cfg.wifiSSID);
  } else {
    display.setTextColor(COLOR_GREY);
    display.setCursor(8, 128);
    display.print("WiFi:   (not configured)");
  }

  display.setTextColor(COLOR_WHITE);
  display.setCursor(8, 146);
  display.print("Theme:  "); display.print(gThemes[_cfg.themeIdx].name);

  display.setTextColor(COLOR_GREY);
  display.setCursor(8, SCREEN_HEIGHT - 14);
  display.print("Saving...");

  // Persist to flash
  _cfg.magic         = ONBOARD_MAGIC;
  _cfg.screenTimeout = 2;   // default: 1 minute
  _cfg.lockEnabled   = 0;
  _cfg.lockLen       = 0;
  memset(_cfg.lockSeq, 0, sizeof(_cfg.lockSeq));
  onboardSave(&_cfg);

  _waitMs(600);

  display.setTextColor(gAccentColor);
  tftFillRect(0, SCREEN_HEIGHT - 16, SCREEN_WIDTH, 16, COLOR_BLACK);
  display.setCursor(8, SCREEN_HEIGHT - 14);
  display.print("Saved! Starting...");
  soundConfirm();
  _waitMs(900);
}

// ── Public API ────────────────────────────────────────────────────────────────

void themeApply(uint8_t idx) {
  if (idx >= THEME_COUNT) idx = 0;
  gAccentColor    = gThemes[idx].accent;
  gHighlightColor = gThemes[idx].highlight;
}

void onboardingCheck() {
  flashGet(ONBOARD_FLASH_OFFSET, &_cfg, sizeof(_cfg));

  if (_cfg.magic == ONBOARD_MAGIC) {
    // Already onboarded — just restore settings
    themeApply(_cfg.themeIdx);
    displaySetBrightness(_cfg.brightness > 0 ? _cfg.brightness : 80);
    return;
  }

  // First boot — fill in safe defaults then run wizard
  memset(&_cfg, 0, sizeof(_cfg));
  strncpy(_cfg.deviceName, "KRX-Zero", 31);
  _cfg.themeIdx   = 0;
  _cfg.brightness = 80;
  themeApply(0);

  _stepWelcome();
  _stepDeviceName();
  _stepWifiScan();
  bool picked = _stepWifiSelect();
  if (picked) {
    // Determine if network needs a password
    int8_t encIdx = -1;
    for (int i = 0; i < _wifiCount; i++) {
      if (strcmp(_wifiSSIDs[i], _cfg.wifiSSID) == 0) { encIdx = i; break; }
    }
    bool needsPass = (encIdx < 0) || (_wifiEncType[encIdx] != 0);
    _stepWifiPassword(needsPass);
  }
  _stepTheme();
  _stepDone();

  displaySetBrightness(_cfg.brightness);
}

void onboardSave(const OnboardConfig* cfg) {
  flashPut(ONBOARD_FLASH_OFFSET, cfg, sizeof(OnboardConfig));
  if (cfg != &_cfg) _cfg = *cfg; // keep live copy in sync
}

void onboardReset() {
  memset(&_cfg, 0, sizeof(_cfg));
  flashPut(ONBOARD_FLASH_OFFSET, &_cfg, sizeof(OnboardConfig));
}

OnboardConfig* onboardConfig()              { return &_cfg; }
const char*    onboardGetDeviceName()       { return _cfg.deviceName; }
uint8_t        onboardGetTheme()            { return _cfg.themeIdx;   }
uint8_t        onboardGetBrightness()       { return _cfg.brightness; }
bool           onboardGetWifi(char* s, char* p) {
  if (!_cfg.wifiSSID[0]) return false;
  strncpy(s, _cfg.wifiSSID, 32); s[32] = 0;
  strncpy(p, _cfg.wifiPass, 64); p[64] = 0;
  return true;
}