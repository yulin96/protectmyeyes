#include "rules.h"
#include <stdio.h>
#include <string.h>
#include <errno.h>

static const struct { BYTE key; const char *name; } names[] = {
    {VK_LCONTROL,"LCtrl"}, {VK_RCONTROL,"RCtrl"}, {VK_LMENU,"LAlt"},
    {VK_RMENU,"RAlt"}, {VK_LSHIFT,"LShift"}, {VK_RSHIFT,"RShift"},
    {VK_CAPITAL,"CapsLock"}, {VK_SPACE,"Space"}, {VK_TAB,"Tab"},
    {VK_RETURN,"Enter"}, {VK_BACK,"Backspace"}, {VK_ESCAPE,"Esc"},
    {VK_INSERT,"Insert"}, {VK_DELETE,"Delete"}, {VK_HOME,"Home"},
    {VK_END,"End"}, {VK_PRIOR,"PageUp"}, {VK_NEXT,"PageDown"},
    {VK_LEFT,"Left"}, {VK_RIGHT,"Right"}, {VK_UP,"Up"}, {VK_DOWN,"Down"},
    {VK_OEM_1,"Semicolon"}, {VK_OEM_PLUS,"Plus"}, {VK_OEM_COMMA,"Comma"},
    {VK_OEM_MINUS,"Minus"}, {VK_OEM_PERIOD,"Period"}, {VK_OEM_2,"Slash"},
    {VK_OEM_3,"Backtick"}, {VK_OEM_4,"LBracket"}, {VK_OEM_5,"Backslash"},
    {VK_OEM_6,"RBracket"}, {VK_OEM_7,"Quote"}
};

BOOL keyName(BYTE k, char *buf) {
    if ((k >= 'A' && k <= 'Z') || (k >= '0' && k <= '9')) {
        buf[0] = k;
        buf[1] = 0;
        return TRUE;
    }
    if (k >= VK_F1 && k <= VK_F24) {
        wsprintfA(buf,"F%d", k - VK_F1 + 1);
        return TRUE;
    }
    for (unsigned i = 0; i < ARRAYSIZE(names); i++) {
        if (names[i].key == k) {
            strcpy(buf, names[i].name);
            return TRUE;
        }
    }
    return FALSE;
}

void describe(char *buf, BYTE m, BYTE k) {
    if (m) {
        keyName(m, buf);
        strcat(buf, "+");
        buf += strlen(buf);
    }
    keyName(k, buf);
}

static BYTE parseKey(const char *s) {
    char buf[32];
    for (int k = 1; k < 256; k++)
        if (keyName((BYTE)k, buf) && !lstrcmpiA(s, buf)) return (BYTE)k;
    return 0;
}

static BOOL parseSide(char *s, BYTE *mod, BYTE *key) {
    char *plus = strchr(s, '+');
    *mod = 0;
    if (plus) {
        *plus = 0;
        *mod = parseKey(s);
        if (!modifier(*mod)) return FALSE;
        s = plus + 1;
    }
    *key = parseKey(s);
    return *key != 0;
}

BOOL validRule(Rule r) {
    char buf[32];
    if (!keyName(r.key, buf) || !keyName(r.toKey, buf)) return FALSE;
    if (r.mod == r.toMod && r.key == r.toKey) return FALSE;
    if (!r.mod && !r.toMod) return TRUE;
    return modifier(r.mod) && modifier(r.toMod) && !modifier(r.key) && !modifier(r.toKey);
}

BOOL duplicate(const Rules *rules, Rule r, int except) {
    for (int i = 0; i < (int)rules->count; i++) {
        Rule other = rules->row[i];
        if (i != except && other.mod == r.mod && other.key == r.key) return TRUE;
    }
    return FALSE;
}

int readRules(const WCHAR *path, Rules *rules) {
    FILE *f = _wfopen(path, L"rb");
    if (!f) return errno == ENOENT ? -1 : -2;
    Rules temp = {0};
    char line[256];
    int n = 0, error = 0;
    while (fgets(line, sizeof(line), f)) {
        n++;
        char *s = line;
        if (n == 1 && !strncmp(s, "\xEF\xBB\xBF", 3)) s += 3;
        if (!strchr(s, '\n') && !feof(f)) { error = n; break; }
        s[strcspn(s, "#\r\n")] = 0;
        char *p = s;
        for (char *q = s; *q; q++) if (*q != ' ' && *q != '\t') *p++ = *q;
        *p = 0;
        if (!*s) continue;
        char *eq = strchr(s, '=');
        if (!eq || temp.count >= MAX_RULES) { error = n; break; }
        *eq = 0;
        Rule r;
        if (!parseSide(s, &r.mod, &r.key) || !parseSide(eq+1, &r.toMod, &r.toKey) ||
            !validRule(r) || duplicate(&temp, r, -1)) {
            error = n;
            break;
        }
        temp.row[temp.count++] = r;
    }
    if (ferror(f)) error = -2;
    fclose(f);
    if (!error) *rules = temp;
    return error;
}

BOOL writeRules(const WCHAR *path, const Rules *rules) {
    WCHAR tmp[MAX_PATH + 8];
    if (lstrlenW(path) >= MAX_PATH) return FALSE;
    wsprintfW(tmp, L"%s.tmp", path);
    FILE *f = _wfopen(tmp, L"wb");
    if (!f) return FALSE;
    BOOL ok = fputs("# TinyKeys - source=target\r\n", f) >= 0;
    for (unsigned i = 0; i < rules->count; i++) {
        Rule r = rules->row[i];
        char src[48], dst[48];
        describe(src, r.mod, r.key);
        describe(dst, r.toMod, r.toKey);
        if (fputs(src, f) < 0 || fputs("=", f) < 0 || fputs(dst, f) < 0 ||
            fputs("\r\n", f) < 0) ok = FALSE;
    }
    if (fclose(f) != 0) ok = FALSE;
    if (ok && MoveFileExW(tmp, path, MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH))
        return TRUE;
    DeleteFileW(tmp);
    return FALSE;
}
