// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Parrot Cart
//
// o2osk.c -- the Odyssey 2's keyboard on the screen (o2osk.h).
#include "o2osk.h"

#include <string.h>

#include "cvinput.h"
#include "font8.h"                      // the menu's 8x8 font, ASCII 32-95
#include "o2glue.h"

#define C_BACK  4                       // dark blue
#define C_TEXT  15                      // white
#define C_CUR   11                      // light yellow, the key the cursor is on
#define C_HELD  10                      // dark yellow, while it's held

typedef struct {
    uint8_t row, col, w;                // where, in 8x8 characters
    int8_t key;                         // O2K_*, or -1 for an action
    uint8_t action;
    const char *label;                  // (NULL: the key's own name)
} cell_t;

#define K(r, c, k) {r, c, 1, k, OSK_NONE, NULL}
static const cell_t cells[] = {
    K(0, 1, O2K_1), K(0, 3, O2K_2), K(0, 5, O2K_3), K(0, 7, O2K_4), K(0, 9, O2K_5),
    K(0, 11, O2K_6), K(0, 13, O2K_7), K(0, 15, O2K_8), K(0, 17, O2K_9), K(0, 19, O2K_0),
    K(0, 22, O2K_PLUS), K(0, 24, O2K_MINUS), K(0, 26, O2K_TIMES), K(0, 28, O2K_DIVIDE), K(0, 30, O2K_EQUALS),
    K(1, 2, O2K_Q), K(1, 4, O2K_W), K(1, 6, O2K_E), K(1, 8, O2K_R), K(1, 10, O2K_T),
    K(1, 12, O2K_Y), K(1, 14, O2K_U), K(1, 16, O2K_I), K(1, 18, O2K_O), K(1, 20, O2K_P),
    K(1, 23, O2K_QUESTION), K(1, 25, O2K_PERIOD),
    K(2, 3, O2K_A), K(2, 5, O2K_S), K(2, 7, O2K_D), K(2, 9, O2K_F), K(2, 11, O2K_G),
    K(2, 13, O2K_H), K(2, 15, O2K_J), K(2, 17, O2K_K), K(2, 19, O2K_L),
    {2, 23, 5, O2K_ENTER, OSK_NONE, NULL},
    K(3, 4, O2K_Z), K(3, 6, O2K_X), K(3, 8, O2K_C), K(3, 10, O2K_V), K(3, 12, O2K_B),
    K(3, 14, O2K_N), K(3, 16, O2K_M),
    {3, 19, 5, O2K_SPACE, OSK_NONE, NULL},
    {3, 25, 5, O2K_CLEAR, OSK_NONE, NULL},
    {4, 1, 5, -1, OSK_RESET, "RESET"},
    {4, 7, 12, -1, OSK_STICKS, NULL},
    {4, 20, 7, -1, OSK_SPRITES, NULL},
    {4, 28, 4, -1, OSK_DONE, "DONE"},
};
#define CELLS ((int)(sizeof cells / sizeof cells[0]))
#define STICKS_CELL (CELLS - 3)
#define SPRITES_CELL (CELLS - 2)

static struct {
    bool open, dirty;
    int cur;
    uint8_t was;                        // the stick and fire as they were
    uint8_t hold;                       // lists the stick has been held (for the repeat)
    bool pressing;                      // fire held on a key
    char sticks[16];
    bool no_sprites;
    uint32_t version;                   // what it shows changed
} o = {.cur = 0, .sticks = "STICKS BOTH"};

void osk_open(void) {
    o.open = true;
    o.dirty = true;
    o.was = 0xFF;                       // a fire button already held doesn't press
    o.pressing = false;
}
void osk_close(void) { o.open = false; }
bool osk_is_open(void) { return o.open; }

void osk_sticks_label(const char *s) {
    if (strncmp(o.sticks, s, sizeof o.sticks - 1)) {
        strncpy(o.sticks, s, sizeof o.sticks - 1);
        o.dirty = true;
    }
}

void osk_sprites(bool on) {
    if (o.no_sprites == on) o.dirty = true;
    o.no_sprites = !on;
}

static int centre(int i) { return cells[i].col * 2 + cells[i].w; }

// the cell in the row above or below (dir -1, +1) nearest the cursor
static int vertical(int dir) {
    const int row = cells[o.cur].row + dir;
    if (row < 0 || row > 4) return o.cur;
    int best = o.cur, bd = 1 << 20;
    for (int i = 0; i < CELLS; i++) {
        if (cells[i].row != row) continue;
        const int d = centre(i) > centre(o.cur) ? centre(i) - centre(o.cur) : centre(o.cur) - centre(i);
        if (d < bd) bd = d, best = i;
    }
    return best;
}

osk_action_t osk_step(uint8_t held, uint8_t down[6]) {
    osk_action_t act = OSK_NONE;
    const uint8_t dirs = held & (CVIN_UP | CVIN_DOWN | CVIN_LEFT | CVIN_RIGHT);
    const bool fire = held & (CVIN_FIRE_L | CVIN_FIRE_R);
    if (o.was == 0xFF) o.was = held;    // (just opened)
    const bool fresh = dirs && (dirs != (o.was & 15));
    o.hold = dirs ? (uint8_t)(o.hold < 255 ? o.hold + 1 : 255) : 0;
    if (!o.pressing && (fresh || (o.hold > 18 && o.hold % 5 == 0))) {
        const int before = o.cur;
        if (dirs & CVIN_LEFT && o.cur > 0 && cells[o.cur - 1].row == cells[o.cur].row) o.cur--;
        if (dirs & CVIN_RIGHT && o.cur < CELLS - 1 && cells[o.cur + 1].row == cells[o.cur].row) o.cur++;
        if (dirs & CVIN_UP) o.cur = vertical(-1);
        if (dirs & CVIN_DOWN) o.cur = vertical(1);
        if (o.cur != before) o.dirty = true;
    }
    if (fire && !(o.was & (CVIN_FIRE_L | CVIN_FIRE_R))) {
        o.pressing = true;
        o.dirty = true;
        if (cells[o.cur].key < 0) act = (osk_action_t)cells[o.cur].action;
    }
    if (!fire && o.pressing) {
        o.pressing = false;
        o.dirty = true;
    }
    if (o.pressing && cells[o.cur].key >= 0) down[cells[o.cur].key >> 3] |= (uint8_t)(1u << (cells[o.cur].key & 7));
    o.was = held;
    if (act == OSK_DONE) o.open = false;
    return act;
}

uint32_t osk_version(void) {
    if (o.dirty) {
        o.dirty = false;
        o.version++;
    }
    return o.version;
}

void osk_line(int y, uint8_t *out) {
    const int row = y >> 3, r = y & 7;
    memset(out, C_BACK, 256);
    for (int i = 0; i < CELLS; i++) {
        const cell_t *c = &cells[i];
        if (c->row != row) continue;
        const char *label = c->label ? c->label : i == STICKS_CELL ? o.sticks :
                            i == SPRITES_CELL ? (o.no_sprites ? "SPR OFF" : "SPR ON") : o2_key_name(c->key);
        const bool cur = i == o.cur;
        const uint8_t bg = cur ? (o.pressing ? C_HELD : C_CUR) : C_BACK, fg = cur ? 1 : C_TEXT;
        const int len = (int)strlen(label);
        for (int x = 0; x < c->w; x++) {
            const char ch = x < len ? label[x] : ' ';
            const int g = ch >= 32 && ch < 96 ? ch : '?';
            uint8_t *p = out + (c->col + x) * 8;
            // (font8 draws '=' as '?': the key's own two bars here)
            const uint8_t bits = g == '=' ? (r == 2 || r == 4 ? 0x7E : 0) : font8[g - 32][r];
            for (int b = 0; b < 8; b++) p[b] = (bits >> (7 - b) & 1) ? fg : bg;
        }
    }
}
