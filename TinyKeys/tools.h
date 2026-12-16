#pragma once
#include <windows.h>

typedef struct {
    int eyes, keys;
    int work, seconds, minutes, every, later, pause;
} Options;

extern Options options;
extern WCHAR rulesPath[MAX_PATH];
BOOL initPaths(void);
void readOptions(void);
BOOL validOptions(const Options *value);
BOOL storeOptions(const Options *value);
BOOL startupEnabled(void);
BOOL setStartup(BOOL on);

#define TIMER_REST 11
#define TIMER_TRAY 12
#define TIMER_MENU 13
#define WM_REST_CHANGED (WM_APP + 21)
#define WM_REST_SKIP (WM_APP + 22)
#define WM_REST_LATER (WM_APP + 23)
#ifdef __cplusplus
extern "C" {
#endif
void restInit(HWND window);
void restShutdown(void);
void restReset(BOOL away);
void restPause(void);
void restNow(void);
void restFinish(BOOL later);
void restTick(void);
void restDisplays(void);
void restStatus(WCHAR *label);
void restTip(WCHAR *label);
BOOL resting(void);
BOOL restPaused(void);
#ifdef __cplusplus
}
#endif
