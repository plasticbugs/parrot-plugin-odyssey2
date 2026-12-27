// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Parrot Cart
//
// o2pic.h -- the Odyssey 2's picture on the console's 256 x 192 bitmap.
//
// O2EM draws 320 x 240 of its pens. The 8244's dots are two of those
// pixels wide, always on the same pairs (1-2, 3-4 ...), so 320 pixels are
// 160 dots, and the console's 240 pixels (the same width on the TV: its
// pixel is 4/3 of O2EM's) show every dot, at 2 and 1 pixels by turns.
// The 240 lines become 192 (lib/scalen: 48 pairs of lines made one, a
// stroke one line high kept). That leaves 8 pixels either side, which
// take the colour at the picture's edge.
//
// At each of the machine's frames, o2pic_keep() makes the console's
// picture of it, and o2pic_draw() puts the last one made on the screen:
// only the lines that changed since the last (a hash of each is kept).
// The sprites aren't in O2EM's picture (o2em_cart.h): o2spr.c gives them to
// the console, and draws those it can't show into the picture first.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "arcade/arcscreen.h"
#include "o2spr.h"

#define O2PIC_MEM (ARC_W / 2 * ARC_H)   // the RAM it needs: 256 x 192 colours, two to a byte

// mem: O2PIC_MEM bytes, its own from now on (main.c lends it what the card
// used at the start)
// spr: the room for the sprites the console shows itself (o2spr.h), or NULL:
// all of them in the picture
void o2pic_init(uint8_t *mem, o2spr_mem_t *spr);
// the TMS9918 colour for each of O2EM's pens
extern uint8_t o2pic_colour[16];
// a frame of O2EM's pens, 320 x 240 packed two to a byte (the left one low)
void o2pic_keep(const uint8_t *pens);
// the picture onto the screen (arc_screen_span for each line that changed), then arc_screen_done
// and the sprites (arc_sprites_set, if the screen has them)
void o2pic_draw(arc_screen_t *s);

// Something drawn over the picture (the on-screen keyboard): lines y0 to
// y1 - 1 come from line(y - y0, out) while it's on, and are drawn again
// when version changes. o2pic_draw puts the picture back when it goes.
void o2pic_over(void (*line)(int y, uint8_t *out), uint32_t version, int y0, int y1);
void o2pic_over_off(void);

// line y of the picture as the screen will have it (256 TMS9918 colours), for tests
void o2pic_line(int y, uint8_t *out);
