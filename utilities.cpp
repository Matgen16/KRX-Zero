// ============================================================================
// utilities.cpp — Device Info, Timer, QR Code, Base64, Pomodoro
// ============================================================================
#include "menu.h"
#include "display.h"
#include "sound.h"
#include "statusbar.h"
#include <WiFi.h>

// Forward declaration — clearContentArea() is defined in menu.cpp
void clearContentArea(); 

#define STATUS_BAR_H 14

// =============================================================================
// DEVICE INFO
// =============================================================================
static uint8_t _deviceInfoPage = 0;
#define DEVICE_INFO_PAGES 3

static void _deviceInfoDrawPage() {
  clearContentArea();
  display.setTextColor(COLOR_ORANGE);
  display.setTextSize(1);
  display.setCursor(4, STATUS_BAR_H + 2);
  display.print("Device Info - Page ");
  display.print(_deviceInfoPage + 1);
  display.print("/");
  display.print(DEVICE_INFO_PAGES);
  
  tftFillRect(0, STATUS_BAR_H + 12, SCREEN_WIDTH, 1, COLOR_GREY);
  
  display.setTextColor(COLOR_WHITE);
  display.setTextSize(1);
  uint16_t y = STATUS_BAR_H + 20;
  
  switch (_deviceInfoPage) {
    case 0: {
      // System info
      display.setCursor(4, y);
      display.print("MCU: AmebaD (BW16)");
      y += 16;
      
      display.setCursor(4, y);
      display.print("Flash: 2MB"); 
      y += 16;
      
      display.setCursor(4, y);
      display.print("RAM Free: ");
      // BW16 doesn't expose free heap easily; show a fixed value
      // (You can implement actual heap tracking if needed)
      display.print("~");
      display.print(50);  // Approximate, adjust based on your BW16
      display.print("KB");
      y += 16;
      
      display.setCursor(4, y);
      display.print("Uptime: ");
      uint32_t ms = millis();
      uint32_t sec = ms / 1000;
      uint32_t min = sec / 60;
      uint32_t hrs = min / 60;
      display.print(hrs);
      display.print("h ");
      display.print(min % 60);
      display.print("m");
      break;
    }
    case 1: {
      // WiFi info
      display.setCursor(4, y);
      display.print("SSID: ");
      display.print(WiFi.SSID());
      y += 16;
      
      display.setCursor(4, y);
      display.print("RSSI: ");
      display.print(WiFi.RSSI());
      display.print(" dBm");
      y += 16;
      
      display.setCursor(4, y);
      display.print("IP: ");
      display.print(WiFi.localIP());
      y += 16;
      
      display.setCursor(4, y);
      display.print("MAC: ");
      uint8_t mac[6];
      WiFi.macAddress(mac);
      char macStr[18];
      snprintf(macStr, sizeof(macStr), "%02X:%02X:%02X:%02X:%02X:%02X",
               mac[0], mac[1], mac[2], mac[3], mac[4], mac[5]);
      display.print(macStr);
      break;
    }
    case 2: {
      // Build info
      display.setCursor(4, y);
      display.print("Firmware: KRX-Zero");
      y += 16;
      
      display.setCursor(4, y);
      display.print("Build: ");
      display.print(__DATE__);
      y += 16;
      
      display.setCursor(4, y);
      display.print("Display: 320x240");
      y += 16;
      
      display.setCursor(4, y);
      display.print("Status: Active");
      break;
    }
  }
  
  display.setTextColor(COLOR_GREY);
  display.setCursor(4, SCREEN_HEIGHT - 10);
  display.print("ENC=scroll  MID=back");
  drawStatusBar();
}

static void deviceInfoEnter() {
  _deviceInfoPage = 0;
  _deviceInfoDrawPage();
}

static void deviceInfoUpdate(BtnEvent e) {
  if (e == BTN_ENC_CW && _deviceInfoPage > 0) {
    _deviceInfoPage--;
    _deviceInfoDrawPage();
    soundClick();
  } else if (e == BTN_ENC_CCW && _deviceInfoPage < DEVICE_INFO_PAGES - 1) {
    _deviceInfoPage++;
    _deviceInfoDrawPage();
    soundClick();
  } else if (e == BTN_MID_TAP) {
    soundConfirm();
    appExit();
  }
}

static void deviceInfoExit() {}
const App appDevice = { "Device Info", deviceInfoEnter, deviceInfoUpdate, deviceInfoExit };

// =============================================================================
// TIMER
// =============================================================================
static uint32_t _timerDuration     = 0;  // ms
static uint32_t _timerStartTime    = 0;
static bool     _timerRunning      = false;
static uint8_t  _timerMenuSel      = 0;
static const uint16_t _timerPresets[] = { 60, 300, 600, 900, 1800, 3600 };
#define TIMER_PRESET_COUNT 6

static const char* _timerPresetLabels[] = {
  "1 min", "5 min", "10 min", "15 min", "30 min", "1 hour"
};

static void _timerDrawMenu() {
  clearContentArea();
  display.setTextColor(COLOR_ORANGE);
  display.setTextSize(1);
  display.setCursor(4, STATUS_BAR_H + 2);
  display.print("Timer");
  
  tftFillRect(0, STATUS_BAR_H + 12, SCREEN_WIDTH, 1, COLOR_GREY);
  
  uint16_t y = STATUS_BAR_H + 20;
  for (uint8_t i = 0; i < TIMER_PRESET_COUNT; i++) {
    display.setTextColor(i == _timerMenuSel ? COLOR_CYAN : COLOR_WHITE);
    display.setCursor(4, y);
    display.print(i == _timerMenuSel ? "> " : "  ");
    display.print(_timerPresetLabels[i]);
    y += 24;
  }
  
  display.setTextColor(COLOR_GREY);
  display.setCursor(4, SCREEN_HEIGHT - 10);
  display.print("ENC=select  MID=start");
  drawStatusBar();
}

static uint32_t _timerLastDrawnRemaining = UINT32_MAX; // sentinel

static void _timerDrawActive() {
  uint32_t elapsed    = millis() - _timerStartTime;
  uint32_t remaining  = (_timerDuration > elapsed) ? (_timerDuration - elapsed) : 0;
  // Only redraw when the displayed second changes — avoids 100 full redraws/sec
  uint32_t displaySec = remaining / 1000;
  if (displaySec == _timerLastDrawnRemaining && _timerRunning) return;
  _timerLastDrawnRemaining = displaySec;

  tftFillRect(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, COLOR_BLACK);

  display.setTextColor(COLOR_ORANGE);
  display.setTextSize(2);
  display.setCursor(80, 100);

  uint32_t mins = remaining / 60000;
  uint32_t secs = (remaining % 60000) / 1000;

  if (mins < 10) display.print("0");
  display.print(mins);
  display.print(":");
  if (secs < 10) display.print("0");
  display.print(secs);

  display.setTextSize(1);
  display.setTextColor(COLOR_GREY);
  display.setCursor(4, SCREEN_HEIGHT - 10);
  display.print(_timerRunning ? "MID=stop" : "MID=resume");

  drawStatusBar();
}

static void timerEnter() {
  _timerRunning = false;
  _timerLastDrawnRemaining = UINT32_MAX; // force redraw on first update
  _timerMenuSel = 0;
  _timerDrawMenu();
}

static void timerUpdate(BtnEvent e) {
  if (!_timerRunning) {
    if (e == BTN_ENC_CW && _timerMenuSel > 0) {
      _timerMenuSel--;
      _timerDrawMenu();
      soundClick();
    } else if (e == BTN_ENC_CCW && _timerMenuSel < TIMER_PRESET_COUNT - 1) {
      _timerMenuSel++;
      _timerDrawMenu();
      soundClick();
    } else if (e == BTN_MID_TAP) {
      _timerDuration = _timerPresets[_timerMenuSel] * 1000;
      _timerStartTime = millis();
      _timerRunning = true;
      soundConfirm();
      _timerDrawActive();
    }
  } else {
    if (e == BTN_MID_TAP) {
      _timerRunning = false;
      _timerDrawActive();
      soundClick();
    }
    
    // Check if timer finished
    uint32_t elapsed = millis() - _timerStartTime;
    if (elapsed >= _timerDuration) {
      _timerRunning = false;
      for (int i = 0; i < 3; i++) {
        soundConfirm();
        delay(200);
      }
    }
  }
  
  if (_timerRunning) {
    _timerDrawActive();
  }
}

static void timerExit() {}
const App appTimer = { "Timer", timerEnter, timerUpdate, timerExit };

// =============================================================================
// QR CODE GENERATOR
// =============================================================================
static char _qrBuffer[256] = "https://example.com";
static bool _qrEditing = false;
static uint8_t _qrEditPos = 0;

static void _qrDrawCode(const char* text) {
  clearContentArea();
  
  display.setTextColor(COLOR_ORANGE);
  display.setTextSize(1);
  display.setCursor(4, STATUS_BAR_H + 2);
  display.print("QR Code");
  
  tftFillRect(0, STATUS_BAR_H + 12, SCREEN_WIDTH, 1, COLOR_GREY);
  
  if (strlen(text) > 0) {
    display.setTextColor(COLOR_WHITE);
    display.setCursor(4, STATUS_BAR_H + 20);
    display.print("Data:");
    
    uint16_t y = STATUS_BAR_H + 40;
    const char* p = text;
    char line[40];
    uint8_t lineIdx = 0;
    
    while (*p && y < SCREEN_HEIGHT - 30) {
      if (*p == ' ' || lineIdx >= 38) {
        line[lineIdx] = 0;
        display.setCursor(4, y);
        display.print(line);
        y += 14;
        lineIdx = 0;
        if (*p == ' ') p++;
      } else {
        line[lineIdx++] = *p++;
      }
    }
    if (lineIdx > 0) {
      line[lineIdx] = 0;
      display.setCursor(4, y);
      display.print(line);
    }
  }
  
  display.setTextColor(COLOR_GREY);
  display.setCursor(4, SCREEN_HEIGHT - 10);
  if (_qrEditing) {
    display.print("ENC=char  MID=done");
  } else {
    display.print("MID=edit");
  }
  drawStatusBar();
}

static void _onQrTextEntered(const char* text) {
  strncpy(_qrBuffer, text, sizeof(_qrBuffer) - 1);
  _qrBuffer[sizeof(_qrBuffer) - 1] = 0;
  _qrEditing = false;
  _qrDrawCode(_qrBuffer);
}

static void qrCodeEnter() {
  _qrEditing = false;
  _qrEditPos = strlen(_qrBuffer);
  _qrDrawCode(_qrBuffer);
}

static void qrCodeUpdate(BtnEvent e) {
  // Route all events to the keyboard while it is active
  if (kbIsActive()) { kbUpdate(e); return; }

  if (e == BTN_MID_TAP) {
    _qrEditing = true;
    soundClick();
    kbOpen(false, _onQrTextEntered);
  }
}

static void qrCodeExit() {}
const App appQRCode = { "QR Code", qrCodeEnter, qrCodeUpdate, qrCodeExit };

// =============================================================================
// BASE64 ENCODER/DECODER
// =============================================================================
static char _b64Input[128] = "";
static char _b64Output[256] = "";
static uint8_t _b64Mode = 0;  // 0=encode, 1=decode
static bool _b64Editing = false;

static const char B64_CHARS[] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";

static void _b64Encode(const char* src, char* dst, size_t maxlen) {
  uint32_t val = 0;
  int bits = 0;
  size_t dstPos = 0;
  
  while (*src && dstPos < maxlen - 1) {
    val = (val << 8) | (uint8_t)*src++;
    bits += 8;
    
    while (bits >= 6 && dstPos < maxlen - 1) {
      bits -= 6;
      uint8_t idx = (val >> bits) & 0x3F;
      dst[dstPos++] = B64_CHARS[idx];
    }
  }
  
  if (bits > 0 && dstPos < maxlen - 1) {
    uint8_t idx = (val << (6 - bits)) & 0x3F;
    dst[dstPos++] = B64_CHARS[idx];
  }
  
  while ((dstPos % 4) && dstPos < maxlen - 1) {
    dst[dstPos++] = '=';
  }
  
  dst[dstPos] = 0;
}

static void _b64Decode(const char* src, char* dst, size_t maxlen) {
  uint32_t val = 0;
  int bits = 0;
  size_t dstPos = 0;
  
  while (*src && *src != '=' && dstPos < maxlen - 1) {
    const char* p = strchr(B64_CHARS, *src++);
    if (!p) continue;
    
    uint8_t idx = p - B64_CHARS;
    val = (val << 6) | idx;
    bits += 6;
    
    if (bits >= 8) {
      bits -= 8;
      uint8_t byte = (val >> bits) & 0xFF;
      dst[dstPos++] = byte;
    }
  }
  
  dst[dstPos] = 0;
}

static void _b64DrawScreen() {
  clearContentArea();
  
  display.setTextColor(COLOR_ORANGE);
  display.setTextSize(1);
  display.setCursor(4, STATUS_BAR_H + 2);
  display.print("Base64 - ");
  display.print(_b64Mode == 0 ? "Encode" : "Decode");
  
  tftFillRect(0, STATUS_BAR_H + 12, SCREEN_WIDTH, 1, COLOR_GREY);
  
  display.setTextColor(COLOR_WHITE);
  display.setCursor(4, STATUS_BAR_H + 20);
  display.print("Input:");
  
  uint16_t y = STATUS_BAR_H + 35;
  tftFillRect(4, y, SCREEN_WIDTH - 8, 30, COLOR_BLACK);
  display.drawRect(4, y, SCREEN_WIDTH - 8, 30, COLOR_GREY);
  display.setCursor(8, y + 4);
  display.setTextColor(COLOR_CYAN);
  
  char displayStr[40];
  strncpy(displayStr, _b64Input, 39);
  displayStr[39] = 0;
  if (strlen(displayStr) > 37) {
    displayStr[37] = '.';
    displayStr[38] = '.';
    displayStr[39] = 0;
  }
  display.print(displayStr);
  
  display.setTextColor(COLOR_WHITE);
  display.setCursor(4, y + 38);
  display.print("Output:");
  
  y += 53;
  tftFillRect(4, y, SCREEN_WIDTH - 8, 60, COLOR_BLACK);
  display.drawRect(4, y, SCREEN_WIDTH - 8, 60, COLOR_GREY);
  display.setCursor(8, y + 4);
  display.setTextColor(COLOR_YELLOW);
  
  const char* p = _b64Output;
  uint16_t outY = y + 4;
  while (*p && outY < y + 56) {
    display.setCursor(8, outY);
    char line[37];
    uint8_t i = 0;
    while (*p && i < 35) line[i++] = *p++;
    line[i] = 0;
    display.print(line);
    outY += 12;
  }
  
  display.setTextColor(COLOR_GREY);
  display.setCursor(4, SCREEN_HEIGHT - 10);
  if (_b64Editing) {
    display.print("ENC=switch  MID=done");
  } else {
    display.print("MID=edit  UP=swap");
  }
  drawStatusBar();
}

static void _onB64InputEntered(const char* text) {
  strncpy(_b64Input, text, sizeof(_b64Input) - 1);
  _b64Input[sizeof(_b64Input) - 1] = 0;
  _b64Editing = false;
  if (_b64Mode == 0) {
    _b64Encode(_b64Input, _b64Output, sizeof(_b64Output));
  } else {
    _b64Decode(_b64Input, _b64Output, sizeof(_b64Output));
  }
  soundConfirm();
  _b64DrawScreen();
}

static void b64Enter() {
  _b64Editing = false;
  _b64Mode = 0;
  strcpy(_b64Input, "Hello");
  _b64Encode(_b64Input, _b64Output, sizeof(_b64Output));
  _b64DrawScreen();
}

static void b64Update(BtnEvent e) {
  // Route all events to the keyboard while it is active
  if (kbIsActive()) { kbUpdate(e); return; }

  if (e == BTN_MID_TAP) {
    _b64Editing = true;
    soundClick();
    kbOpen(false, _onB64InputEntered);
  } else if (e == BTN_UP_TAP) {
    _b64Mode = 1 - _b64Mode;
    if (_b64Mode == 0) {
      _b64Encode(_b64Input, _b64Output, sizeof(_b64Output));
    } else {
      _b64Decode(_b64Input, _b64Output, sizeof(_b64Output));
    }
    soundClick();
    _b64DrawScreen();
  }
}

static void b64Exit() {}
const App appb64 = { "Base64", b64Enter, b64Update, b64Exit };

// =============================================================================
// POMODORO TIMER
// =============================================================================
static uint8_t _pomState = 0;  // 0=menu, 1=work, 2=break
static uint16_t _pomWorkMin = 25;
static uint16_t _pomBreakMin = 5;
static uint32_t _pomStartTime = 0;
static bool _pomRunning = false;
static uint8_t _pomSessions = 0;
static uint8_t _pomMenuSel = 0;

static void _pomDrawMenu() {
  clearContentArea();
  
  display.setTextColor(COLOR_ORANGE);
  display.setTextSize(1);
  display.setCursor(4, STATUS_BAR_H + 2);
  display.print("Pomodoro");
  
  tftFillRect(0, STATUS_BAR_H + 12, SCREEN_WIDTH, 1, COLOR_GREY);
  
  uint16_t y = STATUS_BAR_H + 20;
  
  display.setTextColor(COLOR_WHITE);
  display.setCursor(4, y);
  display.print("Work: ");
  display.print(_pomWorkMin);
  display.print(" min");
  y += 24;
  
  display.setCursor(4, y);
  display.print("Break: ");
  display.print(_pomBreakMin);
  display.print(" min");
  y += 24;
  
  display.setCursor(4, y);
  display.print("Sessions: ");
  display.print(_pomSessions);
  y += 24;
  
  display.setTextColor(_pomMenuSel == 0 ? COLOR_CYAN : COLOR_WHITE);
  display.setCursor(4, y);
  display.print(_pomMenuSel == 0 ? "> Start" : "  Start");
  y += 24;
  
  display.setTextColor(_pomMenuSel == 1 ? COLOR_CYAN : COLOR_WHITE);
  display.setCursor(4, y);
  display.print(_pomMenuSel == 1 ? "> Reset" : "  Reset");
  
  display.setTextColor(COLOR_GREY);
  display.setCursor(4, SCREEN_HEIGHT - 10);
  display.print("ENC=select  MID=pick");
  drawStatusBar();
}

static uint32_t _pomLastDrawnSec = UINT32_MAX; // sentinel — force first draw

static void _pomDrawSession(bool isWork) {
  uint32_t elapsed   = (millis() - _pomStartTime) / 1000;
  uint32_t totalSec  = isWork ? (_pomWorkMin * 60u) : (_pomBreakMin * 60u);
  uint32_t remaining = (totalSec > elapsed) ? (totalSec - elapsed) : 0;

  // Only repaint when the second digit actually changes
  if (remaining == _pomLastDrawnSec && _pomRunning) return;
  _pomLastDrawnSec = remaining;

  tftFillRect(0, 0, SCREEN_WIDTH, SCREEN_HEIGHT, COLOR_BLACK);

  display.setTextColor(isWork ? COLOR_RED : COLOR_GREEN);
  display.setTextSize(2);
  display.setCursor(60, 60);
  display.print(isWork ? "WORK" : "BREAK");

  display.setTextColor(COLOR_ORANGE);
  display.setTextSize(2);

  uint32_t mins = remaining / 60;
  uint32_t secs = remaining % 60;

  display.setCursor(80, 130);
  if (mins < 10) display.print("0");
  display.print(mins);
  display.print(":");
  if (secs < 10) display.print("0");
  display.print(secs);

  display.setTextColor(COLOR_GREY);
  display.setTextSize(1);
  display.setCursor(4, SCREEN_HEIGHT - 10);
  display.print(_pomRunning ? "MID=pause" : "MID=resume");

  drawStatusBar();
}

static void pomodoroEnter() {
  _pomState = 0;
  _pomMenuSel = 0;
  _pomRunning = false;
  _pomSessions = 0;
  _pomLastDrawnSec = UINT32_MAX; // force redraw on first update
  _pomDrawMenu();
}

static void pomodoroUpdate(BtnEvent e) {
  if (_pomState == 0) {
    if (e == BTN_ENC_CW && _pomMenuSel > 0) {
      _pomMenuSel--;
      _pomDrawMenu();
      soundClick();
    } else if (e == BTN_ENC_CCW && _pomMenuSel < 1) {
      _pomMenuSel++;
      _pomDrawMenu();
      soundClick();
    } else if (e == BTN_MID_TAP) {
      if (_pomMenuSel == 0) {
        _pomState = 1;  
        _pomStartTime = millis();
        _pomRunning = true;
        soundConfirm();
        _pomDrawSession(true);
      } else {
        _pomSessions = 0;
        soundClick();
        _pomDrawMenu();
      }
    }
  } else {
    if (e == BTN_MID_TAP) {
      _pomRunning = !_pomRunning;
      if (_pomRunning) {
        _pomStartTime = millis();
      }
      soundClick();
    }
    
    uint32_t elapsed = (millis() - _pomStartTime) / 1000;
    uint32_t totalSec = (_pomState == 1) ? (_pomWorkMin * 60) : (_pomBreakMin * 60);
    
    if (elapsed >= totalSec && _pomRunning) {
      _pomRunning = false;
      for (int i = 0; i < 2; i++) {
        soundConfirm();
        delay(300);
      }
      
      if (_pomState == 1) {
        _pomState = 2;
        _pomSessions++;
        _pomStartTime = millis();
        _pomRunning = true;
      } else {
        _pomState = 0;
        _pomMenuSel = 0;
        _pomRunning = false;
        _pomDrawMenu();
        return;
      }
    }
  }
  
  if (_pomState > 0) {
    _pomDrawSession(_pomState == 1);
  }
}

static void pomodoroExit() {}
const App appPomodoro = { "Pomodoro", pomodoroEnter, pomodoroUpdate, pomodoroExit };