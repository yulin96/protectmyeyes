#pragma once
#include "engine.h"

#define WM_INPUT_FAILED (WM_APP + 8)
BOOL startWorker(HWND owner);
BOOL applyRules(const Rules *rules);  // NULL pauses and unhooks
void stopWorker(void);
