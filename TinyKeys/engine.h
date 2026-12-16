#pragma once
#include <windows.h>

#define MAX_RULES 32
typedef struct { BYTE mod, key, toMod, toKey; } Rule;
typedef struct { unsigned count; Rule row[MAX_RULES]; } Rules;
static const Rules defaults = {4, {
    {VK_LCONTROL, VK_TAB, VK_LMENU, VK_TAB},
    {0, VK_CAPITAL, 0, VK_LSHIFT},
    {0, VK_RMENU, 0, VK_CAPITAL},
    {VK_LMENU, 'C', VK_LCONTROL, 'C'}
}};

static inline BOOL modifier(BYTE k) {
    return k >= VK_LSHIFT && k <= VK_RMENU;
}
static inline BOOL alt(BYTE k) { return k == VK_LMENU || k == VK_RMENU; }
static inline BOOL shift(BYTE k) { return k == VK_LSHIFT || k == VK_RSHIFT; }
static inline BOOL win(BYTE k) { return k == VK_LWIN || k == VK_RWIN; }

typedef struct {
    Rules rules;
    BYTE single[256];        // Physical key -> configured single key
    BYTE held[256];          // Physical key -> output chosen on first down
    BYTE refs[256];          // Multiple sources can own the same output
    const Rule *active;      // Temporarily substitute a shortcut modifier
    BOOL cancelled[256];     // Swallow repeats after modifier-first release
} Engine;

typedef struct { BYTE key, up; } Stroke;
typedef struct { unsigned n; Stroke v[16]; } Batch;
void initEngine(Engine *e, const Rules *rules);
void handleKey(Engine *e, BYTE key, BOOL up, Batch *b);
