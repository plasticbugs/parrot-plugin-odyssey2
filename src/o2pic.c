// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Parrot Cart
//
// o2pic.c -- the Odyssey 2's picture on the console (o2pic.h).
#include "o2pic.h"

#include <string.h>

#include "cvscale.h"
#include "o2glue.h"
#include "scalen/scalen.h"

#define OUT_W   240             // the picture's width on the console
#define LEFT    8               // and where it starts
#define SRC_B   (O2_W / 2)      // a line of O2EM's packed picture, in bytes
#define SRC_W   (SRC_B / 4)     // and in words

// O2EM's pens (vdc.c's colortable) to the console's colours, picked by eye
// against MAME's picture (its palette is the 8244's RGB: dark R, G, B and
// their mixes, then the bright ones):
//   0 black        1 dark blue    2 dark green   3 dark cyan
//   4 dark red     5 dark violet  6 dark yellow  7 light grey
//   8 dark grey    9 blue         10 green       11 cyan
//   12 red         13 violet      14 yellow      15 white
uint8_t o2pic_colour[16] = {1, 4, 12, 7, 6, 13, 10, 14, 14, 5, 3, 7, 9, 13, 11, 15};

static scalen_map_t rows;
static uint8_t (*pic)[ARC_W / 2];       // the picture: 256 x 192 colours, two to a byte (the left one low)
static uint32_t pic_hash[ARC_H];        // a hash of each of its lines
static uint32_t shown_hash[ARC_H];      // the lines o2pic_draw last sent
static uint32_t src_hash[O2_H];         // each of O2EM's lines when last made into the picture
static bool shown_valid, made;
static uint8_t pair_colour[256];        // two pens (a byte of O2EM's) to two colours
static void (*over)(int y, uint8_t *out);
static uint32_t over_version;
static int over_y0, over_y1;

// (each step a one-to-one map of h for a given word, so lines that differ
// in one word never hash the same)
static uint32_t hash(const uint8_t *p, int n, uint32_t h) {
    for (int i = 0; i < n; i += 4) {
        uint32_t w;
        memcpy(&w, p + i, 4);
        h = (h ^ w) * 0x9E3779B1u;
    }
    return h ^ h >> 15;
}

void o2pic_init(uint8_t *mem, o2spr_mem_t *spr) {
    pic = (uint8_t(*)[ARC_W / 2])mem;
    scalen_map(&rows, O2_H, ARC_H);
    for (int i = 0; i < 256; i++) pair_colour[i] = (uint8_t)(o2pic_colour[i & 15] | o2pic_colour[i >> 4] << 4);
    memset(mem, ARC_BLACK * 0x11, O2PIC_MEM);
    for (int y = 0; y < ARC_H; y++) pic_hash[y] = hash(pic[y], ARC_W / 2, 1);
    shown_valid = made = false;
    over = NULL;
    o2spr_init(spr, &rows);
}

// pen x of a packed line (0 past its ends, or with no line)
static inline uint8_t pen(const uint8_t *line, int x) {
    if (!line || x < 0 || x >= O2_W) return 0;
    return line[x >> 1] >> ((x & 1) * 4) & 15;
}

// lines u and v made one, as lib/scalen's scalen_pair_row() makes them (the
// same rules, from the SDK's cvscale.h), packed: where u and v are the same,
// that's the line
static void merge(const uint8_t *above, const uint8_t *u, const uint8_t *v, const uint8_t *below, uint8_t *out) {
    for (int i = 0; i < SRC_B; i += 4) {
        uint32_t wu, wv;
        memcpy(&wu, u + i, 4);
        memcpy(&wv, v + i, 4);
        if (wu == wv) {
            memcpy(out + i, &wu, 4);
            continue;
        }
        uint32_t m = 0;
        for (int n = 0; n < 8; n++) {
            const int x = 2 * i + n;
            const uint8_t pu = pen(u, x), pv = pen(v, x), b = pen(above, x), a = pen(below, x);
            uint8_t p = cvscale_pick(pu, pv, b, a);
            if (cvscale_mid_asks(p, pu, pv, b, a))
                p = cvscale_mid_then(pu, pv, pen(u, x - 1), pen(u, x + 1), pen(v, x - 1), pen(v, x + 1));
            m |= (uint32_t)p << (4 * n);
        }
        memcpy(out + i, &m, 4);
    }
}

// a packed line of O2EM's to a line of the picture. The console's 240
// pixels are 4/3 of O2EM's: of each 4 (1-2, 3-4 ... are the 8244's dots)
// the first 3, so each dot is shown once or twice, never left out. The
// margins take the colour at the picture's edge.
static void make_line(const uint8_t *src, uint8_t *o) {
    const uint8_t *c = o2pic_colour;
    const uint8_t l = c[src[0] & 15], r = c[src[SRC_B - 1] >> 4];
    memset(o, l | l << 4, LEFT / 2);
    uint8_t *d = o + LEFT / 2;
    for (int i = 0; i < SRC_B; i += 4) {        // 8 pens to 6 pixels
        uint32_t w;
        memcpy(&w, src + i, 4);
        d[0] = pair_colour[w & 0xFF];
        d[1] = (uint8_t)(c[w >> 8 & 15] | c[w >> 16 & 15] << 4);
        d[2] = (uint8_t)(c[w >> 20 & 15] | c[w >> 24 & 15] << 4);
        d += 3;
    }
    memset(d, r | r << 4, (ARC_W - LEFT - OUT_W) / 2);
}

void o2pic_keep(const uint8_t *pens) {
    o2spr_frame();                      // (into pens, those the console doesn't show)
    // which of O2EM's lines changed since they were last made into the picture
    static bool changed[O2_H + 1];
    for (int y = 0; y < O2_H; y++) {
        const uint32_t h = hash(pens + y * SRC_B, SRC_B, 7);
        changed[y] = !made || h != src_hash[y];
        src_hash[y] = h;
    }
    made = true;
    for (int r = 0; r < ARC_H; r++) {
        const int y = rows.pos[r];
        const uint8_t *u = pens + y * SRC_B;
        if (!rows.pair[r]) {
            if (!changed[y]) continue;
            make_line(u, pic[r]);
        } else {
            // (two lines made one, a stroke one line high kept: lib/scalen)
            if (!(changed[y] || changed[y + 1] || (y > 0 && changed[y - 1]) || (y + 2 < O2_H && changed[y + 2])))
                continue;
            uint8_t m[SRC_B];
            merge(y > 0 ? u - SRC_B : NULL, u, u + SRC_B, y + 2 < O2_H ? u + 2 * SRC_B : NULL, m);
            make_line(m, pic[r]);
        }
        pic_hash[r] = hash(pic[r], ARC_W / 2, 1);
    }
    o2spr_look((const uint8_t(*)[ARC_W / 2])pic);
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
    o2spr_draw(s, over ? over_y0 : 0, over ? over_y1 : 0);
    arc_screen_done(s);
}
