// ============================================================================
// app.h — App lifecycle framework for KRX-Zero
// ============================================================================
#pragma once
#include <Arduino.h>
#include "buttons.h"

struct App {
  const char* name;
  void (*onEnter)();
  void (*onUpdate)(BtnEvent);
  void (*onExit)();
};

void appManagerInit();
void appManagerUpdate();
void appLaunch(const App* app);
void appExit();            // return to wherever we came from (preserves menu state)
void appPowerOff();        // show power-off confirmation popup
const App* appCurrent();
