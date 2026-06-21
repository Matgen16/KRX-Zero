// ============================================================================
// ui_design.h — Unified Design System for KRX-Zero
// Provides consistent layout, colors, typography, and icon rendering
// across all apps with rounded corners and anti-aliasing support
// ============================================================================
#ifndef UI_DESIGN_H
#define UI_DESIGN_H

#include <Arduino.h>

// ═══════════════════════════════════════════════════════════════════════════
// LAYOUT CONSTANTS — Used across all screens
// ═══════════════════════════════════════════════════════════════════════════

#define STATUS_BAR_H     14      // Height of top status bar
#define HEADER_H         30      // Height of app header
#define CONTENT_Y        (STATUS_BAR_H + HEADER_H)
#define ROW_H            42      // Height of list rows
#define ICON_PAD         9       // Padding before icon
#define ICON_SIZE        24      // Icon container size
#define LABEL_X          42      // X position of label text
#define VALUE_X          148     // X position of value/status text
#define CHEVRON_X        228     // X position of chevron

// Rounded corners radius
#define CORNER_RADIUS    5       // Icon and button corners
#define CARD_RADIUS      4       // Card/panel corners
#define HEADER_RADIUS    3       // Header accent line

// ═══════════════════════════════════════════════════════════════════════════
// COLOR PALETTE — Modern dark theme with accent theming
// ═══════════════════════════════════════════════════════════════════════════

// Base colors (referenced as gAccentColor, gHighlightColor, etc from theme)
#define COLOR_BLACK            0x0000
#define COLOR_WHITE            0xFFFF
// COLOR_GREY is already defined in display.h as RGB565(128, 128, 128)

// Background colors
#define BG_DARK                RGB565(12, 12, 18)
#define BG_DARKER              RGB565(8, 8, 12)
#define BG_CONTENT             RGB565(20, 20, 28)
#define BG_SELECTED            RGB565(22, 22, 32)
#define BG_SEPARATOR           RGB565(28, 28, 36)

// Icon background colors (category-specific)
#define ICON_BG_SOUND          RGB565(18, 10, 30)      // Purple-ish
#define ICON_BG_BRIGHTNESS    RGB565(40, 32, 0)       // Yellow-ish
#define ICON_BG_THEME         RGB565(10, 10, 22)      // Dark blue
#define ICON_BG_DEVNAME       RGB565(0, 22, 40)       // Cyan background
#define ICON_BG_WIFI          RGB565(0, 14, 28)       // Deep blue
#define ICON_BG_RESET         RGB565(40, 5, 5)        // Deep red
#define ICON_BG_NETWORK       RGB565(5, 35, 20)       // Green
#define ICON_BG_ATTACK        RGB565(35, 20, 5)       // Orange
#define ICON_BG_MONITOR       RGB565(18, 18, 30)      // Lavender
#define ICON_BG_INFO          RGB565(15, 25, 35)      // Teal

// Icon foreground colors
#define ICON_FG_SOUND         gAccentColor             // Adapts to theme
#define ICON_FG_BRIGHTNESS    RGB565(255, 205, 0)     // Golden yellow
#define ICON_FG_DEVNAME       RGB565(0, 200, 255)     // Bright cyan
#define ICON_FG_WIFI          gHighlightColor          // Adapts to theme
#define ICON_FG_RESET         RGB565(255, 70, 70)     // Bright red
#define ICON_FG_NETWORK       RGB565(100, 255, 150)   // Bright green
#define ICON_FG_ATTACK        RGB565(255, 180, 0)     // Bright orange
#define ICON_FG_MONITOR       RGB565(150, 120, 255)   // Bright lavender
#define ICON_FG_INFO          RGB565(100, 200, 255)   // Bright cyan
#define ICON_FG_DISABLED      RGB565(60, 60, 80)      // Dark grey (for disabled states)

// Text colors
#define TEXT_PRIMARY           COLOR_WHITE
#define TEXT_SECONDARY         RGB565(150, 150, 170)
#define TEXT_MUTED             RGB565(55, 55, 75)
#define TEXT_SUCCESS           gHighlightColor
#define TEXT_WARNING           RGB565(255, 180, 0)
#define TEXT_ERROR             RGB565(255, 70, 70)

// ═══════════════════════════════════════════════════════════════════════════
// HELPER MACROS
// ═══════════════════════════════════════════════════════════════════════════

// Simple icon background filler with rounded corners and anti-aliasing
#define drawIconBg(x, y, color) \
  display.fillRoundRect(x, y, ICON_SIZE, ICON_SIZE, CORNER_RADIUS, color)

// Draw a separator line between rows
#define drawRowSeparator(y) \
  tftFillRect(3, y, SCREEN_WIDTH - 3, 1, BG_SEPARATOR)

// ═══════════════════════════════════════════════════════════════════════════
// ICON RENDERING FUNCTIONS — Category-specific icons with anti-aliasing
// ═══════════════════════════════════════════════════════════════════════════

// ─── Sound / Speaker icon ─────────────────────────────────────────────────
static void drawIconSound(uint16_t ix, uint16_t iy, bool on) {
  uint16_t fg = on ? gAccentColor : ICON_FG_DISABLED;
  uint16_t bg = ICON_BG_SOUND;
  drawIconBg(ix, iy, bg);
  
  // Speaker cone
  tftFillRect(ix+3, iy+8, 5, 8, fg);
  display.fillTriangle(ix+8, iy+6, ix+8, iy+18, ix+15, iy+12, fg);
  
  if (on) {
    // Sound waves
    display.drawCircle(ix+15, iy+12, 4, fg);
    display.drawCircle(ix+15, iy+12, 7, fg);
    tftFillRect(ix+ICON_SIZE, iy, 4, ICON_SIZE, bg); // Mask overflow
  } else {
    // Muted slash
    display.drawLine(ix+16, iy+8, ix+21, iy+16, fg);
    display.drawLine(ix+21, iy+8, ix+16, iy+16, fg);
  }
}

// ─── Brightness / Sun icon ────────────────────────────────────────────────
static void drawIconBrightness(uint16_t ix, uint16_t iy) {
  uint16_t fg = ICON_FG_BRIGHTNESS;
  uint16_t bg = ICON_BG_BRIGHTNESS;
  drawIconBg(ix, iy, bg);
  
  uint16_t cx = ix+12, cy = iy+12;
  
  // Sun circle (anti-aliased with thicker center)
  display.fillCircle(cx, cy, 5, fg);
  
  // Rays (8-pointed)
  const int8_t ix2[8] = { 0, 3, 4, 3, 0,-3,-4,-3};
  const int8_t iy2[8] = {-5,-3, 0, 3, 5, 3, 0,-3};
  const int8_t ox[8]  = { 0, 5, 7, 5, 0,-5,-7,-5};
  const int8_t oy[8]  = {-8,-5, 0, 5, 8, 5, 0,-5};
  
  for (uint8_t i = 0; i < 8; i++) {
    display.drawLine(cx+ix2[i], cy+iy2[i], cx+ox[i], cy+oy[i], fg);
    // Double line for anti-aliasing effect
    display.drawLine(cx+ix2[i]+1, cy+iy2[i], cx+ox[i]+1, cy+oy[i], fg);
  }
}

// ─── Theme / Color swatch icon ────────────────────────────────────────────
static void drawIconTheme(uint16_t ix, uint16_t iy) {
  uint16_t bg = ICON_BG_THEME;
  drawIconBg(ix, iy, bg);
  
  // Two large color swatches showing accent and highlight
  display.fillRoundRect(ix+3,  iy+3,  9, 18, 3, gAccentColor);
  display.fillRoundRect(ix+13, iy+3,  9, 18, 3, gHighlightColor);
}

// ─── Device Name / ID badge icon ──────────────────────────────────────────
static void drawIconDevName(uint16_t ix, uint16_t iy) {
  uint16_t fg = ICON_FG_DEVNAME;
  uint16_t bg = ICON_BG_DEVNAME;
  drawIconBg(ix, iy, bg);
  
  // Badge/ID card shape
  display.drawRoundRect(ix+2, iy+5, 20, 14, 2, fg);
  display.fillCircle(ix+8, iy+10, 3, fg);
  tftFillRect(ix+13, iy+8,  7, 2, fg);    // Name line 1
  tftFillRect(ix+13, iy+12, 5, 2, fg);    // Name line 2
}

// ─── WiFi connectivity icon ───────────────────────────────────────────────
static void drawIconWiFi(uint16_t ix, uint16_t iy, bool connected) {
  uint16_t fg = connected ? gHighlightColor : ICON_FG_DISABLED;
  uint16_t bg = ICON_BG_WIFI;
  drawIconBg(ix, iy, bg);
  
  uint16_t cx = ix+12, cy = iy+17;
  
  // WiFi signal arcs (concentred circles)
  display.fillCircle(cx, cy, 2, fg);      // Dot
  display.drawCircle(cx, cy, 5, fg);      // Arc 1
  display.drawCircle(cx, cy, 9, fg);      // Arc 2
  display.drawCircle(cx, cy, 13, fg);     // Arc 3
  
  // Mask bottom and sides
  tftFillRect(ix, cy, ICON_SIZE, (iy+ICON_SIZE) - cy, bg);
  tftFillRect(ix, iy, 1, ICON_SIZE, bg);
  tftFillRect(ix+ICON_SIZE-1, iy, 1, ICON_SIZE, bg);
}

// ─── Bluetooth icon ───────────────────────────────────────────────────────
static void drawIconBluetooth(uint16_t ix, uint16_t iy, bool connected) {
  uint16_t fg = connected ? gHighlightColor : ICON_FG_DISABLED;
  uint16_t bg = ICON_BG_NETWORK;
  drawIconBg(ix, iy, bg);
  
  uint16_t cx = ix+12, cy = iy+12;
  
  // Bluetooth symbol (two triangles forming B-like shape)
  display.fillTriangle(cx-2, cy-6, cx+4, cy-2, cx+4, cy-10, fg);
  display.fillTriangle(cx-2, cy+6, cx+4, cy+2, cx+4, cy+10, fg);
  display.fillTriangle(cx-2, cy-6, cx+4, cy-2, cx-2, cy, fg);
  display.fillTriangle(cx-2, cy+6, cx+4, cy+2, cx-2, cy, fg);
}

// ─── Network scan / monitoring icon ───────────────────────────────────────
static void drawIconMonitor(uint16_t ix, uint16_t iy, uint8_t level) {
  uint16_t fg = ICON_FG_MONITOR;
  uint16_t bg = ICON_BG_MONITOR;
  drawIconBg(ix, iy, bg);
  
  // Signal bars (like network signal indicator)
  uint16_t cx = ix + 12;
  
  // Bar 1
  if (level > 0) tftFillRect(cx-6, iy+16, 3, 5, fg);
  else           tftFillRect(cx-6, iy+16, 3, 5, ICON_FG_DISABLED);
  
  // Bar 2
  if (level > 1) tftFillRect(cx-2, iy+13, 3, 8, fg);
  else           tftFillRect(cx-2, iy+13, 3, 8, ICON_FG_DISABLED);
  
  // Bar 3
  if (level > 2) tftFillRect(cx+2, iy+10, 3, 11, fg);
  else           tftFillRect(cx+2, iy+10, 3, 11, ICON_FG_DISABLED);
  
  // Bar 4
  if (level > 3) tftFillRect(cx+6, iy+7, 3, 14, fg);
  else           tftFillRect(cx+6, iy+7, 3, 14, ICON_FG_DISABLED);
}

// ─── Attack / Deauth icon ────────────────────────────────────────────────
static void drawIconAttack(uint16_t ix, uint16_t iy) {
  uint16_t fg = ICON_FG_ATTACK;
  uint16_t bg = ICON_BG_ATTACK;
  drawIconBg(ix, iy, bg);
  
  uint16_t cx = ix + 12, cy = iy + 12;
  
  // Lightning bolt
  display.drawLine(cx, cy-6, cx-2, cy-1, fg);
  display.drawLine(cx-2, cy-1, cx-1, cy-1, fg);
  display.drawLine(cx-1, cy-1, cx-4, cy+3, fg);
  display.drawLine(cx-4, cy+3, cx-2, cy+3, fg);
  display.drawLine(cx-2, cy+3, cx+2, cy+8, fg);
  display.drawLine(cx+2, cy+8, cx, cy+8, fg);
  display.drawLine(cx, cy+8, cx+4, cy+2, fg);
  display.drawLine(cx+4, cy+2, cx+2, cy+2, fg);
  display.drawLine(cx+2, cy+2, cx, cy-6, fg);
  
  // Make it filled by drawing parallel lines
  for (int i = -1; i <= 1; i++) {
    display.drawLine(cx+i, cy-6, cx+i-2, cy-1, fg);
    display.drawLine(cx+i-2, cy-1, cx+i-4, cy+3, fg);
    display.drawLine(cx+i-4, cy+3, cx+i-2, cy+3, fg);
    display.drawLine(cx+i-2, cy+3, cx+i+2, cy+8, fg);
  }
}

// ─── Factory Reset / Danger icon ──────────────────────────────────────────
static void drawIconReset(uint16_t ix, uint16_t iy) {
  uint16_t fg = ICON_FG_RESET;
  uint16_t bg = ICON_BG_RESET;
  drawIconBg(ix, iy, bg);
  
  // Warning triangle
  display.fillTriangle(ix+12, iy+3, ix+2, iy+21, ix+22, iy+21, RGB565(22, 3, 3));
  display.drawTriangle(ix+12, iy+3, ix+2, iy+21, ix+22, iy+21, fg);
  
  // Exclamation mark
  display.setTextColor(fg);
  display.setTextSize(1);
  display.setCursor(ix+10, iy+11);
  display.print("!");
}

// ─── Info / Settings icon ────────────────────────────────────────────────
static void drawIconInfo(uint16_t ix, uint16_t iy) {
  uint16_t fg = ICON_FG_INFO;
  uint16_t bg = ICON_BG_INFO;
  drawIconBg(ix, iy, bg);
  
  uint16_t cx = ix + 12, cy = iy + 12;
  
  // Information circle with 'i'
  display.drawCircle(cx, cy, 8, fg);
  display.fillCircle(cx, cy-4, 1, fg);     // Dot
  tftFillRect(cx-1, cy-1, 2, 4, fg);       // Vertical line
}

// ─── Gear / System icon ───────────────────────────────────────────────────
static void drawIconGear(uint16_t ix, uint16_t iy) {
  uint16_t fg = COLOR_GREY;
  uint16_t bg = ICON_BG_MONITOR;
  drawIconBg(ix, iy, bg);
  
  uint16_t cx = ix + 12, cy = iy + 12;
  
  // Central circle
  display.fillCircle(cx, cy, 5, fg);
  display.fillCircle(cx, cy, 3, bg);       // Cut-out
  
  // Teeth (4 sets of 2)
  for (uint8_t i = 0; i < 8; i++) {
    if (i == 0 || i == 1) display.fillTriangle(cx-1, cy-8, cx+1, cy-8, cx, cy-11, fg);
    if (i == 2 || i == 3) display.fillTriangle(cx+8, cy-1, cx+8, cy+1, cx+11, cy, fg);
    if (i == 4 || i == 5) display.fillTriangle(cx+1, cy+8, cx-1, cy+8, cx, cy+11, fg);
    if (i == 6 || i == 7) display.fillTriangle(cx-8, cy+1, cx-8, cy-1, cx-11, cy, fg);
  }
}

// ═══════════════════════════════════════════════════════════════════════════
// ROW RENDERING HELPER
// ═══════════════════════════════════════════════════════════════════════════

// Draw row background with selection highlight and separator
static void drawRowBg(uint16_t y, bool selected) {
  tftFillRect(0, y, SCREEN_WIDTH, ROW_H - 1, selected ? BG_SELECTED : COLOR_BLACK);
  if (selected) tftFillRect(0, y, 3, ROW_H - 1, gAccentColor);  // Left accent bar
  drawRowSeparator(y + ROW_H - 1);
}

// Draw the chevron (>) indicator at end of rows
static void drawChevron(uint16_t x, uint16_t y) {
  uint16_t c = RGB565(70, 70, 95);
  display.drawLine(x,   y,   x+4, y+4, c);
  display.drawLine(x+4, y+4, x,   y+8, c);
  display.drawLine(x+1, y,   x+5, y+4, c);
  display.drawLine(x+5, y+4, x+1, y+8, c);
}

// ═══════════════════════════════════════════════════════════════════════════
// HEADER RENDERING HELPER
// ═══════════════════════════════════════════════════════════════════════════

// Draw app header with title and accent line
static void drawAppHeader(const char* title) {
  // Header background
  tftFillRect(0, STATUS_BAR_H, SCREEN_WIDTH, HEADER_H, BG_DARK);
  
  // Title text
  display.setTextSize(2);
  display.setTextColor(TEXT_PRIMARY);
  display.setCursor(LABEL_X - 6, STATUS_BAR_H + 7);
  display.print(title);
  
  // Accent line underneath
  tftFillRect(0, STATUS_BAR_H + HEADER_H - 2, SCREEN_WIDTH, 2, gAccentColor);
}

#endif // UI_DESIGN_H
