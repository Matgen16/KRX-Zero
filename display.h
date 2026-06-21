// ============================================================================
// display.h — ILI9341 hardware SPI driver for KRX-Zero (RTL8720DN / BW16)
// ============================================================================
#pragma once
#include <Arduino.h>
#include <SPI.h>
#include <Adafruit_GFX.h>

// ── Pin definitions (hardware SPI, correct wiring rev2) ───────────────────────
#define TFT_CS    PA15
#define TFT_DC    PA8
#define TFT_RST   PA7
#define TFT_MOSI  PA12
#define TFT_MISO  PA13
#define TFT_CLK   PA14
#define TFT_BL    PA26   // backlight PWM

#define SCREEN_WIDTH  240
#define SCREEN_HEIGHT 320

// ── RGB565 colour macros ──────────────────────────────────────────────────────
#define RGB565(r,g,b) ( ((uint16_t)((r) & 0xF8) << 8) | \
                        ((uint16_t)((g) & 0xFC) << 3) | \
                        ((uint16_t)(b) >> 3) )
#define COLOR_BLACK    0x0000
#define COLOR_WHITE    0xFFFF
#define COLOR_CYAN     RGB565(  0, 255, 255)
#define COLOR_ORANGE   RGB565(255, 165,   0)
#define COLOR_RED      RGB565(255,   0,   0)
#define COLOR_GREEN    RGB565(  0, 255,   0)
#define COLOR_BLUE     RGB565(  0,   0, 255)
#define COLOR_YELLOW   RGB565(255, 255,   0)
#define COLOR_DARKGREY RGB565( 40,  40,  40)
#define COLOR_GREY     RGB565(128, 128, 128)

// ── Adafruit GFX wrapper ──────────────────────────────────────────────────────
class KRX_Display : public Adafruit_GFX {
public:
  KRX_Display() : Adafruit_GFX(SCREEN_WIDTH, SCREEN_HEIGHT) {}
  void drawPixel(int16_t x, int16_t y, uint16_t c) override;
};

extern KRX_Display display;

// ── Public drawing API ────────────────────────────────────────────────────────
void displayInit();
void displaySetBrightness(uint8_t pct); // 0-100

// ── Runtime theme colours ─────────────────────────────────────────────────
// Set once by onboarding / settings; used everywhere instead of hard-coded
// COLOR_ORANGE / COLOR_CYAN so a theme change is a single write.
extern uint16_t gAccentColor;      // primary accent   (default: COLOR_ORANGE)
extern uint16_t gHighlightColor;   // secondary accent (default: COLOR_CYAN)
void tftFillScreen(uint16_t colour);
void tftFillRect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t colour);
void tftDrawPixel(uint16_t x, uint16_t y, uint16_t colour);
void tftSetWindow(uint16_t x0, uint16_t y0, uint16_t x1, uint16_t y1);
void tftCmd(uint8_t cmd);
void tftData(uint8_t data);
void tftData16(uint16_t data);

// ── Framebuffer flush ─────────────────────────────────────────────────────────
// All draw calls write to an in-RAM framebuffer.  Call displayFlush() to send
// only the changed rows to the display via a single SPI transaction per span.
// This eliminates screen tearing, reduces SPI overhead, and fixes offset glitches.
void displayFlush();
void displayMarkAllDirty();  // force full redraw on next flush

// ── UI helpers ────────────────────────────────────────────────────────────────
void drawStatusBar();
void drawPopup(const char* line1, const char* line2 = nullptr, const char* line3 = nullptr);
void clearPopup();
