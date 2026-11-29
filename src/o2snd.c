// SPDX-License-Identifier: BSD-3-Clause
// Copyright (c) Wilbert Pol, hap and the MAME team (MAME's i8244.cpp)
// Copyright (c) 2026 Parrot Cart (this C version)
// (the license's text: src/LICENSE-o2snd)
//
// o2snd.c -- the 8244's sound (o2snd.h). The shift register's rules are
// MAME's i8244_device::sound_update() (BSD-3-Clause, Wilbert Pol and hap):
// a prescaler counts TV lines, every 4th or 16th line (bit 5 of the
// control register) a shift is due, and it is made at the next line
// unless the CPU wrote the register since; the bit shifted out is the
// sound, and it loops into bit 23, with bit 5 XORed in and fed to bit 15
// for noise (bit 4). MAME's 16-step duty cycle for the volume averages to
// volume / 16 of the bit, which is what a sample here takes.
#include "o2snd.h"

#include <stdbool.h>
#include <string.h>

// Time is in quarter cycles of the CPU, so a TV line is close to a whole
// number: 227.5 of the 8244's 3.58 MHz clocks, 10 to a CPU cycle, is 22.75
// cycles (o2snd_init has it)

typedef struct {
    uint64_t tq;                        // when
    uint8_t reg, value;
} ev_t;
#define EVS 256                         // writes waiting (a list has a few dozen at most)

static struct {
    uint64_t tq;                        // where the model is
    uint64_t next_line;                 // the next line's start (hblank)
    uint32_t shift;                     // the 24 bits ($A7 the top byte, $A9 the bottom)
    uint8_t ctrl;                       // $AA: bit 7 on, 5 fast, 4 noise, 0-3 volume
    uint8_t prescaler;
    bool pending, written;
    uint8_t out;                        // the last bit shifted out
    ev_t ev[EVS];
    unsigned head, tail;
    int full;                           // a full-volume bit's size in samples
    int line_q;                         // a TV line, in quarter cycles
    int32_t prev_in, prev_out;          // the DC filter
} s;

void o2snd_gain(int full) { s.full = full; }

void o2snd_init(uint64_t t, int line_q) {
    const int full = s.full ? s.full : 36000;   // (tools/loudness.sh: near a cartridge)
    memset(&s, 0, sizeof s);
    s.full = full;
    s.line_q = line_q > 0 ? line_q : 91;
    s.tq = t * 4;
    s.next_line = s.tq + (uint64_t)s.line_q;
}

static void apply(const ev_t *e) {
    switch (e->reg) {
    case 0xA7: s.shift = (s.shift & 0x00FFFF) | (uint32_t)e->value << 16; s.written = true; break;
    case 0xA8: s.shift = (s.shift & 0xFF00FF) | (uint32_t)e->value << 8; s.written = true; break;
    case 0xA9: s.shift = (s.shift & 0xFFFF00) | e->value; s.written = true; break;
    case 0xAA: s.ctrl = e->value; break;
    }
}

void o2snd_write(uint64_t t, int reg, int value) {
    if (s.head - s.tail == EVS) apply(&s.ev[s.tail++ % EVS]);     // (never, but never lose the last state)
    s.ev[s.head++ % EVS] = (ev_t){t * 4, (uint8_t)reg, (uint8_t)value};
}

// the start of a line (MAME's hblank): the shift register's clock
static void line(void) {
    s.prescaler++;
    const uint8_t mask = (s.ctrl & 0x20) ? 3 : 0xF;
    if ((s.prescaler & mask) == 0) s.pending = true;
    if (s.pending && !s.written) {
        s.pending = false;
        uint32_t v = s.shift;
        s.out = v & 1;
        int fb = s.out;
        v >>= 1;
        if (s.ctrl & 0x10) {                    // noise: bits 0 and 5, into bit 15
            fb ^= (v >> 4) & 1;
            v = (v & ~0x8000u) | (uint32_t)fb << 15;
        }
        v |= (uint32_t)fb << 23;                // it loops
        s.shift = v & 0xFFFFFF;
    } else if (s.written) {
        s.written = false;
    }
}

// the level now, in 16ths of a full-volume bit
static inline int level(void) { return (s.out && (s.ctrl & 0x80)) ? (s.ctrl & 0x0F) : 0; }

void o2snd_render(uint64_t t, int16_t *out, int n) {
    const uint64_t t0 = s.tq, t1 = t * 4 > t0 ? t * 4 : t0;
    for (int k = 0; k < n; k++) {
        const uint64_t end = t0 + (t1 - t0) * (uint64_t)(k + 1) / (uint64_t)n;
        // the level's integral over the sample's time
        uint64_t sum = 0;
        const uint64_t span = end - s.tq;
        while (s.tq < end) {
            uint64_t next = end;
            if (s.next_line < next) next = s.next_line;
            const bool ev = s.tail != s.head && s.ev[s.tail % EVS].tq < next;
            if (ev) next = s.ev[s.tail % EVS].tq > s.tq ? s.ev[s.tail % EVS].tq : s.tq;
            sum += (uint64_t)level() * (next - s.tq);
            s.tq = next;
            if (ev) apply(&s.ev[s.tail++ % EVS]);
            else if (s.tq == s.next_line) {
                line();
                s.next_line += (uint64_t)s.line_q;
            }
        }
        // the average, then the DC out (a first-order high pass near 20 Hz)
        const int32_t in = span ? (int32_t)((int64_t)sum * s.full / (int64_t)(16 * span)) : s.prev_in;
        const int32_t y = in - s.prev_in + (int32_t)((int64_t)s.prev_out * 251 / 256);
        s.prev_in = in;
        s.prev_out = y;
        out[k] = (int16_t)(y > 32767 ? 32767 : y < -32768 ? -32768 : y);
    }
}
