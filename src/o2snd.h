// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) Wilbert Pol, hap and the MAME team (MAME's i8244.cpp)
// Copyright (c) 2026 Parrot Cart (this C version)
// (the license's text: src/LICENSE-o2snd)
//
// o2snd.h -- the Intel 8244's sound, as samples for the console's DAC.
//
// The 8244 shifts a 24-bit register out one bit at a time, at the TV
// line rate divided by 4 or 16, and loops it (with a noise tap when
// asked). The bit, its enable and a 4-bit volume make the sound. The
// model is MAME's (src/devices/video/i8244.cpp, BSD-3-Clause, by Wilbert
// Pol and hap), driven by the CPU's writes to the registers at the cycle
// they were made: each sample is the sound's average over its time, with
// the DC taken out as a TV's input does.
#pragma once
#include <stdint.h>

// start, at the CPU's cycle t, with a TV line line_q quarter cycles long
// (o2_line_q4(): 91 for most games)
void o2snd_init(uint64_t t, int line_q);
// a write to register reg ($A7-$AA) at cycle t (in the order they come)
void o2snd_write(uint64_t t, int reg, int value);
// n samples for the time from the last call (or the start) to cycle t
void o2snd_render(uint64_t t, int16_t *out, int n);
// loudness: a full-volume bit, in the samples' units (o2snd.c has the default)
void o2snd_gain(int full);
