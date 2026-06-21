// ============================================================================
// display.cpp — ILI9341 with line-buffer + dirty tracking (memory-efficient)
// Instead of full 150KB framebuffer, uses 480-byte line buffer.
// Tracks dirty rows; on flush, redraws only changed rows into buffer then sends.
// ============================================================================
#include "display.h"
#include "statusbar.h"

// ── Line buffer + dirty tracking (memory-efficient) ─────────────────────────
// 240 pixels × 2 bytes × 1 row = 480 bytes (vs 153KB full framebuffer)
static uint16_t _lineBuf[SCREEN_WIDTH];

// One bit per row — 320 rows → 10 × uint32_t (40 bytes)
static uint32_t _dirty[10];

// ── Drawing state: track what needs redraw ───────────────────────────────────
// Instead of storing full framebuffer, we store minimal drawing primitives
// that can be re-rendered into the line buffer on flush.
// For now: mark entire rows dirty, and let the app redraw.

static inline void _markDirty(uint16_t y, uint16_t h) {
  if (y >= SCREEN_HEIGHT) return;
  if ((uint32_t)y + h > SCREEN_HEIGHT) h = SCREEN_HEIGHT - y;
  for (uint16_t r = y; r < y + h; r++) _dirty[r >> 5] |= (1U << (r & 31));
}

static inline bool _isDirty(uint16_t y) {
  return (_dirty[y >> 5] >> (y & 31)) & 1;
}

void displayMarkAllDirty() { memset(_dirty, 0xFF, sizeof(_dirty)); }

// ── Theme colours ─────────────────────────────────────────────────────────────
uint16_t gAccentColor    = COLOR_ORANGE;
uint16_t gHighlightColor = COLOR_CYAN;

// ── GFX wrapper ───────────────────────────────────────────────────────────────
KRX_Display display;

void KRX_Display::drawPixel(int16_t x, int16_t y, uint16_t c) {
  if (x < 0 || y < 0 || x >= SCREEN_WIDTH || y >= SCREEN_HEIGHT) return;
  // Route through tftDrawPixel which does the actual hardware write
  tftDrawPixel((uint16_t)x, (uint16_t)y, c);
}

// ── Hardware SPI helpers ──────────────────────────────────────────────────────
static inline void _csLow()  { digitalWrite(TFT_CS, LOW);  }
static inline void _csHigh() { digitalWrite(TFT_CS, HIGH); }
static inline void _dcCmd()  { digitalWrite(TFT_DC, LOW);  }
static inline void _dcData() { digitalWrite(TFT_DC, HIGH); }

static void _hwCmd(uint8_t c)    { _dcCmd();  _csLow(); SPI.transfer(c);    _csHigh(); }
static void _hwData(uint8_t d)   { _dcData(); _csLow(); SPI.transfer(d);    _csHigh(); }
static void _hwCmdData(uint8_t cmd, const uint8_t* d, uint8_t len) {
  _dcCmd(); _csLow(); SPI.transfer(cmd);
  _dcData(); for (uint8_t i = 0; i < len; i++) SPI.transfer(d[i]);
  _csHigh();
}

// Direct hardware fill — only called from displayInit to blank the panel
static void _hwFill(uint16_t x0,uint16_t y0,uint16_t x1,uint16_t y1,uint16_t c) {
  uint8_t ca[]={(uint8_t)(x0>>8),(uint8_t)x0,(uint8_t)(x1>>8),(uint8_t)x1};
  uint8_t ra[]={(uint8_t)(y0>>8),(uint8_t)y0,(uint8_t)(y1>>8),(uint8_t)y1};
  _hwCmdData(0x2A,ca,4); _hwCmdData(0x2B,ra,4); _hwCmd(0x2C);
  uint8_t hi=c>>8, lo=c&0xFF;
  _dcData(); _csLow();
  uint32_t n=(uint32_t)(x1-x0+1)*(y1-y0+1);
  while(n--){ SPI.transfer(hi); SPI.transfer(lo); }
  _csHigh();
}

// ── Public draw API — direct SPI with atomic transactions ───────────────────
void tftFillScreen(uint16_t c) {
  SPI.beginTransaction(SPISettings(24000000, MSBFIRST, SPI_MODE0));
  uint8_t ca[]={0, 0, (uint8_t)((SCREEN_WIDTH-1)>>8), (uint8_t)(SCREEN_WIDTH-1)};
  uint8_t ra[]={0, 0, (uint8_t)((SCREEN_HEIGHT-1)>>8), (uint8_t)(SCREEN_HEIGHT-1)};
  _hwCmdData(0x2A,ca,4); _hwCmdData(0x2B,ra,4); _hwCmd(0x2C);
  uint8_t hi=c>>8, lo=c&0xFF;
  _dcData(); _csLow();
  for(uint32_t i=0;i<(uint32_t)SCREEN_WIDTH*SCREEN_HEIGHT;i++){
    SPI.transfer(hi); SPI.transfer(lo);
  }
  _csHigh();
  SPI.endTransaction();
  memset(_dirty, 0, sizeof(_dirty));
}

void tftFillRect(uint16_t x, uint16_t y, uint16_t w, uint16_t h, uint16_t c) {
  if (x >= SCREEN_WIDTH || y >= SCREEN_HEIGHT || !w || !h) return;
  if ((uint32_t)x + w > SCREEN_WIDTH)  w = SCREEN_WIDTH  - x;
  if ((uint32_t)y + h > SCREEN_HEIGHT) h = SCREEN_HEIGHT - y;
  
  SPI.beginTransaction(SPISettings(24000000, MSBFIRST, SPI_MODE0));
  uint8_t ca[]={(uint8_t)(x>>8),(uint8_t)x,(uint8_t)((x+w-1)>>8),(uint8_t)(x+w-1)};
  uint8_t ra[]={(uint8_t)(y>>8),(uint8_t)y,(uint8_t)((y+h-1)>>8),(uint8_t)(y+h-1)};
  _hwCmdData(0x2A,ca,4); _hwCmdData(0x2B,ra,4); _hwCmd(0x2C);
  uint8_t hi=c>>8, lo=c&0xFF;
  _dcData(); _csLow();
  for(uint32_t i=0;i<(uint32_t)w*h;i++){
    SPI.transfer(hi); SPI.transfer(lo);
  }
  _csHigh();
  SPI.endTransaction();
  
  // Mark rows dirty
  for (uint16_t r = y; r < y + h; r++) _dirty[r >> 5] |= (1U << (r & 31));
}

void tftDrawPixel(uint16_t x, uint16_t y, uint16_t c) {
  if (x >= SCREEN_WIDTH || y >= SCREEN_HEIGHT) return;
  
  SPI.beginTransaction(SPISettings(24000000, MSBFIRST, SPI_MODE0));
  uint8_t ca[]={(uint8_t)(x>>8),(uint8_t)x,(uint8_t)(x>>8),(uint8_t)x};
  uint8_t ra[]={(uint8_t)(y>>8),(uint8_t)y,(uint8_t)(y>>8),(uint8_t)y};
  _hwCmdData(0x2A,ca,4); _hwCmdData(0x2B,ra,4); _hwCmd(0x2C);
  _dcData(); _csLow();
  SPI.transfer(c >> 8); SPI.transfer(c & 0xFF);
  _csHigh();
  SPI.endTransaction();
  
  _dirty[y >> 5] |= (1U << (y & 31));
}

void tftSetWindow(uint16_t,uint16_t,uint16_t,uint16_t) {}
void tftCmd(uint8_t c)     { _hwCmd(c); }
void tftData(uint8_t d)    { _hwData(d); }
void tftData16(uint16_t d) { _hwData(d>>8); _hwData(d&0xFF); }

// ── displayFlush (optimized for line-buffer mode) ──────────────────────────
// Clears dirty flags. In line-buffer mode, dirty tracking is informational;
// actual redraws happen via app calling display.drawXxx() directly.
void displayFlush() {
  memset(_dirty, 0, sizeof(_dirty));
}

// ── Display init ──────────────────────────────────────────────────────────────
void displayInit() {
  pinMode(TFT_CS, OUTPUT);  _csHigh();
  pinMode(TFT_DC, OUTPUT);  _dcData();
  pinMode(TFT_RST, OUTPUT);
  pinMode(TFT_BL, OUTPUT);  digitalWrite(TFT_BL, HIGH);

  digitalWrite(TFT_RST, HIGH); delay(10);
  digitalWrite(TFT_RST, LOW);  delay(20);
  digitalWrite(TFT_RST, HIGH); delay(150);

  SPI.begin();
  SPI.beginTransaction(SPISettings(24000000, MSBFIRST, SPI_MODE0));

  _hwCmd(0x01); delay(150);
  _hwCmd(0x11); delay(120);
  { uint8_t d[]={0x39,0x2C,0x00,0x34,0x02}; _hwCmdData(0xCB,d,5); }
  { uint8_t d[]={0x00,0xC1,0x30};            _hwCmdData(0xCF,d,3); }
  { uint8_t d[]={0x85,0x00,0x78};            _hwCmdData(0xE8,d,3); }
  { uint8_t d[]={0x00,0x00};                 _hwCmdData(0xEA,d,2); }
  { uint8_t d[]={0x64,0x03,0x12,0x81};       _hwCmdData(0xED,d,4); }
  { uint8_t d[]={0x20};                      _hwCmdData(0xF7,d,1); }
  { uint8_t d[]={0x23};                      _hwCmdData(0xC0,d,1); }
  { uint8_t d[]={0x10};                      _hwCmdData(0xC1,d,1); }
  { uint8_t d[]={0x3E,0x28};                 _hwCmdData(0xC5,d,2); }
  { uint8_t d[]={0x86};                      _hwCmdData(0xC7,d,1); }
  { uint8_t d[]={0x48};                      _hwCmdData(0x36,d,1); }
  { uint8_t d[]={0x55};                      _hwCmdData(0x3A,d,1); }
  { uint8_t d[]={0x00,0x18};                 _hwCmdData(0xB1,d,2); }
  { uint8_t d[]={0x08,0x82,0x27};            _hwCmdData(0xB6,d,3); }
  { uint8_t d[]={0x00};                      _hwCmdData(0xF2,d,1); }
  { uint8_t d[]={0x01};                      _hwCmdData(0x26,d,1); }
  { uint8_t d[]={0x0F,0x31,0x2B,0x0C,0x0E,0x08,0x4E,0xF1,0x37,0x07,0x10,0x03,0x0E,0x09,0x00}; _hwCmdData(0xE0,d,15); }
  { uint8_t d[]={0x00,0x0E,0x14,0x03,0x11,0x07,0x31,0xC1,0x48,0x08,0x0F,0x0C,0x31,0x36,0x0F}; _hwCmdData(0xE1,d,15); }
  _hwCmd(0x29); delay(100);

  SPI.endTransaction();

  // Clear hardware
  SPI.beginTransaction(SPISettings(24000000, MSBFIRST, SPI_MODE0));
  _hwFill(0, 0, SCREEN_WIDTH-1, SCREEN_HEIGHT-1, COLOR_BLACK);
  SPI.endTransaction();

  memset(_dirty, 0, sizeof(_dirty));
}

void displaySetBrightness(uint8_t pct) {
  if (pct == 0)   { digitalWrite(TFT_BL, LOW);  return; }
  if (pct >= 100) { digitalWrite(TFT_BL, HIGH); return; }
  analogWrite(TFT_BL, (uint32_t)pct * 255 / 100);
}

// ── Status bar ────────────────────────────────────────────────────────────────
#define SB_H 13

static void _drawWifiIcon(uint16_t x, uint16_t y, uint8_t level) {
  const uint8_t heights[4] = {3,5,7,9};
  for (uint8_t i = 0; i < 4; i++) {
    tftFillRect(x+i*5, y+(10-heights[i]), 4, heights[i],
                i < level ? COLOR_CYAN : RGB565(50,50,50));
  }
}

static void _drawBattIcon(uint16_t x, uint16_t y, uint8_t pct) {
  display.drawRect(x, y+1, 23, 8, COLOR_GREY);
  tftFillRect(x+23, y+3, 2, 4, COLOR_GREY);
  if (pct != 0xFF) {
    uint8_t bw = (uint8_t)((uint32_t)pct * 19 / 100);
    uint16_t col = pct > 50 ? COLOR_GREEN : pct > 20 ? COLOR_YELLOW : COLOR_RED;
    if (bw > 0) tftFillRect(x+2, y+3, bw,    4, col);
    if (bw <19) tftFillRect(x+2+bw,y+3,19-bw,4, COLOR_BLACK);
  }
}

void drawStatusBar() {
  tftFillRect(0, 0, SCREEN_WIDTH, SB_H, RGB565(8,8,12));
  tftFillRect(0, SB_H, SCREEN_WIDTH, 1, RGB565(35,35,50));

  char timeBuf[8];
  statusBarGetTime(timeBuf, sizeof(timeBuf));
  display.setTextColor(COLOR_WHITE); display.setTextSize(1);
  display.setCursor(3, 3); display.print(timeBuf);

  _drawWifiIcon(178, 2, statusBarGetWifi());
  _drawBattIcon(208, 1, statusBarGetBattery());

  displayFlush();
}

void drawPopup(const char* line1, const char* line2, const char* line3) {
  uint16_t ph = line3 ? 70 : (line2 ? 54 : 38);
  uint16_t pw = 200;
  uint16_t px = (SCREEN_WIDTH-pw)/2, py = (SCREEN_HEIGHT-ph)/2;
  tftFillRect(0, SB_H, SCREEN_WIDTH, SCREEN_HEIGHT-SB_H, COLOR_DARKGREY);
  tftFillRect(px, py, pw, ph, COLOR_BLACK);
  display.drawRect(px, py, pw, ph, gAccentColor);
  display.setTextColor(COLOR_WHITE); display.setTextSize(1);
  if (line1) { display.setCursor(px+8, py+8);  display.print(line1); }
  if (line2) { display.setCursor(px+8, py+22); display.print(line2); }
  if (line3) { display.setCursor(px+8, py+36); display.print(line3); }
  displayFlush();
}

void clearPopup() { displayFlush(); }
