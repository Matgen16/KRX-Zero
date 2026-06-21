// ============================================================================
// onboarding.h — First-boot wizard for KRX-Zero
// ============================================================================
// Stores config in EEPROM starting at ONBOARD_EEPROM_ADDR.
// Call onboardingCheck() early in setup() — it blocks until the wizard
// completes if this is a fresh device, otherwise it loads saved config and
// returns immediately.
// ============================================================================
#pragma once
#include <Arduino.h>

// ── Persistent config ─────────────────────────────────────────────────────
#define ONBOARD_MAGIC        0xC0FFEE02u
#define ONBOARD_FLASH_OFFSET 0            // Struct starts at byte 0 of FlashMemory.buf

struct OnboardConfig {
  uint32_t magic;         // ONBOARD_MAGIC when valid
  char     deviceName[32];
  char     wifiSSID[33];
  char     wifiPass[65];
  uint8_t  themeIdx;
  uint8_t  brightness;    // 5–100 %
  uint8_t  screenTimeout; // 0=off 1=30s 2=1m 3=2m 4=5m
  uint8_t  lockEnabled;   // 0=off 1=on
  uint8_t  lockSeq[8];    // moves: 1=CW 2=CCW 3=MID
  uint8_t  lockLen;       // number of moves
};

// ── Theme table ──────────────────────────────────────────────────────────
#define THEME_COUNT 6

struct ThemeDef {
  const char* name;
  uint16_t    accent;     // primary accent
  uint16_t    highlight;  // secondary highlight
};

extern const ThemeDef gThemes[THEME_COUNT];

// ── API ──────────────────────────────────────────────────────────────────
// Run wizard if first boot, otherwise load saved config. Call in setup().
void onboardingCheck();

// Apply theme colours + brightness to global display state.
void themeApply(uint8_t idx);

// Accessors for saved config (valid after onboardingCheck returns)
const char* onboardGetDeviceName();
uint8_t     onboardGetTheme();
uint8_t     onboardGetBrightness();
bool        onboardGetWifi(char* ssidOut, char* passOut); // false = not set

// Persist a config change made later (e.g. from Settings).
void onboardSave(const OnboardConfig* cfg);

// Wipe onboarding record so the wizard runs again on next boot.
void onboardReset();

// Access the live config for Settings to read/write
OnboardConfig* onboardConfig();
