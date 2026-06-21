// ============================================================================
// device_lock.cpp — Encoder combination lock screen
// ============================================================================
#include "device_lock.h"
#include "display.h"
#include "sound.h"
#include "buttons.h"
#include "ui_design.h"
#include "onboarding.h"

// Combination stored in OnboardConfig lockSeq[8], lockLen, lockEnabled
// Move codes: 1=CW, 2=CCW, 3=MID
#define MOVE_CW  1
#define MOVE_CCW 2
#define MOVE_MID 3
#define MAX_FAILS 5
#define LOCKOUT_MS 30000UL

static const char* _moveGlyph(uint8_t m) {
  if(m==MOVE_CW)  return ">";
  if(m==MOVE_CCW) return "<";
  if(m==MOVE_MID) return "O";
  return "?";
}
static uint16_t _moveColor(uint8_t m) {
  if(m==MOVE_CW)  return gHighlightColor;
  if(m==MOVE_CCW) return gAccentColor;
  return COLOR_WHITE;
}

static void _drawLock(uint8_t progress, uint8_t len, bool error, uint8_t fails) {
  tftFillRect(0,0,SCREEN_WIDTH,SCREEN_HEIGHT,COLOR_BLACK);

  // Lock icon
  uint16_t lx=SCREEN_WIDTH/2-14, ly=60;
  display.drawRoundRect(lx,ly+14,28,22,4,COLOR_WHITE);
  display.drawRoundRect(lx+5,ly,18,18,9,COLOR_WHITE);
  tftFillRect(lx+5,ly+12,18,6,COLOR_BLACK); // open bottom of arc
  display.fillCircle(lx+14,ly+24,3,error?TEXT_ERROR:gAccentColor);

  // Title
  display.setTextSize(2);
  display.setTextColor(error?TEXT_ERROR:COLOR_WHITE);
  display.setCursor(SCREEN_WIDTH/2-42, 110);
  display.print(error?"WRONG":"LOCKED");

  // Progress dots
  uint16_t dotW=len*18, dotX=(SCREEN_WIDTH-dotW)/2;
  for(uint8_t i=0;i<len;i++) {
    uint16_t col=i<progress?gAccentColor:BG_SEPARATOR;
    display.fillCircle(dotX+i*18+7, 150, 6, col);
  }

  // Fail counter
  if(fails>0) {
    display.setTextSize(1); display.setTextColor(TEXT_ERROR);
    char buf[24]; snprintf(buf,sizeof(buf),"Failed: %d/%d",fails,MAX_FAILS);
    display.setCursor((SCREEN_WIDTH-strlen(buf)*6)/2, 170);
    display.print(buf);
  }

  // Hint
  display.setTextSize(1); display.setTextColor(TEXT_MUTED);
  display.setCursor(20, SCREEN_HEIGHT-28); display.print(">  = rotate right");
  display.setCursor(20, SCREEN_HEIGHT-16); display.print("<  = rotate left   O = press");
  
  displayFlush();
}

static void _flashError() {
  for(uint8_t i=0;i<3;i++){
    tftFillRect(0,0,SCREEN_WIDTH,SCREEN_HEIGHT,RGB565(60,0,0));
    delay(80);
    tftFillRect(0,0,SCREEN_WIDTH,SCREEN_HEIGHT,COLOR_BLACK);
    delay(80);
  }
  soundError();
}

bool deviceLockEnabled() {
  OnboardConfig* c=onboardConfig();
  return c->lockEnabled && c->lockLen>0;
}
uint8_t deviceLockLen() { return onboardConfig()->lockLen; }

bool deviceLockCheck() {
  OnboardConfig* c=onboardConfig();
  if(!c->lockEnabled || c->lockLen==0) return false;

  uint8_t  progress=0, fails=0;
  uint8_t  len=c->lockLen;
  _drawLock(0,len,false,0);

  while(true) {
    // Lockout after too many fails
    if(fails>=MAX_FAILS) {
      tftFillRect(0,0,SCREEN_WIDTH,SCREEN_HEIGHT,COLOR_BLACK);
      display.setTextSize(2); display.setTextColor(TEXT_ERROR);
      display.setCursor(30,140); display.print("LOCKED OUT");
      display.setTextSize(1); display.setTextColor(TEXT_MUTED);
      display.setCursor(20,170); display.print("Wait 30 seconds...");
      uint32_t until=millis()+LOCKOUT_MS;
      while(millis()<until) {
        uint16_t sec=(uint16_t)((until-millis())/1000)+1;
        char buf[8]; snprintf(buf,sizeof(buf),"%ds",sec);
        tftFillRect(20,186,80,12,COLOR_BLACK);
        display.setTextColor(TEXT_SECONDARY); display.setCursor(20,186); display.print(buf);
        delay(500);
      }
      fails=0; progress=0; _drawLock(0,len,false,0);
      continue;
    }

    buttonsUpdate();
    BtnEvent e=buttonGetEvent();
    uint8_t move=0;
    if(e==BTN_ENC_CW)  move=MOVE_CW;
    if(e==BTN_ENC_CCW) move=MOVE_CCW;
    if(e==BTN_MID_TAP) move=MOVE_MID;
    if(move==0) { delay(10); continue; }

    if(move==c->lockSeq[progress]) {
      progress++;
      soundClick();
      if(progress>=len) {
        // Correct — unlock animation
        tftFillRect(0,0,SCREEN_WIDTH,SCREEN_HEIGHT,COLOR_BLACK);
        display.setTextSize(2); display.setTextColor(gHighlightColor);
        display.setCursor(SCREEN_WIDTH/2-42,140); display.print("UNLOCKED");
        soundConfirm(); delay(600);
        return true;
      }
      _drawLock(progress,len,false,fails);
    } else {
      _flashError();
      progress=0; fails++;
      _drawLock(0,len,true,fails);
      delay(400);
      _drawLock(0,len,false,fails);
    }
  }
}

void deviceLockSetup() {
  OnboardConfig* c=onboardConfig();
  uint8_t seq[8]={0}; uint8_t len=0;

  auto draw=[&](bool recording){
    tftFillRect(0,STATUS_BAR_H,SCREEN_WIDTH,SCREEN_HEIGHT-STATUS_BAR_H,COLOR_BLACK);
    drawAppHeader("SET COMBINATION");
    display.setTextSize(1);
    display.setTextColor(TEXT_SECONDARY); display.setCursor(20,CONTENT_Y+10);
    display.print(recording?"Enter your combination:":"Combination set!");
    // Show recorded moves as symbols
    uint16_t mx=20, my=CONTENT_Y+34;
    for(uint8_t i=0;i<len;i++){
      display.setTextSize(2); display.setTextColor(_moveColor(seq[i]));
      display.setCursor(mx+i*22,my); display.print(_moveGlyph(seq[i]));
    }
    // Cursor blink position
    if(recording&&len<8){
      display.setTextSize(2); display.setTextColor(BG_SEPARATOR);
      display.setCursor(mx+len*22,my); display.print("_");
    }
    display.setTextSize(1); display.setTextColor(TEXT_MUTED);
    if(recording){
      display.setCursor(20,CONTENT_Y+70); display.print(">/<  = add right/left step");
      display.setCursor(20,CONTENT_Y+82); display.print("O    = add press step");
      display.setCursor(20,CONTENT_Y+94); display.print("Hold DN = done (min 3 moves)");
    } else {
      display.setTextColor(gHighlightColor); display.setCursor(20,CONTENT_Y+70);
      display.print("Saved! Press DN to exit.");
    }
    drawStatusBar();
  };

  draw(true);
  uint32_t dnHeldSince=0;

  while(len<8) {
    buttonsUpdate(); BtnEvent e=buttonGetEvent();
    if(e==BTN_ENC_CW) { seq[len++]=MOVE_CW;  soundClick(); draw(true); }
    if(e==BTN_ENC_CCW){ seq[len++]=MOVE_CCW; soundClick(); draw(true); }
    if(e==BTN_MID_TAP){ seq[len++]=MOVE_MID; soundClick(); draw(true); }
    if(e==BTN_DN_TAP&&len>=3) break;
    delay(10);
  }

  if(len>=3) {
    memcpy(c->lockSeq,seq,len); c->lockLen=len; c->lockEnabled=1;
    onboardSave(c); draw(false);
    soundConfirm();
    while(true){buttonsUpdate();if(buttonGetEvent()==BTN_DN_TAP)break;delay(10);}
  }
}
