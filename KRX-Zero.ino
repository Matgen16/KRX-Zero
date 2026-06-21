// ============================================================================
// KRX-Zero.ino — Main entry point (With Coprocessor Integration) [FIXED]
// ============================================================================
#include "display.h"
#include "ui_design.h"
#include "buttons.h"
#include "sound.h"
#include "statusbar.h"
#include "app.h"
#include "menu.h"
#include "wifi_storage.h"
#include "onboarding.h"
#include <WiFi.h>
#include <BLEDevice.h> 

// Forward declarations for pentesting tool loops
extern void deautherLoop();
extern void beaconSpamLoop();
extern void portalLoop();
extern void cameraDeautherLoop();
extern void cameraDetectorLoop();
extern void packetMonitorLoop();
extern void deauthScannerLoop();
extern void channelAnalyzerLoop();
extern void pwnagotchiDetectorLoop();

static uint8_t  _battPct      = 0;
uint8_t batteryPercent() { return _battPct; }

// ── Boot-time coprocessor sync ────────────────────────────────────────────────
#define CMD_READY      0x90
#define CMD_RESTORE_ST 0x91

static uint8_t _bootRestoreApp = 0xFF;

void setup() {
  Serial.begin(115200);
  delay(500);

  displayInit();
  buttonsInit();
  soundInit();
  statusBarInit();

  // Initialize BLE globally via local instance wrapper
  BLEDevice bleDevice;
  bleDevice.init();  

  // Tell Feather we just booted;
  // it will reply with CMD_RESTORE_ST if powered
  // off cleanly last time, and CMD_TIME_RESP to sync the clock.
  coprocSendPkt(CMD_READY);
  delay(300);
  
  // Process any immediate responses (restore-state, time sync)
  for (uint8_t i = 0; i < 30; i++) {
    buttonsUpdate();
    uint32_t t = coprocGetSyncedTime();
    if (t > 0) statusBarSetEpoch(t);
    _bootRestoreApp = coprocGetRestoreApp();
    if (_bootRestoreApp != 0xFF) break;
    delay(10);
  }
  wifiStorageInit();

  // ── Onboarding ─────────────────────────────────────────────────────────────
  onboardingCheck();
  appManagerInit();

  // ── Auto-connect WiFi from onboarding config ───────────────────────────────
  char savedSSID[33] = {0};
  char savedPass[65] = {0};
  if (onboardGetWifi(savedSSID, savedPass)) {
    WiFi.disconnect();
    delay(100);
    WiFi.begin(savedSSID, savedPass);
    uint32_t start = millis();
    while (millis() - start < 5000 && WiFi.status() != WL_CONNECTED) {
      delay(100);
    }
    if (WiFi.status() != WL_CONNECTED) {
      WiFi.disconnect();
    }
  }

  appLaunch(&appMainMenu);
}

void loop() {
  buttonsUpdate();
  statusBarUpdate();
  appManagerUpdate();

  // Pentesting tool loops (continuous background updates)
//  deautherLoop();
//  beaconSpamLoop();
//  portalLoop();
//  cameraDeautherLoop();
//  cameraDetectorLoop();
//  packetMonitorLoop();
//  deauthScannerLoop();
//  channelAnalyzerLoop();
//  pwnagotchiDetectorLoop();

  delay(10);
}