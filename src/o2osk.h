// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Parrot Cart
//
// o2osk.h -- the Odyssey 2's keyboard on the screen, for its keys that
// the ColecoVision's keypad doesn't have. Five lines of keys over the
// bottom of the picture: the stick moves, a fire button presses (the key
// is held as long as the button is), and the controls the plugin adds:
// RESET, the joysticks' setting, the console's sprites on or off, and DONE.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define OSK_H   40                      // its lines, at the screen's bottom
#define OSK_Y   (192 - OSK_H)

typedef enum { OSK_NONE, OSK_RESET, OSK_STICKS, OSK_SPRITES, OSK_DONE } osk_action_t;

void osk_open(void);
void osk_close(void);
bool osk_is_open(void);
// A list's step while it's open: the stick and fire as cvin has them (CVIN_*
// held), and the keys it holds go into down (bit k of down[k / 8], o2glue.h's
// O2K_*). Returns what was chosen, once, as the fire button goes down.
osk_action_t osk_step(uint8_t held, uint8_t down[6]);
// the joysticks' setting's words, for its key
void osk_sticks_label(const char *s);
// the sprites' setting, for its key
void osk_sprites(bool on);
// its picture: line y (0 to OSK_H - 1), 256 TMS9918 colours, and a number
// that changes when the picture does
void osk_line(int y, uint8_t *out);
uint32_t osk_version(void);
