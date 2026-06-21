// ============================================================================
// coprocessor.cpp — Single-wire half-duplex comms with RP2040 Feather
// ============================================================================
//
// BW16 is the SLAVE on this bus.
//   • Normally sits in INPUT_PULLUP — never drives the line unprompted.
//   • Waits for the RP2040 (master) to send a valid request packet.
//   • Then takes the line briefly to send exactly one reply, then releases.
//
// See coprocessor.h for full protocol documentation.
// ============================================================================
#include "coprocessor.h"

// ── Internal helpers ─────────────────────────────────────────────────────────

static uint8_t _checksum(const uint8_t* buf, uint8_t len) {
  uint8_t x = 0;
  for (uint8_t i = 0; i < len; i++) x ^= buf[i];
  return x;
}

// ── Receive side (RP2040 drives, BW16 reads) ─────────────────────────────────

// Read exactly one byte MSB-first.  Caller must already have synced to the
// moment just after the start-of-byte low edge (i.e. sample the first bit
// one full BIT_US after calling).
static bool _recvByte(uint8_t& out) {
  // Wait for line to go LOW — that's the leading edge of this byte's start bit
  uint32_t t = micros();
  while (digitalRead(COPROC_PIN) == HIGH) {
    if (micros() - t > (uint32_t)COPROC_BIT_US * 20) return false; // timeout
  }
  // Skip to the middle of the first data bit (half-bit offset after the edge)
  delayMicroseconds(COPROC_BIT_US / 2);
  uint8_t b = 0;
  for (int i = 7; i >= 0; i--) {
    delayMicroseconds(COPROC_BIT_US);
    b |= (digitalRead(COPROC_PIN) ? 1 : 0) << i;
  }
  out = b;
  return true;
}

// Block until a valid 8-byte packet arrives, or TIMEOUT_MS elapses.
// Returns true only if the start byte is 0xAA and checksum passes.
static bool _recvPacket(uint8_t* buf) {
  // Pin must be INPUT_PULLUP before we enter here
  uint32_t deadline = millis() + COPROC_TIMEOUT_MS;

  // Wait for the master's 2×BIT_US LOW start marker
  while (digitalRead(COPROC_PIN) == HIGH) {
    if (millis() > deadline) return false;
  }
  // Ride out the full double-width start pulse, land in the middle of it,
  // then _recvByte will pick up the LOW edge of the first real data byte.
  delayMicroseconds(COPROC_BIT_US * 2 + COPROC_BIT_US / 2);

  for (uint8_t i = 0; i < COPROC_PACKET_LEN; i++) {
    if (!_recvByte(buf[i])) return false;
  }

  // Validate framing and checksum
  if (buf[0] != 0xAA)                  return false;
  if (_checksum(buf, 7) != buf[7])      return false;
  return true;
}

// ── Transmit side (BW16 drives, RP2040 reads) ────────────────────────────────

static void _sendByte(uint8_t b) {
  for (int i = 7; i >= 0; i--) {
    digitalWrite(COPROC_PIN, (b >> i) & 1 ? HIGH : LOW);
    delayMicroseconds(COPROC_BIT_US);
  }
}

// Build and send one reply packet, then release the line.
// Called only after a valid request has been received and IDLE_US has elapsed.
static void _sendPacket(uint8_t cmd, const uint8_t* payload, uint8_t plen) {
  uint8_t pkt[COPROC_PACKET_LEN] = {0};
  pkt[0] = 0xAA;
  pkt[1] = cmd;
  for (uint8_t i = 0; i < plen && i < 5; i++) pkt[2 + i] = payload[i];
  pkt[7] = _checksum(pkt, 7);

  // Take control of the line
  pinMode(COPROC_PIN, OUTPUT);

  // 2×BIT_US LOW start marker (mirrors what the master sends)
  digitalWrite(COPROC_PIN, LOW);
  delayMicroseconds(COPROC_BIT_US * 2);

  for (uint8_t i = 0; i < COPROC_PACKET_LEN; i++) _sendByte(pkt[i]);

  // Release — drive HIGH briefly so the master sees a clean stop, then
  // switch back to input so we stop loading the line
  digitalWrite(COPROC_PIN, HIGH);
  delayMicroseconds(COPROC_IDLE_US);
  pinMode(COPROC_PIN, INPUT_PULLUP);
}

// ── Public API ────────────────────────────────────────────────────────────────

// Call once in setup().
void coprocInit() {
  pinMode(COPROC_PIN, INPUT_PULLUP);
}

// Call in loop() to service any pending request from the RP2040.
// Returns true if a packet was received and a reply was sent.
// The BW16 sketch must supply the actual data via the callbacks below —
// or you can embed the data logic directly here and call poll() from loop().
bool coprocPoll(uint32_t epochNow, uint8_t battPct) {
  // Only bother if the line has actually gone low
  if (digitalRead(COPROC_PIN) == HIGH) return false;

  uint8_t req[COPROC_PACKET_LEN];
  if (!_recvPacket(req)) return false;

  // Mandatory courtesy gap before BW16 replies, so the master has time to
  // flip its own pin to INPUT_PULLUP and start listening
  delayMicroseconds(COPROC_IDLE_US);

  switch (req[1]) {

    case COPROC_CMD_PING: {
      _sendPacket(COPROC_CMD_PONG, nullptr, 0);
      break;
    }

    case COPROC_CMD_GET_TIME: {
      uint8_t payload[4] = {
        (uint8_t)(epochNow >> 24),
        (uint8_t)(epochNow >> 16),
        (uint8_t)(epochNow >>  8),
        (uint8_t)(epochNow      )
      };
      _sendPacket(COPROC_CMD_TIME, payload, 4);
      break;
    }

    case COPROC_CMD_GET_BATT: {
      _sendPacket(COPROC_CMD_BATT, &battPct, 1);
      break;
    }

    default:
      // Unknown command — send nothing, just release
      break;
  }

  return true;
}

// ── Thin wrappers so older call-sites still compile ──────────────────────────
// These keep the original coprocPing / coprocGetTime / coprocGetBattery
// signatures.  Under the new protocol the BW16 *receives* requests, so these
// wrappers spin-wait for a matching unsolicited packet — useful mainly for
// test harnesses.  Normal production code should just call coprocPoll().

bool coprocPing() {
  // Wait for a PING from the master and ACK it
  if (digitalRead(COPROC_PIN) == HIGH) return false;
  uint8_t req[COPROC_PACKET_LEN];
  if (!_recvPacket(req) || req[1] != COPROC_CMD_PING) return false;
  delayMicroseconds(COPROC_IDLE_US);
  _sendPacket(COPROC_CMD_PONG, nullptr, 0);
  return true;
}

bool coprocGetTime(uint32_t& epochOut) {
  // This function intentionally left as a no-op stub on the BW16 side.
  // Time flows FROM the RP2040 TO the BW16, not the other way.
  // Call coprocPoll() in loop() and handle CMD_GET_TIME there.
  (void)epochOut;
  return false;
}

bool coprocGetBattery(uint8_t& pctOut) {
  // Stub — battery data originates on the BW16; the RP2040 requests it.
  // Handle CMD_GET_BATT inside coprocPoll().
  (void)pctOut;
  return false;
}
