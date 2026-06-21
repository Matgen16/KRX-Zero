// ============================================================================
// sound.cpp — Send tone commands to the Feather RP2040 over UART1
// ============================================================================
// The BW16 has no free PWM pin for a speaker.  The speaker is wired to
// Feather pin 12 and the Feather already has a UART1 connection to the BW16
// for sending button events.  We reuse TX1 to send 8-byte tone packets back.
//
// The Feather sketch must call soundFeatherSetup() equivalent and handle the
// 0x40 CMD_TONE packet — see KRX-Helper additions at the bottom of this file.
// ============================================================================
#include "sound.h"

bool soundEnabled = true;

// ── UART1 packet sender ───────────────────────────────────────────────────────
// Serial1 is already opened at 115200 in buttonsInit(); we just write to it.

static void _sendTonePacket(uint16_t freqHz, uint16_t durationMs) {
  uint8_t pkt[8];
  pkt[0] = 0xAA;
  pkt[1] = SOUND_CMD_TONE;
  pkt[2] = (uint8_t)(freqHz >> 8);
  pkt[3] = (uint8_t)(freqHz & 0xFF);
  pkt[4] = (uint8_t)(durationMs >> 8);
  pkt[5] = (uint8_t)(durationMs & 0xFF);
  pkt[6] = 0x00;
  // checksum = XOR of bytes 0..6
  uint8_t cs = 0;
  for (uint8_t i = 0; i < 7; i++) cs ^= pkt[i];
  pkt[7] = cs;
  Serial1.write(pkt, 8);
}

// ── Public API ────────────────────────────────────────────────────────────────

void soundInit() {
  // Serial1 is already started by buttonsInit() at 115200 — nothing extra needed.
  soundEnabled = true;
}

void soundTone(uint32_t freqHz, uint32_t durationMs) {
  if (!soundEnabled) return;
  if (freqHz > 0xFFFF) freqHz = 0xFFFF;
  if (durationMs > 0xFFFF) durationMs = 0xFFFF;
  _sendTonePacket((uint16_t)freqHz, (uint16_t)durationMs);
}

// ── UI sound effects ──────────────────────────────────────────────────────────
// Keep these short so they don't block scrolling/input.

void soundClick() {
  soundTone(1200, 30);
}

void soundConfirm() {
  // Quick two-tone ascending chirp
  soundTone(880,  60);
  delay(65);
  soundTone(1320, 80);
}

void soundBack() {
  // Descending chirp
  soundTone(1000, 60);
  delay(65);
  soundTone(600,  80);
}

void soundError() {
  // Buzzy low tone
  soundTone(220, 200);
}

// ============================================================================
// FEATHER-SIDE HANDLER (add this to KRX-Helper.ino)
// ============================================================================
//
// #define SPEAKER_PIN 12
// #define BW16_BAUD   115200
// #define CMD_TONE    0x40
// #define PKT_LEN     8
//
// static uint8_t uartBuf[PKT_LEN];
// static uint8_t uartIdx = 0;
//
// void setup() {
//   pinMode(SPEAKER_PIN, OUTPUT);
//   Serial1.begin(BW16_BAUD);   // RX=Feather pin connected to BW16 TX1
//   // ... rest of your setup ...
// }
//
// void loop() {
//   // ── Handle incoming tone packets from BW16 ──────────────────────────────
//   while (Serial1.available()) {
//     uartBuf[uartIdx++] = Serial1.read();
//     if (uartIdx >= PKT_LEN) {
//       uartIdx = 0;
//       if (uartBuf[0] == 0xAA && uartBuf[1] == CMD_TONE) {
//         uint8_t cs = 0;
//         for (int i = 0; i < 7; i++) cs ^= uartBuf[i];
//         if (cs == uartBuf[7]) {
//           uint16_t freq = ((uint16_t)uartBuf[2] << 8) | uartBuf[3];
//           uint16_t dur  = ((uint16_t)uartBuf[4] << 8) | uartBuf[5];
//           if (freq == 0) noTone(SPEAKER_PIN);
//           else           tone(SPEAKER_PIN, freq, dur);
//         }
//       }
//     }
//   }
//   // ... rest of your loop ...
// }
// ============================================================================
