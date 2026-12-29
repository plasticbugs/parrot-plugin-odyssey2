// license:BSD-3-Clause
// copyright-holders:Fabio Priuli
// Copyright (c) 2026 Parrot Cart (this C version)
// (the license's text: src/LICENSE-o2voice)
//
// o2voice.h -- The Voice, the Odyssey 2's speech synthesizer, as MAME
// 0.288 has it (src/devices/bus/odyssey2/voice.cpp): an SP0256 (lib/sp0256)
// between the console and the game's cartridge. A write to the cartridge's
// upper addresses says a word, or stops it, and the CPU's T0 input says
// whether the chip is busy with the last one asked for.
//
// Its speech ROMs are the user's, put together in the chip's 64K as MAME
// has them:
//   $1000   2K   sp0256b-019.bin, inside the chip
//   $4000  16K   spr128-003.bin, inside The Voice
//   $8000  16K   spr128-004.bin, inside one game's cartridge
//   and 0 everywhere else
#pragma once
#include <stdbool.h>
#include <stdint.h>

#define O2VOICE_RATE   9285             // samples a second: 3.12 MHz / 336, as MAME rounds it
#define O2VOICE_AT     0x1000u          // the ROMs' first byte in the chip's 64K
#define O2VOICE_SIZE   0xB000u          // from there to the last one's end

// Power it on at the CPU's cycle t, with hz of them a second (o2_hz()).
// rom: O2VOICE_SIZE bytes, from O2VOICE_AT on, read as it talks. NULL: there's
// no Voice, T0 reads 0 and o2voice_mix adds nothing.
void o2voice_start(const uint8_t *rom, uint64_t t, uint32_t hz);
bool o2voice_on(void);
// The CPU's write of data to address adr of the cartridge ($80-$FF, with
// P14 and P16 low), at cycle t
void o2voice_write(uint64_t t, uint8_t adr, uint8_t data);
// T0 at cycle t: 1 while the chip can't take another word
int o2voice_t0(uint64_t t);
// Adds the speech to n samples of the game's sounds (at half their level
// while it talks, o2voice.c, "How loud"), for the time from the last call (or the
// start) to cycle t, which is no later than the CPU's. A game that never
// reads T0 is one that doesn't talk, and nothing is added
void o2voice_mix(uint64_t t, int16_t *s, int n);
// did the last samples have speech?
bool o2voice_talking(void);
// loudness: the speech's samples times gain / 256
void o2voice_gain(int gain);
// for tests: an idle chip as slow to take a word as MAME's (o2voice.c, IDLE)
void o2voice_as_mame(void);

#ifdef O2VOICE_LOG                      // (tests on a computer: every write, T0 and sample)
extern void o2voice_log(char what, uint64_t t, int adr, int data);
extern void o2voice_samples(const int16_t *s, int n);
#endif
