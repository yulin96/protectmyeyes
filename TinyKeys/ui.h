#pragma once
#include "rules.h"
#include "resource.h"
extern HINSTANCE instance;
extern HWND settings;
extern Rules current;
extern BOOL paused;
BOOL saveConfig(HWND dialog, const Rules *rules);
void togglePause(void);
void showSettings(HWND owner);
void refreshStatus(void);
