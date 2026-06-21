#include <algorithm>
using std::min;
using std::max;

#include "onboarding.h"
#include "statusbar.h"
#include "toast.h"
#include "PowerSave.h"
// ============================================================================
// app.cpp — App lifecycle + navigation stack + power-off popup
// ============================================================================
#include "app.h"
#include "display.h"
#include "sound.h"
#include "buttons.h"
#include "menu.h"
#include "ui_design.h"

#define CMD_POWER_OFF   0x80
#define CMD_SAVE_STATE  0x81

#ifndef CONTENT_Y
  #define CONTENT_Y     44  // STATUS_BAR_H (16) + HEADER_H (28)
#endif
#ifndef ROW_H
  #define ROW_H         42  // Row height matching custom rows
#endif
#ifndef ICON_PAD
  #define ICON_PAD      8
#endif
#ifndef LABEL_X
  #define LABEL_X       36
#endif
#define MENU_Y_START CONTENT_Y     
#define MENU_ROW_H   ROW_H         
#define ARROW_X      ICON_PAD
#define MENU_LABEL_X LABEL_X
extern const App appMainMenu;

static const App* _current    = nullptr;
static uint32_t   _lastInput  = 0;
static bool       _blOff      = false;   // backlight sleeping
static uint8_t    _lastBatt   = 0xFF;    // for battery warning hysteresis

static const uint32_t _TIMEOUT_MS[] = {0,30000,60000,120000,300000};

// ── App launch/exit ───────────────────────────────────────────────────────────

void appManagerInit() { _current = nullptr; }

void appLaunch(const App* app) {
  if (!app) return;
  if (_current && _current->onExit) _current->onExit();
  _current = app;
  if (_current->onEnter) _current->onEnter();
}

// Return to main menu WITHOUT resetting menu folder/selection state.
// The menu uses static vars (_folder, _selected) so they persist automatically.
void appExit() {
  if (_current && _current->onExit) _current->onExit();
  _current = nullptr;
  soundBack();
  appLaunch(&appMainMenu);
}

const App* appCurrent() { return _current; }

// ── Power-off popup ───────────────────────────────────────────────────────────

void appPowerOff() {
  // Draw the popup
  auto draw = [](uint8_t sel) {
    tftFillRect(0, STATUS_BAR_H, SCREEN_WIDTH, SCREEN_HEIGHT - STATUS_BAR_H, COLOR_BLACK);

    uint16_t bx = 16, by = STATUS_BAR_H + 50, bw = 208, bh = 110;
    tftFillRect(bx, by, bw, bh, RGB565(15,10,10));
    display.drawRoundRect(bx, by, bw, bh, CARD_RADIUS, TEXT_ERROR);

    display.setTextSize(2);
    display.setTextColor(TEXT_ERROR);
    display.setCursor(bx + 14, by + 12);
    display.print("Power Off?");

    display.setTextSize(1);
    display.setTextColor(TEXT_SECONDARY);
    display.setCursor(bx + 14, by + 38);
    display.print("BW16 enters deep sleep.");
    display.setCursor(bx + 14, by + 50);
    display.print("Press ENABLE to wake.");

    // Two buttons: Cancel (default) | Power Off
    uint16_t btn1x = bx + 10, btn2x = bx + bw/2 + 4, btny = by + bh - 30, btnw = bw/2 - 14, btnh = 20;

    uint16_t c1bg = (sel == 0) ? gAccentColor    : BG_SEPARATOR;
    uint16_t c2bg = (sel == 1) ? TEXT_ERROR       : BG_SEPARATOR;
    uint16_t c1fg = (sel == 0) ? COLOR_BLACK      : TEXT_PRIMARY;
    uint16_t c2fg = (sel == 1) ? COLOR_WHITE      : TEXT_ERROR;

    display.fillRoundRect(btn1x, btny, btnw, btnh, 3, c1bg);
    display.fillRoundRect(btn2x, btny, btnw, btnh, 3, c2bg);

    display.setTextSize(1);
    display.setTextColor(c1fg);
    display.setCursor(btn1x + (btnw - 36)/2, btny + 6); display.print("Cancel");
    display.setTextColor(c2fg);
    display.setCursor(btn2x + (btnw - 54)/2, btny + 6); display.print("Power Off");

    drawStatusBar();
  };

  uint8_t sel = 0;   // 0=Cancel (default), 1=Power Off
  draw(sel);
  soundClick();

  while (true) {
    buttonsUpdate();
    BtnEvent e = buttonGetEvent();

    // Encoder left/right moves between options
    if (e == BTN_ENC_CW  && sel == 0) { sel = 1; draw(sel); soundClick(); }
    if (e == BTN_ENC_CCW && sel == 1) { sel = 0; draw(sel); soundClick(); }

    if (e == BTN_MID_TAP) {
      if (sel == 0) {
        // Cancel — redraw whatever was underneath
        soundBack();
        if (_current && _current->onEnter) _current->onEnter();
        return;
      } else {
        // Power Off → BW16 deep sleep
        soundConfirm();

        // Show shutdown screen
        tftFillRect(0, STATUS_BAR_H, SCREEN_WIDTH, SCREEN_HEIGHT - STATUS_BAR_H, COLOR_BLACK);
        display.setTextColor(TEXT_SECONDARY); display.setTextSize(1);
        display.setCursor(20, SCREEN_HEIGHT/2 - 12);
        display.print("Saving state...");
        drawStatusBar();

        // Tell Feather which app to restore on next boot
        coprocSendPkt(CMD_SAVE_STATE, 0);
        delay(100);

        // Blank the display before sleeping
        display.setCursor(20, SCREEN_HEIGHT/2 + 2);
        display.print("Press ENABLE to wake.");
        delay(1200);
        displaySetBrightness(0);
        delay(50);

        // Enter deep sleep — wakes only via ENABLE pin (hardware reset).
        // NOTE: Ameba D deep sleep API differs from ESP32
        // For now, enter a low-power loop until hardware reset
        displaySetBrightness(0);
        // PowerSave.begin(DEEPSLEEP_MODE);  // Ameba D uses different API
        // PowerSave.activate();
        // Never reached; chip resets when ENABLE is pressed.
        while (true) delay(1000);
      }
    }

    // Any other press = cancel
    if (e == BTN_DN_TAP || e == BTN_BACK) {
      soundBack();
      if (_current && _current->onEnter) _current->onEnter();
      return;
    }

    delay(10);
  }
}

// ── Main update loop ──────────────────────────────────────────────────────────

void appManagerUpdate() {
  if (!_current) return;

  // ── Backlight timeout ────────────────────────────────────────────────────
  uint8_t ti = onboardConfig()->screenTimeout;
  uint32_t tms = (ti<5) ? _TIMEOUT_MS[ti] : 0;
  if (tms > 0 && !_blOff && (millis()-_lastInput) >= tms) {
    displaySetBrightness(0); _blOff = true;
  }

  // ── Battery warnings + critical shutdown ──────────────────────────────────
  uint8_t batt = coprocGetBattPct();
  if (batt != 0xFF && batt != _lastBatt) {
    if      (batt<=5  && (_lastBatt==0xFF||_lastBatt>5))  {
      toastShow("Critical battery!",TOAST_ERROR,4000);
      // Force shutdown at 5% to prevent data loss
      delay(4500);
      displaySetBrightness(0);
      delay(50);
      // PowerSave.begin(DEEPSLEEP_MODE);  // Ameba D uses different API
      // PowerSave.activate();  // triggers at critical battery
      while(true) delay(1000);  // Low power loop until hardware reset
    }
    else if (batt<=10 && (_lastBatt==0xFF||_lastBatt>10)) toastShow("Battery: 10%",TOAST_ERROR);
    else if (batt<=20 && (_lastBatt==0xFF||_lastBatt>20)) toastShow("Battery low: 20%",TOAST_WARN);
    _lastBatt = batt;
  }

  BtnEvent raw = buttonGetEvent();
  BtnEvent e   = raw;

  // Remap encoder to scroll events
  if (!kbIsActive()) {
    if (e == BTN_ENC_CW)  e = BTN_DN_TAP;
    if (e == BTN_ENC_CCW) e = BTN_UP_TAP;
  }

  // Wake backlight on any input
  if (raw != BTN_NONE) {
    _lastInput = millis();
    if (_blOff) {
      displaySetBrightness(onboardConfig()->brightness);
      _blOff = false;
      return;  // swallow the wakeup press
    }
  }

  // 5-second hold → power-off popup (global, works in any app)
  if (raw == BTN_MID_5S_HOLD) { appPowerOff(); return; }

  // Physical back button
  if (raw == BTN_DN_TAP && !kbIsActive()) {
    if (_current == &appMainMenu) {
      // Let the menu handle its own back (folder navigation)
      _current->onUpdate(BTN_BACK);
    } else {
      appExit();
    }
    return;
  }

  if (_current && _current->onUpdate) _current->onUpdate(e);

  // Flush all drawing updates to the display
  displayFlush();
}
