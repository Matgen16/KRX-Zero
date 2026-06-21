// ============================================================================
// settings.cpp — Settings app  (sliders + time editor)
// ============================================================================
#include "app.h"
#include "display.h"
#include "sound.h"
#include "menu.h"
#include "onboarding.h"
#include "ui_design.h"
#include "statusbar.h"
#include "device_lock.h"
#include "toast.h"
#include <WiFi.h>

// ── IDs ───────────────────────────────────────────────────────────────────────
#define S_SOUND       0
#define S_BRIGHTNESS  1
#define S_TIME        2
#define S_THEME       3
#define S_DEVNAME     4
#define S_WIFI        5
#define S_TIMEOUT     6
#define S_LOCK        7
#define S_RESET       8
#define SETTING_COUNT 9

#define IS_SLIDER(i)  ((i)==S_SOUND||(i)==S_BRIGHTNESS)

// ── State ─────────────────────────────────────────────────────────────────────
static uint8_t _sel        = 0;
static uint8_t _soundVol   = 80;
static uint8_t _brightness = 80;
static uint8_t _themeIdx   = 0;
static bool    _sliderFocus = false;
static uint8_t _sliderIdx  = 0;

// ── Slider row ────────────────────────────────────────────────────────────────
static void _drawSlider(uint8_t idx, bool focused) {
  uint16_t y    = CONTENT_Y + idx * ROW_H;
  uint8_t  val  = (idx == S_SOUND) ? _soundVol : _brightness;
  const char* lbl = (idx == S_SOUND) ? "Sound" : "Brightness";

  tftFillRect(0, y, SCREEN_WIDTH, ROW_H-1, focused ? RGB565(18,18,28) : COLOR_BLACK);
  if (focused) tftFillRect(0, y, 3, ROW_H-1, gAccentColor);
  tftFillRect(3, y+ROW_H-1, SCREEN_WIDTH-3, 1, BG_SEPARATOR);

  uint16_t iy = y + (ROW_H-ICON_SIZE)/2;
  if (idx == S_SOUND)      drawIconSound(ICON_PAD, iy, val > 0);
  else                     drawIconBrightness(ICON_PAD, iy);

  display.setTextSize(1);
  char buf[6]; snprintf(buf, sizeof(buf), "%d%%", val);

  if (focused) {
    display.setTextColor(gAccentColor);
    display.setCursor(LABEL_X, y+8); display.print(lbl);
    display.setTextColor(gHighlightColor);
    display.setCursor(VALUE_X+20, y+8); display.print(buf);

    uint16_t bx=LABEL_X, bw=160, bh=6, by2=y+ROW_H-12;
    tftFillRect(bx, by2, bw, bh, BG_SEPARATOR);
    uint8_t fill=(uint8_t)((uint32_t)val*bw/100);
    if (fill>0) tftFillRect(bx, by2, fill, bh, gAccentColor);
    // Thumb
    uint16_t tx = bx+fill; if(tx>=bx+bw) tx=bx+bw-1;
    tftFillRect(tx-2, by2-3, 5, bh+6, gHighlightColor);

    display.setTextColor(TEXT_MUTED);
    display.setCursor(LABEL_X, y+ROW_H-22);
    display.print("ROT=adjust  MID=confirm");
  } else {
    bool sel = (_sel == idx && !_sliderFocus);
    display.setTextColor(sel ? gAccentColor : TEXT_PRIMARY);
    display.setCursor(LABEL_X, y+11); display.print(lbl);
    display.setTextColor(TEXT_SECONDARY);
    display.setCursor(VALUE_X, y+8); display.print(buf);
    uint8_t bw=(uint8_t)((uint32_t)val*44/100);
    tftFillRect(VALUE_X, y+ROW_H-10, 44, 3, BG_SEPARATOR);
    if (bw>0) tftFillRect(VALUE_X, y+ROW_H-10, bw, 3, gAccentColor);
    drawChevron(CHEVRON_X, y+(ROW_H-8)/2);
  }
}

// ── Time editor ───────────────────────────────────────────────────────────────
static void _editTime() {
  uint8_t hh, mm;
  statusBarGetHHMM(&hh, &mm);
  uint8_t field = 0;   // 0=hours, 1=minutes

  auto draw = [&]() {
    tftFillRect(0, STATUS_BAR_H, SCREEN_WIDTH, SCREEN_HEIGHT-STATUS_BAR_H, COLOR_BLACK);
    drawAppHeader("SET TIME");

    // Large clock display
    char buf[12];
    snprintf(buf, sizeof(buf), "%02d:%02d", hh, mm);

    uint16_t cx = SCREEN_WIDTH/2, cy = CONTENT_Y+50;
    display.setTextSize(4);

    // Hours
    display.setTextColor(field==0 ? gAccentColor : TEXT_PRIMARY);
    display.setCursor(cx-60, cy); display.print(buf[0]); display.print(buf[1]);
    // Colon
    display.setTextColor(TEXT_SECONDARY);
    display.setCursor(cx-12, cy); display.print(':');
    // Minutes
    display.setTextColor(field==1 ? gAccentColor : TEXT_PRIMARY);
    display.setCursor(cx+14, cy); display.print(buf[3]); display.print(buf[4]);

    // Field underlines
    if (field==0) tftFillRect(cx-60, cy+36, 42, 3, gAccentColor);
    else          tftFillRect(cx+14, cy+36, 42, 3, gAccentColor);

    display.setTextSize(1);
    display.setTextColor(TEXT_SECONDARY);
    display.setCursor(20, cy+60);
    display.print("ROT=change  MID=next field");
    display.setCursor(20, cy+74);
    display.print("MID on minutes = confirm");
    display.setCursor(20, cy+88);
    display.print("DN = cancel");
    drawStatusBar();
  };

  draw();
  while (true) {
    buttonsUpdate();
    BtnEvent e = buttonGetEvent();
    if (e == BTN_ENC_CW) {
      if (field==0) hh = (hh+1)%24; else mm = (mm+1)%60;
      draw(); soundClick();
    } else if (e == BTN_ENC_CCW) {
      if (field==0) hh = (hh+23)%24; else mm = (mm+59)%60;
      draw(); soundClick();
    } else if (e == BTN_MID_TAP) {
      if (field==0) { field=1; draw(); soundClick(); }
      else {
        statusBarPushTime(hh, mm);
        soundConfirm(); toastShow("Time updated", TOAST_SUCCESS); return;
      }
    } else if (e == BTN_DN_TAP || e == BTN_BACK) {
      soundBack(); return;
    }
    delay(10);
  }
}

// ── Row renderer ──────────────────────────────────────────────────────────────
static void _drawRow(uint8_t idx, bool sel) {
  if (IS_SLIDER(idx)) { _drawSlider(idx, _sliderFocus && _sliderIdx==idx); return; }

  uint16_t y  = CONTENT_Y + idx * ROW_H;
  uint16_t iy = y + (ROW_H-ICON_SIZE)/2;
  uint16_t cy = y + (ROW_H-8)/2;
  drawRowBg(y, sel);
  display.setTextSize(1);
  uint16_t lc = sel ? gAccentColor : TEXT_PRIMARY;
  uint16_t dc = sel ? gAccentColor : TEXT_SECONDARY;

  switch(idx) {
    case S_TIME: {
      // Clock icon
      display.fillRoundRect(ICON_PAD, iy, ICON_SIZE, ICON_SIZE, 5, RGB565(10,20,40));
      display.drawCircle(ICON_PAD+12, iy+12, 9, RGB565(100,160,255));
      display.drawLine(ICON_PAD+12, iy+7,  ICON_PAD+12, iy+12, RGB565(100,160,255));
      display.drawLine(ICON_PAD+12, iy+12, ICON_PAD+16, iy+12, RGB565(100,160,255));
      display.setTextColor(lc); display.setCursor(LABEL_X, y+11); display.print("Set Time");
      char tbuf[8]; statusBarGetTime(tbuf, sizeof(tbuf));
      display.setTextColor(dc); display.setCursor(VALUE_X, y+11); display.print(tbuf);
      drawChevron(CHEVRON_X, cy);
      break;
    }
    case S_THEME:
      drawIconTheme(ICON_PAD, iy);
      display.setTextColor(lc); display.setCursor(LABEL_X, y+11); display.print("Theme");
      display.setTextColor(dc); display.setCursor(VALUE_X, y+11); display.print(gThemes[_themeIdx].name);
      tftFillRect(VALUE_X+52, y+9, 7, 7, gThemes[_themeIdx].accent);
      tftFillRect(VALUE_X+62, y+9, 7, 7, gThemes[_themeIdx].highlight);
      drawChevron(CHEVRON_X, cy);
      break;
    case S_DEVNAME:
      drawIconDevName(ICON_PAD, iy);
      display.setTextColor(lc); display.setCursor(LABEL_X, y+11); display.print("Device Name");
      display.setTextColor(dc); display.setCursor(VALUE_X, y+11); display.print(onboardGetDeviceName());
      drawChevron(CHEVRON_X, cy);
      break;
    case S_WIFI: {
      bool conn=(WiFi.status()==WL_CONNECTED);
      drawIconWiFi(ICON_PAD, iy, conn);
      display.setTextColor(lc); display.setCursor(LABEL_X, y+11); display.print("WiFi");
      display.setTextColor(conn ? gHighlightColor : TEXT_SECONDARY);
      display.setCursor(VALUE_X, y+11); display.print(conn ? WiFi.SSID() : "Off");
      drawChevron(CHEVRON_X, cy);
      break;
    }
    case S_TIMEOUT: {
      // Hourglass icon
      display.fillRoundRect(ICON_PAD,iy,ICON_SIZE,ICON_SIZE,5,RGB565(20,10,40));
      display.setTextColor(RGB565(180,100,255)); display.setTextSize(2);
      display.setCursor(ICON_PAD+4,iy+4); display.print("T");
      display.setTextColor(lc); display.setCursor(LABEL_X,y+11); display.print("Timeout");
      static const char* _topts[]={"Off","30s","1 min","2 min","5 min"};
      uint8_t ti=onboardConfig()->screenTimeout; if(ti>4)ti=2;
      display.setTextColor(dc); display.setCursor(VALUE_X,y+11); display.print(_topts[ti]);
      drawChevron(CHEVRON_X,cy); break;
    }
    case S_LOCK: {
      // Lock icon
      display.fillRoundRect(ICON_PAD,iy,ICON_SIZE,ICON_SIZE,5,RGB565(10,20,10));
      uint16_t lkc=onboardConfig()->lockEnabled?RGB565(80,220,80):COLOR_GREY;
      display.drawRoundRect(ICON_PAD+4,iy+2,16,12,8,lkc);
      tftFillRect(ICON_PAD+4,iy+9,16,6,RGB565(10,20,10));
      display.fillRoundRect(ICON_PAD+3,iy+10,18,10,3,lkc);
      display.fillCircle(ICON_PAD+12,iy+14,2,RGB565(10,20,10));
      display.setTextColor(lc); display.setCursor(LABEL_X,y+11); display.print("Device Lock");
      display.setTextColor(onboardConfig()->lockEnabled?gHighlightColor:TEXT_SECONDARY);
      display.setCursor(VALUE_X,y+11);
      display.print(onboardConfig()->lockEnabled?"ON ":"OFF");
      if(onboardConfig()->lockEnabled){
        char lb[6]; snprintf(lb,sizeof(lb),"%d mv",onboardConfig()->lockLen);
        display.setTextColor(TEXT_MUTED); display.setCursor(VALUE_X+28,y+11); display.print(lb);
      }
      drawChevron(CHEVRON_X,cy); break;
    }
    case S_RESET:
      drawIconReset(ICON_PAD, iy);
      display.setTextColor(sel ? TEXT_WARNING : TEXT_ERROR);
      display.setCursor(LABEL_X, y+11); display.print("Factory Reset");
      drawChevron(CHEVRON_X, cy);
      break;
  }
}

static void _drawAll() {
  tftFillRect(0, STATUS_BAR_H, SCREEN_WIDTH, SCREEN_HEIGHT-STATUS_BAR_H, COLOR_BLACK);
  drawAppHeader("SETTINGS");
  for (uint8_t i=0; i<SETTING_COUNT; i++) _drawRow(i, i==_sel);
  uint16_t hy = CONTENT_Y + SETTING_COUNT*ROW_H + 6;
  if (hy+8<SCREEN_HEIGHT) {
    display.setTextSize(1); display.setTextColor(TEXT_MUTED);
    display.setCursor(LABEL_X-6, hy); display.print("KRX-Zero v2.0");
  }
  drawStatusBar();
}

// ── Theme picker ──────────────────────────────────────────────────────────────
static void _pickTheme() {
  int8_t preview = (int8_t)_themeIdx;
  auto draw = [&]() {
    uint16_t ac=gThemes[preview].accent, hi=gThemes[preview].highlight;
    tftFillRect(0, STATUS_BAR_H, SCREEN_WIDTH, SCREEN_HEIGHT-STATUS_BAR_H, COLOR_BLACK);
    drawAppHeader("THEME");
    display.setTextSize(2); display.setTextColor(ac);
    display.setCursor(12, CONTENT_Y+8); display.print(gThemes[preview].name);
    uint16_t sy=CONTENT_Y+38;
    tftFillRect(12,sy,70,36,ac); tftFillRect(90,sy,70,36,hi); tftFillRect(168,sy,60,36,RGB565(20,20,20));
    display.setTextSize(1); display.setTextColor(TEXT_SECONDARY);
    display.setCursor(12,sy+40); display.print("Accent");
    display.setCursor(90,sy+40); display.print("Highlight");
    display.setCursor(168,sy+40); display.print("BG");
    uint16_t py=CONTENT_Y+108;
    drawRowBg(py, true);
    drawIconWiFi(ICON_PAD, py+(ROW_H-ICON_SIZE)/2, true);
    display.setTextColor(ac); display.setTextSize(1);
    display.setCursor(LABEL_X,py+11); display.print("WiFi");
    display.setTextColor(hi); display.setCursor(VALUE_X,py+11); display.print("Connected");
    drawChevron(CHEVRON_X, py+11);
    uint16_t dx=(SCREEN_WIDTH-THEME_COUNT*14)/2, dy=CONTENT_Y+152;
    for (uint8_t i=0;i<THEME_COUNT;i++) {
      bool act=(i==(uint8_t)preview);
      if(act) display.fillRoundRect(dx+i*14,dy,10,10,2,ac);
      else    display.drawRoundRect(dx+i*14,dy,10,10,2,TEXT_MUTED);
    }
    display.setTextColor(TEXT_MUTED); display.setCursor(12,SCREEN_HEIGHT-10);
    display.print("ROT=scroll  MID=apply  DN=cancel");
    drawStatusBar();
  };
  draw();
  while(true) {
    buttonsUpdate(); BtnEvent e=buttonGetEvent();
    if(e==BTN_ENC_CW)  { preview=(preview<THEME_COUNT-1)?preview+1:0; draw(); soundClick(); }
    if(e==BTN_ENC_CCW) { preview=(preview>0)?preview-1:THEME_COUNT-1; draw(); soundClick(); }
    if(e==BTN_MID_TAP) {
      _themeIdx=(uint8_t)preview; themeApply(_themeIdx);
      onboardConfig()->themeIdx=_themeIdx; onboardSave(onboardConfig());
      soundConfirm(); toastShow("Theme applied", TOAST_SUCCESS); _drawAll(); return;
    }
    if(e==BTN_DN_TAP||e==BTN_BACK) { themeApply(_themeIdx); soundBack(); _drawAll(); return; }
    delay(10);
  }
}

static void _onNameEntered(const char* t) {
  if (t&&t[0]) { strncpy(onboardConfig()->deviceName,t,31); onboardConfig()->deviceName[31]=0; onboardSave(onboardConfig()); toastShow("Name saved", TOAST_SUCCESS); }
  _drawAll();
}

static void _confirmReset() {
  tftFillRect(0,STATUS_BAR_H,SCREEN_WIDTH,SCREEN_HEIGHT-STATUS_BAR_H,COLOR_BLACK);
  uint16_t bx=12,by=STATUS_BAR_H+24,bw=216,bh=94;
  tftFillRect(bx,by,bw,bh,RGB565(25,5,5));
  display.drawRoundRect(bx,by,bw,bh,CARD_RADIUS,TEXT_ERROR);
  display.setTextSize(2); display.setTextColor(TEXT_ERROR);
  display.setCursor(bx+12,by+12); display.print("RESET?");
  display.setTextSize(1); display.setTextColor(TEXT_PRIMARY);
  display.setCursor(bx+12,by+40); display.print("Clears all settings and");
  display.setCursor(bx+12,by+54); display.print("runs setup on next boot.");
  display.setTextColor(TEXT_SECONDARY);
  display.setCursor(bx+12,by+76); display.print("MID=confirm  DN=cancel");
  drawStatusBar();
}

// ── App lifecycle ─────────────────────────────────────────────────────────────
static void settingsEnter() {
  _sel=0; _soundVol=soundEnabled?80:0;
  _brightness=onboardGetBrightness(); _themeIdx=onboardGetTheme();
  _sliderFocus=false; _drawAll();
}

static void settingsUpdate(BtnEvent e) {
  if (kbIsActive()) { kbUpdate(e); return; }
  if (e==BTN_NONE) return;

  if (e==BTN_BACK) { appExit(); return; }

  if (_sliderFocus) {
    uint8_t* val=(_sliderIdx==S_SOUND)?&_soundVol:&_brightness;
    uint8_t  mn =(_sliderIdx==S_BRIGHTNESS)?5:0;
    if (e==BTN_DN_TAP)  { *val=(*val+5<=100)?*val+5:100; }
    else if (e==BTN_UP_TAP)  { *val=(*val>=mn+5)?*val-5:mn; }
    else if (e==BTN_MID_TAP) {
      _sliderFocus=false;
      if (_sliderIdx==S_SOUND)      soundEnabled=(_soundVol>0);
      if (_sliderIdx==S_BRIGHTNESS) { displaySetBrightness(_brightness); onboardConfig()->brightness=_brightness; onboardSave(onboardConfig()); toastShow("Brightness saved", TOAST_SUCCESS); }
      soundConfirm(); _drawRow(_sliderIdx,_sliderIdx==_sel); return;
    }
    if (_sliderIdx==S_SOUND)      soundEnabled=(_soundVol>0);
    if (_sliderIdx==S_BRIGHTNESS) displaySetBrightness(_brightness);
    _drawSlider(_sliderIdx, true); soundClick(); return;
  }

  if (e==BTN_ENC_CCW||e==BTN_UP_TAP) {
    if (_sel>0) { uint8_t o=_sel--; _drawRow(o,false); _drawRow(_sel,true); } return;
  }
  if (e==BTN_DN_TAP) {
    if (_sel<SETTING_COUNT-1) { uint8_t o=_sel++; _drawRow(o,false); _drawRow(_sel,true); } return;
  }

  if (e==BTN_MID_TAP) {
    if (IS_SLIDER(_sel)) { _sliderFocus=true; _sliderIdx=_sel; _drawSlider(_sel,true); soundClick(); return; }
    switch(_sel) {
      case S_TIME:    _editTime(); _drawAll(); break;
      case S_TIMEOUT: {
        uint8_t& ti=onboardConfig()->screenTimeout;
        ti=(ti+1)%5; onboardSave(onboardConfig());
        _drawRow(S_TIMEOUT,true); soundClick(); break;
      }
      case S_LOCK: {
        if(onboardConfig()->lockEnabled) {
          // Toggle off or change combo
          onboardConfig()->lockEnabled=0; onboardConfig()->lockLen=0;
          onboardSave(onboardConfig());
          toastShow("Lock disabled",TOAST_INFO); _drawRow(S_LOCK,true); soundClick();
        } else {
          deviceLockSetup(); _drawAll();
        }
        break;
      }
      case S_THEME:   _pickTheme(); break;
      case S_DEVNAME: kbOpen(false,_onNameEntered); break;
      case S_WIFI:    appExit(); break;
      case S_RESET:
        _confirmReset();
        while(true) {
          buttonsUpdate(); BtnEvent ce=buttonGetEvent();
          if(ce==BTN_MID_TAP) {
            onboardReset(); soundConfirm();
            tftFillRect(24,STATUS_BAR_H+78,200,14,RGB565(25,5,5));
            display.setTextColor(TEXT_SUCCESS); display.setTextSize(1);
            display.setCursor(24,STATUS_BAR_H+80); display.print("Done. Reboot to run setup.");
            delay(1500); appExit(); return;
          }
          if(ce==BTN_DN_TAP||ce==BTN_BACK||ce==BTN_ENC_CCW) { soundBack(); _drawAll(); return; }
          delay(10);
        }
    }
  }
}

static void settingsExit() {}
const App appSettings = { "Settings", settingsEnter, settingsUpdate, settingsExit };
