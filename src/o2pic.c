// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Parrot Cart
//
// o2pic.c -- the Odyssey 2's picture on the console (o2pic.h).
#include "o2pic.h"

#include <string.h>

#include "o2glue.h"
#include "scalen/scalen.h"

#define OUT_W   240             // the picture's width on the console
#define LEFT    8               // and where it starts

// O2EM's pens (vdc.c's colortable) to the console's colours, picked by eye
// against MAME's picture (its palette is the 8244's RGB: dark R, G, B and
// their mixes, then the bright ones):
//   0 black        1 dark blue    2 dark green   3 dark cyan
//   4 dark red     5 dark violet  6 dark yellow  7 light grey
//   8 dark grey    9 blue         10 green       11 cyan
//   12 red         13 violet      14 yellow      15 white
uint8_t o2pic_colour[16] = {1, 4, 12, 7, 6, 13, 10, 14, 14, 5, 3, 7, 9, 13, 11, 15};

static scalen_map_t rows;
static uint16_t col_src[OUT_W];         // the console's pixel x shows O2EM's pixel col_src[x]
static uint8_t (*pic)[ARC_W / 2];       // the picture: 256 x 192 colours, two to a byte (the left one low)
static uint32_t pic_hash[ARC_H];        // a hash of each of its lines
static uint32_t shown_hash[ARC_H];      // the lines o2pic_draw last sent
static bool shown_valid;
static void (*over)(int y, uint8_t *out);
static uint32_t over_version;
static int over_y0, over_y1;

static uint32_t hash(const uint8_t *p, int n, uint32_t h) {
    for (int i = 0; i < n; i += 4) {
        uint32_t w;
        memcpy(&w, p + i, 4);
        h = (h ^ w) * 0x9E3779B1u;
        h ^= h >> 15;
    }
    return h;
}

void o2pic_init(uint8_t *mem) {
    pic = (uint8_t(*)[ARC_W / 2])mem;
    scalen_map(&rows, O2_H, ARC_H);
    // 4 of O2EM's pixels to 3: pixels 0, 1, 2, 4, 5, 6, 8 ... Each dot (pixels
    // 1-2, 3-4 ...) is taken once or twice, never left out.
    for (int x = 0; x < OUT_W; x++) col_src[x] = (uint16_t)(x * 4 / 3);
    memset(mem, ARC_BLACK * 0x11, O2PIC_MEM);
    for (int y = 0; y < ARC_H; y++) pic_hash[y] = hash(pic[y], ARC_W / 2, 1);
    shown_valid = false;
    over = NULL;
}

// line y of O2EM's packed picture, a pen a byte (NULL past its edges)
static const uint8_t *unpack(const uint8_t *pens, int y, uint8_t *out) {
    if (y < 0 || y >= O2_H) return NULL;
    const uint8_t *p = pens + y * (O2_W / 2);
    for (int i = 0; i < O2_W / 2; i++) {
        out[2 * i] = p[i] & 15;
        out[2 * i + 1] = p[i] >> 4;
    }
    return out;
}

void o2pic_keep(const uint8_t *pens) {
    static uint8_t a[O2_W], u[O2_W], v[O2_W], b[O2_W], m[O2_W];
    const uint8_t *c = o2pic_colour;
    for (int r = 0; r < ARC_H; r++) {
        const int y = rows.pos[r];
        const uint8_t *line;
        if (rows.pair[r]) {             // two lines made one, a stroke one line high kept (scalen.h)
            scalen_pair_row(unpack(pens, y - 1, a), unpack(pens, y, u), unpack(pens, y + 1, v), unpack(pens, y + 2, b),
                            O2_W, m);
            line = m;
        } else line = unpack(pens, y, u);
        uint8_t *o = pic[r];
        const uint8_t l = c[line[0]], rt = c[line[O2_W - 1]];
        memset(o, l | l << 4, LEFT / 2);
        for (int x = 0; x < OUT_W; x += 2) o[(LEFT + x) / 2] = (uint8_t)(c[line[col_src[x]]] | c[line[col_src[x + 1]]] << 4);
        memset(o + (LEFT + OUT_W) / 2, rt | rt << 4, (ARC_W - LEFT - OUT_W) / 2);
        pic_hash[r] = hash(o, ARC_W / 2, 1);
    }
}

void o2pic_over(void (*line)(int y, uint8_t *out), uint32_t version, int y0, int y1) {
    over = line;
    over_version = version;
    over_y0 = y0;
    over_y1 = y1;
}
void o2pic_over_off(void) { over = NULL; }

void o2pic_line(int y, uint8_t *out) {
    for (int i = 0; i < ARC_W / 2; i++) {
        out[2 * i] = pic[y][i] & 15;
        out[2 * i + 1] = pic[y][i] >> 4;
    }
}

void o2pic_draw(arc_screen_t *s) {
    uint8_t line[ARC_W];
    for (int y = 0; y < ARC_H; y++) {
        const bool o = over && y >= over_y0 && y < over_y1;
        // (an overlay's line: its version, and where it is, as its hash)
        const uint32_t h = o ? (over_version * 0x9E3779B1u) ^ (uint32_t)y ^ 0xA5A5A5A5u : pic_hash[y];
        if (shown_valid && h == shown_hash[y]) continue;
        if (o) over(y - over_y0, line);
        else o2pic_line(y, line);
        const unsigned base = (unsigned)(y >> 3) * 256u + (unsigned)(y & 7);
        for (int cx = 0; cx < 32; cx++) arc_screen_span(s, base + (unsigned)cx * 8, line + cx * 8);
        shown_hash[y] = h;
        arc_screen_band(s, (unsigned)y >> 3);
    }
    shown_valid = true;
    arc_screen_done(s);
}
