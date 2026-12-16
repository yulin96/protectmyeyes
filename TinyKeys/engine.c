#include "engine.h"

void initEngine(Engine *e, const Rules *rules) {
    ZeroMemory(e, sizeof(*e));
    e->rules = *rules;
    for (unsigned i = 0; i < rules->count; i++) {
        Rule r = rules->row[i];
        if (!r.mod) e->single[r.key] = r.toKey;
    }
}

static void emit(Batch *b, BYTE key, BOOL up) {
    b->v[b->n++] = (Stroke){key, !!up};
}

// A harmless unassigned virtual key prevents a bare Alt release opening menus.
static void maskMenu(Batch *b) {
    emit(b, 0xE8, FALSE);
    emit(b, 0xE8, TRUE);
}

static BOOL switcher(const Rule *r) {
    return r && alt(r->toMod) && r->toKey == VK_TAB;
}

static BOOL repeatable(BYTE k) {
    return !modifier(k) && !win(k) && k != VK_CAPITAL &&
           k != VK_NUMLOCK && k != VK_SCROLL;
}

static const Rule *match(const Engine *e, BYTE k) {
    if (e->refs[VK_LWIN] || e->refs[VK_RWIN]) return NULL;
    for (unsigned i = 0; i < e->rules.count; i++) {
        const Rule *r = &e->rules.row[i];
        if (!r->mod || r->key != k || !e->refs[r->mod]) continue;
        BOOL exact = TRUE;
        for (int m = VK_LSHIFT; m <= VK_RMENU; m++) {
            if (m != r->mod && e->refs[m] && !(switcher(r) && shift(m))) exact = FALSE;
        }
        if (exact) return r;
    }
    return NULL;
}

// Source-modifier refs stay physical while the alternate modifier is visible.
static void beginShortcut(Engine *e, const Rule *r, Batch *b) {
    e->active = r;
    if (r->mod == r->toMod) return;
    if (alt(r->mod)) maskMenu(b);
    emit(b, r->mod, TRUE);
    if (!e->refs[r->toMod]) emit(b, r->toMod, FALSE);
}

static void endShortcut(Engine *e, Batch *b) {
    const Rule *r = e->active;
    e->active = NULL;
    if (e->held[r->key]) {
        e->held[r->key] = 0;
        e->cancelled[r->key] = TRUE;
        if (!--e->refs[r->toKey]) emit(b, r->toKey, TRUE);
    }
    if (r->mod == r->toMod) {
        if (!e->refs[r->mod]) emit(b, r->mod, TRUE);
        return;
    }
    if (!e->refs[r->toMod]) emit(b, r->toMod, TRUE);
    if (e->refs[r->mod]) {
        emit(b, r->mod, FALSE);
        if (alt(r->mod)) maskMenu(b);
    }
}

void handleKey(Engine *e, BYTE k, BOOL up, Batch *b) {
    b->n = 0;
    if (e->cancelled[k]) {
        if (up) e->cancelled[k] = FALSE;
        return;
    }
    const Rule *r = e->active;
    BYTE out = e->held[k];
    if (up) {
        if (!out) { emit(b, k, TRUE); return; }
        e->held[k] = 0;
        BOOL last = !--e->refs[out];
        if (r && out == r->mod) {
            if (last) endShortcut(e, b);
            return;
        }
        if (last) emit(b, out, TRUE);
        if (r && k == r->key && !switcher(r)) endShortcut(e, b);
        return;
    }
    if (out) {
        if (repeatable(out) || (out == k && !(r && out == r->mod)))
            emit(b, out, FALSE);
        return;
    }

    out = e->single[k] ? e->single[k] : k;
    // On AltGr layouts Windows also sends a left Ctrl. Preserve this chord.
    if (k == VK_RMENU && e->refs[VK_LCONTROL]) out = k;
    if (r && k != r->key) {
        // Esc must reach the switcher before Alt is released, or it confirms
        // the selection and then sends Esc to the newly focused window.
        if (switcher(r) && out == VK_ESCAPE) {
            e->held[k] = out;
            e->refs[out]++;
            emit(b, out, FALSE);
            endShortcut(e, b);
            return;
        }
        BOOL navigate = switcher(r) && (shift(out) || (out >= VK_LEFT && out <= VK_DOWN));
        if (!navigate && out != r->mod) {
            endShortcut(e, b);
            r = NULL;
        }
    }
    if (!r && !modifier(k) && !win(k)) {
        r = match(e, k);
        if (r) beginShortcut(e, r, b);
    }
    if (r && k == r->key) out = r->toKey;
    e->held[k] = out;
    if (!e->refs[out]++ || repeatable(out)) emit(b, out, FALSE);
}
