// ============================================================================
// splash.cpp — Animated boot screen for KRX-Zero
// ============================================================================
#include "splash.h"
#include "display.h"
#include "onboarding.h"   // for version / device name

#define SP_BG     COLOR_BLACK
#define SP_DIM    RGB565(30, 30, 40)
#define SP_GRID   RGB565(18, 18, 26)

// ── Tiny helper: draw one char of the big title with a brief delay ────────────
static void _typeChar(const char* str, uint8_t idx,
                      uint16_t x, uint16_t y, uint16_t col) {
  display.setTextColor(col);
  display.setTextSize(3);
  char buf[2] = {str[idx], 0};
  // Measure previous chars to get x offset
  uint16_t cx = x;
  for (uint8_t i = 0; i < idx; i++) cx += 18; // textSize=3 → ~18px per char
  display.setCursor(cx, y);
  display.print(buf);
}

// ── Horizontal scanline sweep (CRT power-on effect) ──────────────────────────
static void _scanSweep(uint16_t col, uint16_t durationMs) {
  uint32_t start = millis();
  while (true) {
    uint32_t elapsed = millis() - start;
    if (elapsed >= durationMs) break;
    uint16_t y = (uint16_t)((uint32_t)elapsed * SCREEN_HEIGHT / durationMs);
    // Bright leading edge
    tftFillRect(0, y,   SCREEN_WIDTH, 2, col);
    // Dimmer trailing glow
    if (y > 1) tftFillRect(0, y-2, SCREEN_WIDTH, 2, RGB565(30,30,60));
    if (y > 4) tftFillRect(0, y-4, SCREEN_WIDTH, 2, SP_BG);
  }
  // Clean up trailing glow
  tftFillRect(0, SCREEN_HEIGHT-6, SCREEN_WIDTH, 6, SP_BG);
}

// ── Progress bar ──────────────────────────────────────────────────────────────
static void _progressBar(uint16_t x, uint16_t y, uint16_t w, uint16_t h,
                         uint8_t pct, uint16_t col) {
  display.drawRoundRect(x, y, w, h, 3, SP_DIM);
  uint16_t fill = (uint16_t)((uint32_t)pct * (w-4) / 100);
  if (fill > 0) display.fillRoundRect(x+2, y+2, fill, h-4, 2, col);
}

// ── Main splash ───────────────────────────────────────────────────────────────
void splashShow() {
  uint16_t ac = gAccentColor;

  // ── 1. Background with subtle grid ───────────────────────────────────────
  tftFillScreen(SP_BG);
  for (uint16_t gy = 0; gy < SCREEN_HEIGHT; gy += 16)
    tftFillRect(0, gy, SCREEN_WIDTH, 1, SP_GRID);
  for (uint16_t gx = 0; gx < SCREEN_WIDTH; gx += 16)
    tftFillRect(gx, 0, 1, SCREEN_HEIGHT, SP_GRID);
  displayFlush();

  // ── 2. CRT scan-line sweep ────────────────────────────────────────────────
  _scanSweep(RGB565(60, 0, 120), 280);
  displayFlush();

  // ── 3. Top accent bar ─────────────────────────────────────────────────────
  tftFillRect(0, 0, SCREEN_WIDTH, 3, ac);
  displayFlush();

  // ── 4. "KRX" typewriter ───────────────────────────────────────────────────
  const char* title1 = "KRX";
  const char* title2 = "-ZERO";
  uint16_t titleY = 90;

  display.setTextSize(3);

  for (uint8_t i = 0; i < 3; i++) {
    _typeChar(title1, i, 28, titleY, ac);
    delay(55);
  }
  displayFlush();

  // ── 5. "-ZERO" slides in from right ───────────────────────────────────────
  uint16_t zeroX = 28 + 3*18;
  uint16_t slideFrom = SCREEN_WIDTH;
  for (uint8_t step = 0; step < 8; step++) {
    uint16_t ox = slideFrom - (uint16_t)((uint32_t)(slideFrom - zeroX) * step / 7);
    tftFillRect(zeroX, titleY, SCREEN_WIDTH - zeroX, 28, SP_BG);
    for (uint16_t gy = titleY; gy < titleY+28; gy += 16)
      tftFillRect(zeroX, gy, SCREEN_WIDTH - zeroX, 1, SP_GRID);
    display.setTextSize(3);
    display.setTextColor(gHighlightColor);
    display.setCursor(ox, titleY);
    display.print(title2);
    delay(18);
  }
  displayFlush();

  // ── 6. Underline ──────────────────────────────────────────────────────────
  uint16_t ulW = 3*18 + 5*18;
  tftFillRect(28, titleY+30, ulW, 2, SP_DIM);
  delay(60);
  for (uint16_t uw = 0; uw <= ulW; uw += 8) {
    tftFillRect(28, titleY+30, uw, 2, ac);
    delay(8);
  }
  displayFlush();

  // ── 7. Subtitle ───────────────────────────────────────────────────────────
  display.setTextSize(1);
  display.setTextColor(RGB565(100,100,130));
  display.setCursor(28, titleY+40);
  display.print("WIRELESS SECURITY TOOLKIT");
  delay(120);

  // ── 8. Device name + version ──────────────────────────────────────────────
  display.setTextColor(SP_DIM);
  display.setCursor(28, titleY+56);
  char devLine[40];
  snprintf(devLine, sizeof(devLine), "%s  //  RTL8720DN + RP2040",
           onboardGetDeviceName());
  display.print(devLine);

  display.setTextColor(SP_DIM);
  display.setCursor(28, titleY+68);
  display.print("fw v2.0  //  built " __DATE__);
  displayFlush();
  delay(200);

  // ── 9. Loading bar ────────────────────────────────────────────────────────
  uint16_t barX = 28, barY = titleY + 100, barW = SCREEN_WIDTH - 56, barH = 8;
  display.drawRoundRect(barX, barY, barW, barH, 3, SP_DIM);

  for (uint8_t pct = 0; pct <= 100; pct += 2) {
    uint16_t fill = (uint16_t)((uint32_t)pct * (barW-4) / 100);
    if (fill > 0)
      display.fillRoundRect(barX+2, barY+2, fill, barH-4, 2, ac);
    delay(7);
  }
  displayFlush();

  // ── 10. "READY" flash ─────────────────────────────────────────────────────
  display.setTextSize(1);
  for (uint8_t i = 0; i < 3; i++) {
    display.setTextColor(ac);
    display.setCursor(barX, barY+14); display.print("READY");
    delay(140);
    display.setTextColor(SP_BG);
    display.setCursor(barX, barY+14); display.print("READY");
    delay(80);
  }
  display.setTextColor(ac);
  display.setCursor(barX, barY+14); display.print("READY");
  displayFlush();
  delay(200);

  // ── 11. Wipe to black ─────────────────────────────────────────────────────
  for (uint16_t y = 0; y < SCREEN_HEIGHT; y += 16) {
    tftFillRect(0, y, SCREEN_WIDTH, 16, SP_BG);
    delay(4);
  }
  tftFillRect(0, 0, SCREEN_WIDTH, 3, ac);
  displayFlush();
}
  uint16_t ac = gAccentColor;

  // ── 1. Background with subtle grid ───────────────────────────────────────
  tftFillScreen(SP_BG);
  for (uint16_t gy = 0; gy < SCREEN_HEIGHT; gy += 16)
    tftFillRect(0, gy, SCREEN_WIDTH, 1, SP_GRID);
  for (uint16_t gx = 0; gx < SCREEN_WIDTH; gx += 16)
    tftFillRect(gx, 0, 1, SCREEN_HEIGHT, SP_GRID);

  // ── 2. CRT scan-line sweep ────────────────────────────────────────────────
  _scanSweep(RGB565(60, 0, 120), 280);
  displayFlush();

  // ── 3. Top accent bar ─────────────────────────────────────────────────────
  tftFillRect(0, 0, SCREEN_WIDTH, 3, ac);
  displayFlush();

  // ── 4. "KRX" typewriter ───────────────────────────────────────────────────
  const char* title1 = "KRX";
  const char* title2 = "-ZERO";
  uint16_t titleY = 90;

  display.setTextSize(3);

  for (uint8_t i = 0; i < 3; i++) {
    _typeChar(title1, i, 28, titleY, ac);
    displayFlush();
    delay(55);
  }

  // ── 5. "-ZERO" slides in from right ───────────────────────────────────────
  // Simulate slide: draw in steps from offscreen
  uint16_t zeroX = 28 + 3*18;   // right of "KRX"
  uint16_t slideFrom = SCREEN_WIDTH;
  for (uint8_t step = 0; step < 8; step++) {
    uint16_t ox = slideFrom - (uint16_t)((uint32_t)(slideFrom - zeroX) * step / 7);
    // Erase previous
    tftFillRect(zeroX, titleY, SCREEN_WIDTH - zeroX, 28, SP_BG);
    // Redraw grid in erased area
    for (uint16_t gy = titleY; gy < titleY+28; gy += 16)
      tftFillRect(zeroX, gy, SCREEN_WIDTH - zeroX, 1, SP_GRID);
    display.setTextSize(3);
    display.setTextColor(gHighlightColor);
    display.setCursor(ox, titleY);
    display.print(title2);
    displayFlush();
    delay(18);
  }

  // ── 6. Underline ──────────────────────────────────────────────────────────
  uint16_t ulW = 3*18 + 5*18;
  tftFillRect(28, titleY+30, ulW, 2, SP_DIM);
  delay(60);
  // Animate underline fill with accent
  for (uint16_t uw = 0; uw <= ulW; uw += 8) {
    tftFillRect(28, titleY+30, uw, 2, ac);
    displayFlush();
    delay(8);
  }

  // ── 7. Subtitle ───────────────────────────────────────────────────────────
  display.setTextSize(1);
  display.setTextColor(RGB565(100,100,130));
  display.setCursor(28, titleY+40);
  display.print("WIRELESS SECURITY TOOLKIT");
  displayFlush();
  delay(120);

  // ── 8. Device name + version ──────────────────────────────────────────────
  display.setTextColor(SP_DIM);
  display.setCursor(28, titleY+56);
  char devLine[40];
  snprintf(devLine, sizeof(devLine), "%s  //  RTL8720DN + RP2040",
           onboardGetDeviceName());
  display.print(devLine);

  display.setTextColor(SP_DIM);
  display.setCursor(28, titleY+68);
  display.print("fw v2.0  //  built " __DATE__);
  displayFlush();

  delay(200);

  // ── 9. Loading bar ────────────────────────────────────────────────────────
  uint16_t barX = 28, barY = titleY + 100, barW = SCREEN_WIDTH - 56, barH = 8;
  display.drawRoundRect(barX, barY, barW, barH, 3, SP_DIM);

  for (uint8_t pct = 0; pct <= 100; pct += 2) {
    uint16_t fill = (uint16_t)((uint32_t)pct * (barW-4) / 100);
    if (fill > 0)
      display.fillRoundRect(barX+2, barY+2, fill, barH-4, 2, ac);
    displayFlush();
    delay(7);
  }

  // ── 10. "READY" flash ─────────────────────────────────────────────────────
  display.setTextSize(1);
  for (uint8_t i = 0; i < 3; i++) {
    display.setTextColor(ac);
    display.setCursor(barX, barY+14); display.print("READY");
    displayFlush();
    delay(140);
    display.setTextColor(SP_BG);
    display.setCursor(barX, barY+14); display.print("READY");
    displayFlush();
    delay(80);
  }
  display.setTextColor(ac);
  display.setCursor(barX, barY+14); display.print("READY");
  displayFlush();
  delay(200);

  // ── 11. Wipe to black ─────────────────────────────────────────────────────
  // Fast vertical wipe from top
  for (uint16_t y = 0; y < SCREEN_HEIGHT; y += 16) {
    tftFillRect(0, y, SCREEN_WIDTH, 16, SP_BG);
    displayFlush();
    delay(4);
  }
  tftFillRect(0, 0, SCREEN_WIDTH, 3, ac);  // leave accent bar
  displayFlush();
}
