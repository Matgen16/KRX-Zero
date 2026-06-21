#pragma once
#include <Arduino.h>

#define ENC_A   PA27
#define ENC_B   PB3
#define BTN_UP  PA25
#define BTN_DN  0xFE
#define BTN_MID 0xFD

enum BtnEvent {
  BTN_NONE = 0,
  BTN_UP_TAP,
  BTN_MID_TAP,
  BTN_MID_SHORT_HOLD,
  BTN_DN_TAP,
  BTN_MID_LONG_HOLD,
  BTN_ENC_CW,
  BTN_ENC_CCW,
  BTN_BACK,          // physical down button — "go back / up a level"
  BTN_MID_5S_HOLD,   // 5-second hold → power-off popup
};

#define UART_PKT_LEN 8
#define UART_START   0xAA

void     coprocSendPkt(uint8_t cmd, uint8_t p0=0, uint8_t p1=0,
                        uint8_t p2=0, uint8_t p3=0, uint8_t p4=0);
bool     coprocRecvPkt(uint8_t* out, uint16_t timeout_ms = 200);
uint8_t  coprocGetBattPct();
uint32_t coprocGetSyncedTime();   // seconds since midnight; 0 = not yet received
uint8_t  coprocGetRestoreApp();   // 0xFF = no saved state
void     coprocClearRestoreApp();

void     buttonsInit();
void     buttonsUpdate();
BtnEvent buttonGetEvent();
bool     buttonHeld(uint8_t pin);
uint32_t buttonHeldMs(uint8_t pin);
