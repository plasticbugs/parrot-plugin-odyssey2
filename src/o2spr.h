// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Parrot Cart
//
// o2spr.h -- the Odyssey 2's sprites as the ColecoVision's own.
//
// The bitmap has two colours in 8 pixels, so a sprite drawn into it runs
// its colour into what's behind. As one of the console's sprites it keeps
// its own colour, and the picture behind it keeps its two.
//
// The 8244 has four sprites of 8 x 8 dots in one colour, in front of
// everything else. One takes one of the console's 16 x 16 sprites, and a
// double size one up to four. Its dots go to the same pixels as in the
// picture (o2pic.h), so it lines up with what's drawn there.
//
// The console shows four on a line. Where the sprites need more, the one
// that loses least by it goes into the picture as before, and stays there until they have fitted for a
// while, so it doesn't change back and forth.
//
// The 8244's characters (12, and 4 quads of 4) are drawn into the picture.
// One that would lose colours there, a player on a line of the field say,
// becomes a sprite too where the lines have room after the four. It stays
// one for a while after it stops losing any, and once it has had to go
// back into the picture it stays there for a while as well.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#include "arcade/arcscreen.h"
#include "scalen/scalen.h"

#define O2SPR_LINES  28                 // a double size sprite's 32 lines at 4/5, and a line
#define O2SPR_THINGS 32                 // the 4 sprites and the 28 characters (o2em_cart.h's n)

typedef struct {
    uint8_t n, colour;                  // which (0 the front sprite), and its TMS9918 colour
    uint8_t lines;
    int16_t x, y;                       // its top left on the console
    uint32_t m[O2SPR_LINES];            // its pixels, bit 31 the left one
} o2spr_t;

typedef struct {
    arc_sprites_t tables;               // lib/arcade's
    o2spr_t at[24];                     // the frame's (O2EM_SPRITES_MAX)
    arc_sprite_t out[ARC_SPR_MAX];      // as the console's, the front first
    int nout;
    uint8_t hold[O2SPR_THINGS];         // frames each stays in the picture yet
    uint8_t keep[O2SPR_THINGS];         // looks a character stays a sprite yet
    uint8_t line[ARC_H];                // the console's sprites on each line
    const uint8_t (*pic)[ARC_W / 2];    // the last frame's picture
    uint8_t look;                       // which characters are looked at this frame
    uint32_t into_picture;              // for tests: drawn there for want of room
} o2spr_mem_t;

// its room, zeroed or not, its own from now on; and the picture's lines
void o2spr_init(o2spr_mem_t *mem, const scalen_map_t *rows);
void o2spr_on(bool on);                 // off: all of them into the picture
bool o2spr_is_on(void);
// at the end of a frame of O2EM's, before its picture is used: chooses, and
// draws the ones the console can't show into the picture
void o2spr_frame(void);
// after it, with the picture made (256 colours a line, two to a byte, the
// left one low): which characters lose colours in it
void o2spr_look(const uint8_t (*pic)[ARC_W / 2]);
// the last frame's to the screen, but for lines y0 to y1 - 1 (the on-screen
// keyboard's; none: 0, 0)
void o2spr_draw(arc_screen_t *s, int y0, int y1);
