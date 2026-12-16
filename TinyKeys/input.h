#pragma once
#include <windows.h>

#define MAX_APPS 128
#define APP_LABEL 96
#define WM_INPUT_APP (WM_APP + 26)
#define WM_INPUT_CHANGED (WM_APP + 27)
#define TIMER_INPUT 14
typedef enum { UNKNOWN, ENGLISH, CHINESE, LATIN_IME } InputMode;
typedef struct {
    WCHAR exe[MAX_PATH], label[APP_LABEL];
    InputMode mode, last;
    BOOL follow;
} AppRule;
typedef struct {
    BOOL enabled;
    int count;
    AppRule rows[MAX_APPS];
} InputRules;

extern InputRules inputs;
int appIndex(const InputRules *rules, const WCHAR *exe);
BOOL validExe(const WCHAR *exe);
BOOL windowExe(HWND window, WCHAR *exe, WCHAR *path);
InputMode preferred(const AppRule *rule);
BOOL loadInputs(const WCHAR *file, InputRules *rules);
BOOL writeInputs(const WCHAR *file, const InputRules *rules);
void inputInit(HWND owner);
void inputSuspend(BOOL suspend);
void inputShutdown(void);
void inputForeground(void);
void inputTimer(void);
BOOL inputCommit(HWND dialog, const InputRules *rules);
BOOL inputRunning(void);
void showInputSettings(HWND parent);
