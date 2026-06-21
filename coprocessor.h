// ============================================================================
// coprocessor.h — Single-wire half-duplex protocol to RP2040 Feather
// ============================================================================
//
// ROLE SUMMARY
//   RP2040 (KRX-Helper) = MASTER  — initiates every exchange
//   BW16   (KRX-Zero)   = SLAVE   — listens, then replies
//
// WIRE
//   One GPIO line (PA30 on BW16, A3/GP29 on RP2040) + shared GND.
//   10 kΩ pull-up to 3V3 keeps the line HIGH when idle.
//   Only one side drives the line at any moment; the other is INPUT_PULLUP.
//
// PACKET FORMAT  (8 bytes)
//   [0]      0xAA        start byte / framing guard
//   [1]      CMD         command or response code
//   [2..6]   payload     up to 5 bytes of data (unused bytes = 0x00)
//   [7]      checksum    XOR of bytes [0..6]
//
// EXCHANGE SEQUENCE
//   1. RP2040 asserts line LOW for 2×BIT_US  ← sync / start marker
//   2. RP2040 clocks out 8 bytes MSB-first, BIT_US per bit
//   3. RP2040 releases line HIGH, then switches to INPUT_PULLUP
//   4. BW16 detects the start marker, receives all 8 bytes,
//        validates checksum, then waits IDLE_US before replying
//   5. BW16 drives line: 2×BIT_US start marker + 8 bytes, then releases
//   6. RP2040 receives the reply within TIMEOUT_MS
//
// ============================================================================
#pragma once
#include <Arduino.h>

// PA30 is the shared single-wire line on the BW16
#define COPROC_PIN      PA30

// Packet constants (must match KRX-Helper.ino)
#define COPROC_PACKET_LEN   8
#define COPROC_BIT_US       100   // 100 µs/bit = ~10 kbps — reliable over short wire
#define COPROC_IDLE_US      500   // courtesy gap before BW16 replies
#define COPROC_TIMEOUT_MS   80    // how long BW16 waits for RP2040's start marker

// ── Command codes ─────────────────────────────────────────────────────────────
//  Direction shown: M→S = RP2040 sends to BW16 (request)
//                   S→M = BW16 sends to RP2040  (reply)

#define COPROC_CMD_PING     0x01  // M→S  are you alive?
#define COPROC_CMD_PONG     0x02  // S→M  yes, I'm alive
#define COPROC_CMD_GET_TIME 0x10  // M→S  give me current Unix time
#define COPROC_CMD_TIME     0x11  // S→M  Unix epoch in payload[0..3] big-endian
#define COPROC_CMD_GET_BATT 0x20  // M→S  give me battery percentage
#define COPROC_CMD_BATT     0x21  // S→M  battery % in payload[0]  (0-100)

// ── Public API (call from BW16 Arduino sketch) ────────────────────────────────
void coprocInit();

// Call coprocPoll() every loop iteration.  Pass the BW16's current Unix time
// and battery percentage; the function handles any pending RP2040 request and
// sends the right reply automatically.  Returns true if a packet was serviced.
bool coprocPoll(uint32_t epochNow, uint8_t battPct);

// Legacy / test stubs — kept for source compatibility; see .cpp for details
bool coprocPing();
bool coprocGetTime(uint32_t& epochOut);
bool coprocGetBattery(uint8_t& pctOut);
