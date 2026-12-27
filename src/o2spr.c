// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Parrot Cart
//
// o2spr.c -- the Odyssey 2's sprites as the ColecoVision's own (o2spr.h).
#include "o2spr.h"

#include <string.h>

#include "o2em_cart.h"
#include "o2pic.h"
#include "vmachine.h"

#if defined(__GNUC__) && !defined(__clang__)
#pragma GCC optimize("Os")              // (RAM is short, and there are 4 sprites)
#endif

#define HOLD 90                         // frames in the picture after the last time it didn't fit
#define KEEP 30                         // looks (4 frames each) a character stays a sprite after it last lost a colour

static o2spr_mem_t *mem;
static const scalen_map_t *rows;
static bool on;

void o2spr_init(o2spr_mem_t *m, const scalen_map_t *r) {
    if (m) memset(m, 0, sizeof *m);
    mem = m;
    rows = r;
    on = m != NULL;
    o2em_char_mask = 0;
}
void o2spr_on(bool yes) {
    on = yes && mem;
    if (!on) o2em_char_mask = 0;
}
bool o2spr_is_on(void) { return on; }

// The console's lines and columns of a sprite, as o2pic.c scales the
// picture: 6 columns for 8 of O2EM's pixels, and lib/scalen's lines, where
// two made one follow its rules (a stroke one line high is kept).
static void shape(const o2em_sprite_t *e, o2spr_t *o) {
    const int x0 = e->x, y0 = e->y, t = e->t;
    const int dbl = t >> 2 & 1, size = 16 << dbl, tall = e->rows << (1 + dbl);
    o->n = e->n;
    o->colour = o2pic_colour[e->pen & 15];
    // its first column: the first whose pixel is x0 or after (pixels 0, 1, 2 of each 4 have one)
    const int from = x0 < 0 ? 0 : x0, q = from >> 2, c0 = (from & 3) == 3 ? 3 * q + 3 : 3 * q + (from & 3);
    o->x = (int16_t)(8 + c0);
    uint32_t bits[10] = {0};
    for (int j = 0; j < e->rows; j++) {
        const int sm = j & 1 ? t & 1 : (t >> 1 ^ t) & 1;    // the line half a dot right
        const uint8_t d = e->dots[j];
        uint32_t m = 0;
        if (d)
            for (int c = c0, k = 31; c < 240; c++, k--) {
                const int b = c / 3 * 4 + c % 3 - x0 - sm;
                if (b >= size) break;
                if (b >= 0 && (d >> (b >> (1 + dbl)) & 1)) m |= 1u << k;
            }
        bits[j] = m;
    }
    // line l of O2EM's
#define LINE(l) ((l) >= y0 && (l) < y0 + tall && (l) >= e->lo && (l) < e->hi ? bits[((l) - y0) >> (1 + dbl)] : 0)
    int r = y0 * 4 / 5;                 // (about: then the first line that has any of its)
    while (r > 0 && rows->pos[r] + rows->pair[r] >= y0) r--;
    while (r < ARC_H && rows->pos[r] + rows->pair[r] < y0) r++;
    o->y = (int16_t)r;
    int n = 0;
    for (; r < ARC_H && n < O2SPR_LINES && rows->pos[r] < y0 + tall; r++, n++) {
        const int l = rows->pos[r];
        const uint32_t u = LINE(l);
        o->m[n] = u;
        if (!rows->pair[r]) continue;
        const uint32_t v = LINE(l + 1);
        if (u == v) continue;
        const uint32_t a = LINE(l - 1), b = LINE(l + 2);
        o->m[n] = (u & v) | (u & ~v & ~(a & b)) | (v & ~u & (~(a | b) | (~(a & b) & (v << 1 | v >> 1))));
    }
    o->lines = (uint8_t)n;
#undef LINE
}

// the console's sprites for o (up to 4), at out: the parts with something in them
static int pieces(const o2spr_t *o, arc_sprite_t *out) {
    int n = 0;
    for (int top = 0; top < o->lines; top += 16)
        for (int half = 0; half < 2; half++) {
            arc_sprite_t *a = &out[n];
            uint32_t any = 0;
            for (int r = 0; r < 16; r++) {
                const uint32_t m = top + r < o->lines ? o->m[top + r] : 0;
                a->rows[r] = (uint16_t)(half ? m : m >> 16);
                any |= a->rows[r];
            }
            if (!any) continue;
            a->x = (int16_t)(o->x + 16 * half);
            a->y = (int16_t)(o->y + top);
            a->colour = o->colour;
            if (a->x < ARC_W) n++;
        }
    return n;
}

// the n sprites at a on the lines, if there's room
static bool fits(const arc_sprite_t *a, int n) {
    uint8_t *line = mem->line;
    for (int i = 0; i < n; i++)
        for (int r = 0; r < 16 && a[i].y + r < ARC_H; r++) line[a[i].y + r]++;
    bool ok = true;
    for (int i = 0; i < n; i++)
        for (int r = 0; r < 16 && a[i].y + r < ARC_H; r++) ok &= line[a[i].y + r] <= 4;
    if (!ok)
        for (int i = 0; i < n; i++)
            for (int r = 0; r < 16 && a[i].y + r < ARC_H; r++) line[a[i].y + r]--;
    return ok;
}

// The rows of 8 pixels where sprite n, drawn into the picture, would make
// a third colour: what it gains as a sprite (from the last frame's picture)
static __attribute__((noinline)) int gain(int n, int count) {
    int g = 0;
    for (int i = 0; i < count; i++) {
        const o2spr_t *o = &mem->at[i];
        if (o->n != n) continue;
        for (int r = 0; r < o->lines && o->y + r < ARC_H; r++)
            for (int cx = o->x >> 3; cx <= (o->x + 31) >> 3 && cx < ARC_W / 8; cx++) {
                const int at = cx * 8 - o->x;       // the cell's first pixel in its own
                const uint32_t part = 0xFF000000u;
                if (!(o->m[r] & (at < 0 ? part << -at : part >> at))) continue;
                uint32_t set = 0;
                for (int k = 0; k < 4; k++) {
                    const uint8_t v = mem->pic[o->y + r][cx * 4 + k];
                    set |= 1u << (v & 15) | 1u << (v >> 4);
                }
                set &= ~(1u << o->colour);
                if (set & (set - 1)) g++;
            }
    }
    return g;
}

// o behind f, which is in the picture: f's pixels are left clear in o
static void behind(o2spr_t *o, const o2spr_t *f) {
    const int dx = f->x - o->x, dy = f->y - o->y;
    if (dx <= -32 || dx >= 32) return;
    for (int r = 0; r < f->lines; r++) {
        const int l = r + dy;
        if (l >= 0 && l < o->lines) o->m[l] &= ~(dx >= 0 ? f->m[r] >> dx : f->m[r] << -dx);
    }
}

// the frame's that `which` names, into O2EM's picture, the front last
static void into_picture(uint32_t which, int count) {
    for (int k = 0; k < O2SPR_THINGS; k++) {
        const int n = k < 28 ? k + 4 : 31 - k;      // the characters from the first, then sprites 3 to 0
        for (int i = 0; which >> n & 1 && i < count; i++)
            if (o2em_sprites[i].n == n) o2em_sprite_draw(&o2em_sprites[i]);
    }
}

void o2spr_frame(void) {
    const int count = o2em_sprite_count;
    o2em_sprite_count = 0;
    if (!on) {
        if (mem) mem->nout = 0;
        into_picture(0xFFFFFFFF, count);
        return;
    }
    o2spr_mem_t *const m = mem;
    uint32_t here = 0, picture = 0;     // the frame's things, and those that go into the picture
    memset(m->line, 0, sizeof m->line);
    m->nout = 0;
    for (int i = 0; i < count; i++) {
        shape(&o2em_sprites[i], &m->at[i]);
        here |= 1u << o2em_sprites[i].n;
    }
    // the four first: where they don't fit, the one that gains least goes
    // into the picture (those that still have to wait after the rest: a line
    // they can't share is no reason to put another in the picture), then
    // the characters
    arc_sprite_t p[4];
again:
    for (int pass = 0; pass < 3; pass++)
        for (int n = pass < 2 ? 0 : 4; n < (pass < 2 ? 4 : O2SPR_THINGS); n++) {
            if (!(here >> n & 1) || (pass < 2 && (m->hold[n] != 0) != pass)) continue;
            bool ok = true;
            for (int i = 0; i < count; i++)
                if (m->at[i].n == n) ok &= fits(p, pieces(&m->at[i], p));
            if (!ok && !pass) {
                int least = n, g = m->pic ? gain(n, count) : 0;
                for (int f = 0; f < n; f++) {
                    if (!(here >> f & 1) || m->hold[f]) continue;
                    bool beside = false;            // on a line of n's
                    for (int i = 0; i < count; i++)
                        for (int j = 0; j < count; j++)
                            beside |= m->at[i].n == n && m->at[j].n == f && m->at[i].y < m->at[j].y + 32 && m->at[j].y < m->at[i].y + 32;
                    const int gf = beside && m->pic ? gain(f, count) : g;
                    if (gf < g) least = f, g = gf;
                }
                m->hold[least] = HOLD;
                m->into_picture++;
                memset(m->line, 0, sizeof m->line);
                goto again;
            }
            if (!ok) {
                m->hold[n] = HOLD;
                m->into_picture++;
                if (n >= 4) o2em_char_mask &= ~(1u << n);
            }
            if (m->hold[n]) picture |= 1u << n;
        }
    for (int k = 0; k < O2SPR_THINGS; k++) {
        const int n = k < 4 ? k : 35 - k;           // the front first: the sprites, then the last character
        if (!((here & ~picture) >> n & 1)) continue;
        for (int i = 0; i < count; i++) {
            o2spr_t *o = &m->at[i];
            if (o->n != n) continue;
            for (int f = 0; picture && f < count; f++) {
                const int fn = m->at[f].n;
                if ((picture >> fn & 1) && (n < 4 ? fn < n : fn < 4 || fn > n)) behind(o, &m->at[f]);
            }
            if (m->nout <= ARC_SPR_MAX - 4) m->nout += pieces(o, m->out + m->nout);
        }
    }
    for (int n = 0; n < O2SPR_THINGS; n++)
        if (m->hold[n]) m->hold[n]--;
    if (picture) into_picture(picture, count);
}

// Character n (4 to 31) as the registers have it now: its box on the
// console (about: a pixel or two more), and its pen. False: not shown.
typedef struct {
    int x0, x1, y0, y1;
    uint8_t colour;
} box_t;
static bool box(int n, box_t *b) {
    const uint8_t *r = VDCwrite + (n < 16 ? n * 4 : n >> 2 << 4);   // y and x: a quad's are its first's
    const uint8_t *c = VDCwrite + n * 4;
    const int y = r[0] & 0xFE, x = (r[1] - 8) * 2 + 13 + (n < 16 ? 0 : (n & 3) * 32);
    int rows = 8 - (n < 16 ? ((r[0] >> 1) + c[2]) % 8 : ((r[0] >> 1) + (VDCwrite + (n | 3) * 4)[2] + 1) % 8);
    if (n < 16) {
        rows = 8 - (r[0] >> 1) % 8 - c[2] % 8;
        if (rows < 3) rows += 7;
        if (r[1] >= 157) return false;
    }
    if (!y || y >= 232 || x < 0 || x > 300 || rows < 1) return false;
    b->x0 = 8 + x * 3 / 4;
    b->x1 = b->x0 + 12;
    b->y0 = y * 4 / 5;
    b->y1 = (y + 2 * rows) * 4 / 5;
    if (b->y1 > ARC_H) b->y1 = ARC_H;
    const int cl = c[3] >> 1 & 7;
    b->colour = o2pic_colour[((cl & 2) | (cl & 1) << 2 | (cl & 4) >> 2) + 8];
    return true;
}

// A quarter of the characters each frame: the ones that lose colours where
// they are become sprites, if their lines have room
void o2spr_look(const uint8_t (*pic)[ARC_W / 2]) {
    if (!on) return;
    o2spr_mem_t *const m = mem;
    m->pic = pic;
    m->look = (m->look + 1) & 3;
    if ((VDCwrite[0xA0] & 0x20) == 0) return;       // (none shown now)
    for (int n = 4 + m->look; n < O2SPR_THINGS; n += 4) {
        const uint32_t bit = 1u << n;
        const bool is = o2em_char_mask & bit;
        box_t b, o;
        if (m->hold[n] || !box(n, &b)) {
            if (is && !--m->keep[n]) o2em_char_mask &= ~bit;
            continue;
        }
        // its cells that have two colours beside its own
        int lost = 0;
        for (int y = b.y0; y < b.y1; y++)
            for (int cx = b.x0 >> 3; cx <= b.x1 >> 3 && cx < 32; cx++) {
                uint32_t set = 0;
                for (int k = 0; k < 4; k++) {
                    const uint8_t v = pic[y][cx * 4 + k];
                    set |= 1u << (v & 15) | 1u << (v >> 4);
                }
                // (as a sprite it isn't in pic: its own colour is one more)
                const bool mine = set >> b.colour & 1;
                set &= ~(1u << b.colour);
                if ((mine || is) && (set & (set - 1))) lost++;
            }
        bool under = false;                         // one that stays in the picture is over it
        for (int f = n + 1; f < O2SPR_THINGS && !under; f++)
            under = !(o2em_char_mask >> f & 1) && box(f, &o) && o.x0 < b.x1 && b.x0 < o.x1 && o.y0 < b.y1 && b.y0 < o.y1;
        if (is) {
            if (lost) m->keep[n] = KEEP;
            if (under || !--m->keep[n]) o2em_char_mask &= ~bit;
        } else if (lost && !under) {
            for (int y = b.y0; y < b.y0 + 16 && y < ARC_H; y++)
                if (m->line[y] > 3) under = true;
            if (under) continue;
            o2em_char_mask |= bit;
            m->keep[n] = KEEP;
        }
    }
}

void o2spr_draw(arc_screen_t *s, int y0, int y1) {
    if (!mem) return;
    if (y0 >= y1) {
        arc_sprites_set(s, mem->out, mem->nout);
        return;
    }
    arc_sprite_t out[ARC_SPR_MAX];
    int n = 0;
    for (int i = 0; i < mem->nout; i++) {
        arc_sprite_t *a = &out[n];
        *a = mem->out[i];
        uint16_t any = 0;
        for (int r = 0; r < 16; r++) {
            if (a->y + r >= y0 && a->y + r < y1) a->rows[r] = 0;
            any |= a->rows[r];
        }
        if (any) n++;
    }
    arc_sprites_set(s, out, n);
}
