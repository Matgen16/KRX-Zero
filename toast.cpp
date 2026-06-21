// ============================================================================
// toast.cpp — Slide-in / auto-dismiss toast notifications
// ============================================================================
#include "toast.h"
#include "ui_design.h"

#define TOAST_H       18
#define TOAST_Y       (SCREEN_HEIGHT - TOAST_H - 4)
#define TOAST_SLIDE   6    // slide-in steps
#define TOAST_STEP_MS 16   // ms per slide step

static bool     _active    = false;
static char     _msg[48]   = {0};
static uint16_t _col       = 0;
static uint32_t _showUntil = 0;
static uint8_t  _slideStep = 0;      // 0 = fully slid in, TOAST_SLIDE = hidden
static uint32_t _nextStep  = 0;
static bool     _dismissing = false;

// Saved pixels under the toast so we can restore on dismiss
// 240 × 18 × 2 = 8,640 bytes on stack is too big — use static
static uint16_t _saved[SCREEN_WIDTH * TOAST_H];
static bool     _hasSaved = false;

static uint16_t _typeToCol(uint8_t type) {
  switch (type) {
    case TOAST_SUCCESS: return RGB565(60, 200, 80);
    case TOAST_WARN:    return COLOR_YELLOW;
    case TOAST_ERROR:    return RGB565(220, 60, 60);
    case TOAST_PROGRESS: return gAccentColor;
    default:            return gAccentColor;
  }
}

// Save the pixels currently under where the toast will appear
static void _saveUnder() {
  // Read back from framebuffer if available, else we can't restore
  // Since we don't have a framebuffer yet, just reflag for redraw
  _hasSaved = false;
}

static void _drawToast(uint16_t yOffset) {
  uint16_t y = TOAST_Y + yOffset;
  uint16_t tw = min((uint16_t)(strlen(_msg) * 6 + 24), (uint16_t)(SCREEN_WIDTH - 20));
  uint16_t tx = (SCREEN_WIDTH - tw) / 2;

  // Shadow
  display.fillRoundRect(tx+2, y+2, tw, TOAST_H, 5, RGB565(0,0,0));
  // Body
  display.fillRoundRect(tx, y, tw, TOAST_H, 5, RGB565(20,20,28));
  // Colour left accent
  display.fillRoundRect(tx, y, 5, TOAST_H, 5, _col);
  tftFillRect(tx+3, y, 2, TOAST_H, _col);
  // Border
  display.drawRoundRect(tx, y, tw, TOAST_H, 5, _col);
  // Text
  display.setTextSize(1);
  display.setTextColor(COLOR_WHITE);
  display.setCursor(tx+10, y+5);
  display.print(_msg);
}

static void _eraseToast(uint16_t yOffset) {
  uint16_t y = TOAST_Y + yOffset;
  tftFillRect(0, y, SCREEN_WIDTH, TOAST_H + 4, COLOR_BLACK);
}

void toastShow(const char* msg, uint8_t type, uint16_t durationMs) {
  // If already showing, dismiss current first
  if (_active) _eraseToast(0);

  strncpy(_msg, msg, sizeof(_msg)-1);
  _msg[sizeof(_msg)-1] = 0;
  _col        = _typeToCol(type);
  _showUntil  = millis() + durationMs;
  _slideStep  = TOAST_SLIDE;    // start offscreen (slid down)
  _nextStep   = millis();
  _dismissing = false;
  _active     = true;
}

void toastUpdate() {
  if (!_active) return;

  uint32_t now = millis();

  // Slide in
  if (_slideStep > 0 && now >= _nextStep) {
    _eraseToast(_slideStep * 3);
    _slideStep--;
    _drawToast(_slideStep * 3);
    _nextStep = now + TOAST_STEP_MS;
    return;
  }

  // Visible — check if time to dismiss
  if (!_dismissing && now >= _showUntil) {
    _dismissing = true;
    _slideStep  = 0;
    _nextStep   = now;
  }

  // Slide out
  if (_dismissing && now >= _nextStep) {
    _eraseToast(_slideStep * 3);
    _slideStep++;
    if (_slideStep > TOAST_SLIDE) {
      _active = false;
      return;
    }
    _drawToast(_slideStep * 3);
    _nextStep = now + TOAST_STEP_MS;
  }
}

bool toastActive() { return _active; }
