// ============================================================================
// buttons.cpp — Rotary encoder + UART button/coprocessor input
// ============================================================================
#include "buttons.h"

#define DEBOUNCE_MS     20
#define ENC_MIN_STEP_US 2

static const int8_t _encTable[16] = {
   0,-1, 1, 0,  1, 0, 0,-1,  -1, 0, 0, 1,  0, 1,-1, 0
};
static uint8_t  _encState    = 0;
static int8_t   _encAccum    = 0;
static uint32_t _encLastUs   = 0;
static bool     _upLast      = false;
static bool     _upConfirmed = false;
static uint32_t _upChangedAt = 0;
static BtnEvent _pendingEvent = BTN_NONE;

// Coprocessor state cache
static uint8_t  _battPct      = 0xFF;
static uint32_t _syncedTime   = 0;
static uint8_t  _restoreApp   = 0xFF;

// ── UART command IDs ──────────────────────────────────────────────────────────
#define CMD_BTN_EVENT   0x30
#define CMD_BATT_RESP   0x61
#define CMD_TIME_RESP   0x71
#define CMD_RESTORE_ST  0x91
#define BTN_CODE_DOWN   0x01
#define BTN_CODE_MID    0x02
#define BTN_CODE_MLONG  0x03   // 5-second hold from Feather

// ── Packet helpers ────────────────────────────────────────────────────────────
static uint8_t _xor7(const uint8_t* p) {
  uint8_t x = 0; for (int i = 0; i < 7; i++) x ^= p[i]; return x;
}

void coprocSendPkt(uint8_t cmd, uint8_t p0, uint8_t p1,
                   uint8_t p2, uint8_t p3, uint8_t p4) {
  uint8_t pkt[8] = {UART_START, cmd, p0, p1, p2, p3, p4, 0};
  pkt[7] = _xor7(pkt);
  Serial1.write(pkt, 8); Serial1.flush();
}

bool coprocRecvPkt(uint8_t* out, uint16_t timeout_ms) {
  uint32_t deadline = millis() + timeout_ms;
  uint8_t idx = 0;
  while (millis() < deadline) {
    if (!Serial1.available()) { delay(1); continue; }
    uint8_t b = Serial1.read();
    if (idx == 0 && b != UART_START) continue;
    out[idx++] = b;
    if (idx == 8) return (_xor7(out) == out[7]);
  }
  return false;
}

uint8_t  coprocGetBattPct()     { return _battPct; }
uint32_t coprocGetSyncedTime()  { return _syncedTime; }
uint8_t  coprocGetRestoreApp()  { return _restoreApp; }
void     coprocClearRestoreApp(){ _restoreApp = 0xFF; }

// ── UART receive loop ─────────────────────────────────────────────────────────
static uint8_t _rxBuf[8];
static uint8_t _rxIdx = 0;

static void _processUART() {
  while (Serial1.available()) {
    uint8_t b = Serial1.read();
    if (_rxIdx == 0 && b != UART_START) continue;
    _rxBuf[_rxIdx++] = b;
    if (_rxIdx < 8) continue;
    _rxIdx = 0;
    if (_xor7(_rxBuf) != _rxBuf[7]) continue;

    switch (_rxBuf[1]) {
      case CMD_BTN_EVENT:
        if (_pendingEvent != BTN_NONE) break;
        switch (_rxBuf[2]) {
          case BTN_CODE_DOWN:  _pendingEvent = BTN_DN_TAP;     break;
          case BTN_CODE_MID:   _pendingEvent = BTN_MID_TAP;    break;
          case BTN_CODE_MLONG: _pendingEvent = BTN_MID_5S_HOLD;break;
        }
        break;
      case CMD_BATT_RESP:  _battPct    = _rxBuf[2]; break;
      case CMD_TIME_RESP:
        _syncedTime = ((uint32_t)_rxBuf[2] << 24) | ((uint32_t)_rxBuf[3] << 16)
                    | ((uint32_t)_rxBuf[4] <<  8) |  (uint32_t)_rxBuf[5];
        break;
      case CMD_RESTORE_ST: _restoreApp = _rxBuf[2]; break;
    }
  }
}

// ── Public API ────────────────────────────────────────────────────────────────
void buttonsInit() {
  pinMode(ENC_A, INPUT_PULLUP);
  pinMode(ENC_B, INPUT_PULLUP);
  pinMode(BTN_UP, INPUT_PULLUP);
  Serial1.begin(115200);
  delay(5);
  _encState = (digitalRead(ENC_A) << 1) | digitalRead(ENC_B);
  _rxIdx = 0; _pendingEvent = BTN_NONE;
}

void buttonsUpdate() {
  uint32_t nowUs = micros();
  _processUART();

  bool upRaw = (digitalRead(BTN_UP) == LOW);
  if (upRaw != _upLast) { _upLast = upRaw; _upChangedAt = millis(); }
  if ((millis() - _upChangedAt) >= DEBOUNCE_MS && upRaw != _upConfirmed) {
    _upConfirmed = upRaw;
    if (!_upConfirmed && _pendingEvent == BTN_NONE) _pendingEvent = BTN_UP_TAP;
  }

  uint8_t a = digitalRead(ENC_A), b = digitalRead(ENC_B);
  uint8_t curr = (a << 1) | b;
  if (curr != _encState) {
    uint32_t dt = nowUs - _encLastUs; _encLastUs = nowUs;
    if (dt >= ENC_MIN_STEP_US) {
      int8_t dir = _encTable[(_encState << 2) | curr];
      if (dir) {
        _encAccum += dir;
        if (_encAccum >= 4)  { if (_pendingEvent==BTN_NONE) _pendingEvent=BTN_ENC_CW;  _encAccum=0; }
        if (_encAccum <= -4) { if (_pendingEvent==BTN_NONE) _pendingEvent=BTN_ENC_CCW; _encAccum=0; }
      }
    }
    _encState = curr;
  }
}

BtnEvent buttonGetEvent() { BtnEvent e=_pendingEvent; _pendingEvent=BTN_NONE; return e; }
bool     buttonHeld(uint8_t)   { return false; }
uint32_t buttonHeldMs(uint8_t) { return 0; }
