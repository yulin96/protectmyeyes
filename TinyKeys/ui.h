#pragma once
#include "rules.h"
#include "resource.h"
#include "tools.h"
extern HINSTANCE instance;
extern HWND settings;
extern Rules current;
extern BOOL paused;
BOOL saveConfig(HWND dialog, const Rules *rules, const Options *next, BOOL startup);
void showSettings(HWND owner);
void refreshStatus(void);
