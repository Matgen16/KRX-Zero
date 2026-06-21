// ============================================================================
// toast.h — Non-blocking notification toasts
// ============================================================================
#pragma once
#include <Arduino.h>
#include "display.h"

// Toast types (colour presets)
#define TOAST_INFO    0   // accent colour
#define TOAST_SUCCESS 1   // green
#define TOAST_WARN    2   // yellow
#define TOAST_ERROR    3   // red
#define TOAST_PROGRESS 4   // accent (same as INFO, alias)

// Show a toast. Disappears automatically after durationMs.
// Safe to call from anywhere — won't block, won't disrupt input.
void toastShow(const char* msg, uint8_t type = TOAST_INFO, uint16_t durationMs = 2000);

// Call once per loop from appManagerUpdate(). Handles auto-dismiss.
void toastUpdate();

// True if a toast is currently visible
bool toastActive();
