// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Parrot Cart
//
// o2glue.h -- the Odyssey 2 as the plugin sees it: O2EM's core
// (vendor/o2em) started with a BIOS and a cartridge, run to a cycle, and
// given its joysticks and keys. o2glue.c is the core's platform side
// (o2em_cart.h): its picture comes out through o2_frame(), its sound
// registers through o2snd.h.
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define O2_CPU_HZ   357955u     // the 8048's machine cycles a second: 5.369318 MHz / 15 (o2_hz())
#define O2_W        320         // O2EM's picture, in its pens (0-15)
#define O2_H        240
#define O2_ROM_MAX  16384       // the biggest cartridge the plugin takes (8 banks of 2K)

// the BIOSes the core knows (bios.c's CRCs): the Odyssey 2 / Videopac
// G7000's, and the French C52's
#define O2_BIOS_O2  0x8016A315u
#define O2_BIOS_C52 0xA318E8D6u

typedef enum { O2_OK, O2_BAD_SIZE, O2_IS_BIOS } o2_load_t;

// Start the machine: a 1K BIOS and a cartridge of size bytes (the core
// copies it into its banks, so cart can go back to its owner). The core's
// settings are pico-pacPlus's.
o2_load_t o2_start(const uint8_t *bios, const uint8_t *cart, uint32_t size);
// The Voice plugged in under the cartridge, with its ROMs (o2voice.h), right
// after o2_start. False: the cartridge can't have it, and plays without
bool o2_voice(const uint8_t *rom);
#define O2_CRC_VOICE_ROM 0x1B9F2F16u    // the game with a speech ROM of its own (MAME's sidspell)
// the cartridge's CRC-32, as the core knows it
uint32_t o2_crc(void);
// RESET on the console's keyboard
void o2_reset(void);
// Run to the CPU's cycle t (from the start)
void o2_run_to(uint64_t t);
uint64_t o2_now(void);
// How fast to run the game started: the CPU's cycles a second. O2EM runs a
// game at its frame rate (60 a second, 50 for a European one), each frame
// a set number of cycles (5,964, more for a few games it knows by CRC:
// Pick Axe Pete has 12,000), so this is those multiplied, as O2EM has it:
// 357,840 for most games, close to O2_CPU_HZ.
uint32_t o2_hz(void);
// A TV line for the sound (o2snd_init), in quarter cycles: the frame's
// cycles over its 262 lines (312 at 50 a second)
int o2_line_q4(void);

// The plugin's: a frame is done, O2_W x O2_H pens (called from inside o2_run_to)
void o2_frame(const uint8_t *pens);

// ---- the controls ----------------------------------------------------------------------
// The joysticks as MAME numbers them: 0 the left one, 1 the right. Bits:
#define O2_UP    0x01
#define O2_RIGHT 0x02
#define O2_DOWN  0x04
#define O2_LEFT  0x08
#define O2_FIRE  0x10
// (the machine reads them at its next VBLANK, as pico-pacPlus polls its pads there)
void o2_sticks(uint8_t left, uint8_t right);

// The keyboard's keys, by where they are in its matrix: row * 8 + bit
// (MAME's KEY.0 to KEY.5). -1 for none.
enum {
    O2K_0 = 0, O2K_1, O2K_2, O2K_3, O2K_4, O2K_5, O2K_6, O2K_7,
    O2K_8 = 8, O2K_9, O2K_SPACE = 12, O2K_QUESTION, O2K_L, O2K_P,
    O2K_PLUS = 16, O2K_W, O2K_E, O2K_R, O2K_T, O2K_U, O2K_I, O2K_O,
    O2K_Q = 24, O2K_S, O2K_D, O2K_F, O2K_G, O2K_H, O2K_J, O2K_K,
    O2K_A = 32, O2K_Z, O2K_X, O2K_C, O2K_V, O2K_B, O2K_M, O2K_PERIOD,
    O2K_MINUS = 40, O2K_TIMES, O2K_DIVIDE, O2K_EQUALS, O2K_Y, O2K_N, O2K_CLEAR, O2K_ENTER,
    O2K_COUNT = 48
};
// the keys held: a bit each (bit k of down[k / 8])
void o2_keys(const uint8_t down[6]);
// the key for a character ('A'-'Z', '0'-'9', ' ', '?', '.', '+', '-', '*'
// for times, '/' for divide, '=', '\b' Clear, '\r' Enter), or -1
int o2_key_of(char c);
// a key's name, for the on-screen keyboard
const char *o2_key_name(int k);
