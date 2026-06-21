#pragma once
#include <Arduino.h>
// Returns true if device was locked and user successfully unlocked it.
// Returns false if not locked (no-op). Call from setup() before appManagerInit().
bool deviceLockCheck();
// Open combination setup wizard (called from settings)
void deviceLockSetup();
// Getters for settings display
bool    deviceLockEnabled();
uint8_t deviceLockLen();
