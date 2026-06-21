// ============================================================================
// menu.h — Main menu, keyboard, and all app declarations for KRX-Zero rev2
// ============================================================================
#pragma once
#include "app.h"

// ── Apps ─────────────────────────────────────────────────────────────────────
extern const App appMainMenu;
extern const App appSettings;

// WiFi
extern const App appWifiScanner;
extern const App appWifiInfo;
extern const App appPingTool;
extern const App appChannelAnalyzer;
extern const App appNetLogger;
extern const App appHttpTool;

// WiFi Penetration Testing
extern const App appWifiDeauther;
extern const App appBeaconSpam;
extern const App appEvilPortal;
extern const App appCameraDeauther;
extern const App appCameraDetector;
extern const App appPacketMonitor;
extern const App appDeauthScanner;
extern const App appPwnagotchi;       // symbol defined in pwnagotchi_detector.cpp

// Bluetooth
extern const App appBtScanner;
extern const App appBtBeacon;

// Games
extern const App appTetris;
extern const App appSnake;
extern const App appSokoban;
extern const App appPong;
extern const App appBreakout;
extern const App appFlappy;
extern const App appGameOfLife;

// Utilities
extern const App appFlashlight;
extern const App appStopwatch;
extern const App appCounter;
extern const App appReactionTimer;
extern const App appMorse;
extern const App appBinaryClock;
extern const App appUnitConverter;
extern const App appDevice;
extern const App appTimer;
extern const App appQRCode;
extern const App appb64;
extern const App appPomodoro;

// ── Menu lifecycle ────────────────────────────────────────────────────────────
void menuEnter();
void menuUpdate(BtnEvent e);
void menuExit();

// ── Keyboard ─────────────────────────────────────────────────────────────────
void     kbOpen(bool passwordMode, void (*callback)(const char*));
bool     kbIsActive();
void     kbUpdate(BtnEvent e);
void     kbCancel();

// ── Battery (from KRX-Zero.ino) ──────────────────────────────────────────────
uint8_t batteryPercent();
