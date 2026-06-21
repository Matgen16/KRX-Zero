// ============================================================================
// sound.h — Speaker via Feather RP2040 over UART1
// ============================================================================
// The speaker is on Feather pin 12.  The BW16 cannot drive it directly, so
// it sends tone-command packets to the Feather over the existing UART1 link
// (the same channel the Feather uses to send button events).
//
// Packet format (8 bytes, same framing as button events):
//   [0]  0xAA            start byte
//   [1]  0x40            CMD_TONE
//   [2]  freq_hi         frequency MSB (Hz, 0 = silence/stop)
//   [3]  freq_lo         frequency LSB
//   [4]  dur_hi          duration MSB (ms)
//   [5]  dur_lo          duration LSB
//   [6]  0x00            reserved
//   [7]  checksum        XOR of bytes [0..6]
//
// The Feather should call tone(12, freq, dur) on receipt.
// ============================================================================
#pragma once
#include <Arduino.h>

#define SOUND_CMD_TONE   0x40   // BW16 → Feather: play a tone

void soundInit();
void soundTone(uint32_t freqHz, uint32_t durationMs);
void soundClick();
void soundConfirm();
void soundBack();
void soundError();

extern bool soundEnabled;
