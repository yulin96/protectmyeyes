#pragma once
#include "engine.h"

BOOL keyName(BYTE k, char *buf);
BOOL validRule(Rule r);
BOOL duplicate(const Rules *rules, Rule r, int except);
void describe(char *buf, BYTE m, BYTE k);
int readRules(const WCHAR *path, Rules *rules); // 0 OK, -1 missing, -2 I/O, >0 line
BOOL writeRules(const WCHAR *path, const Rules *rules);
