// license:BSD-3-Clause
// copyright-holders:Fabio Priuli
// Copyright (c) 2026 Parrot Cart (this C version)
// (the license's text: src/LICENSE-o2voice)
//
// o2voice.c -- The Voice (o2voice.h), after MAME 0.288's
// src/devices/bus/odyssey2/voice.cpp. MAME brings the SP0256's samples up
// to the CPU's time before each access: at time t, every sample whose
// index is at most t x rate. So does update() here, and the samples wait
// in a ring until the list that plays them.
#include "o2voice.h"

#include <string.h>

#include "sp0256/sp0256.h"

#define RING 512                        // (a power of 2: three lists' worth)
// MAME's chip with nothing to say looks for a word every 63 samples, 7 ms.
// Turtles wants to see one taken 1.4 ms after it asks, twice, or it decides
// there's no Voice: in MAME it finds it one start in two. The game counts on
// a chip that takes a word soon, so here it looks after IDLE samples, 0.4 ms.
// That's long enough to be seen busy, which the game looks for as well.
#define IDLE 4
// How loud. MAME's mix has the speech 8.8 times as loud next to the game's
// sounds as the two chips' samples here (its 1.00 and 0.25, and o2snd.c's
// level, which is a cartridge's). The console's DAC has no room for that, so
// the speech gets half of it, and while it talks the game's sounds are at half.
#define GAIN 1126                       // 4.4 << 8
#define HALF 128                        // of 256
#define STEP 2                          // a sample: 11 ms from full to half
#define HOLD 10                         // lists it stays there after the last sound: between words

static struct {
    bool on;
    bool reset;                         // MAME's m_reset: the last write held the chip in reset
    bool heard;                         // the game has read T0, so it means to talk
    bool last;                          // the last samples asked for had speech
    uint32_t hz;
    int gain, idle;
    int duck, hold;                     // the game's sounds' level now, of 256, and lists until they come back
    uint64_t t;                         // the cycle the samples are made up to
    uint32_t due;                       // the rest: a sample is due each time it reaches hz
    uint32_t made, sound;               // samples made; and the one after the last that wasn't 0
    uint64_t mix_t;                     // the cycle o2voice_mix has played to
    uint64_t pos;                       // its place in the samples, << 16
    uint64_t rest;                      // and that division's rest
    sp0256_t chip;
    int16_t ring[RING];
} v;

void o2voice_gain(int gain) { v.gain = gain; }
void o2voice_as_mame(void) { v.idle = 1 << 16; }
bool o2voice_on(void) { return v.on; }
bool o2voice_talking(void) { return v.last; }

void o2voice_start(const uint8_t *rom, uint64_t t, uint32_t hz) {
    const int gain = v.gain ? v.gain : GAIN, idle = v.idle ? v.idle : IDLE;
    memset(&v, 0, sizeof v);
    v.gain = gain;
    v.idle = idle;
    v.duck = 256;
    v.hz = hz ? hz : 1;
    v.t = v.mix_t = t;
    v.due = v.hz;                       // (sample 0 is at time 0)
    v.on = rom != NULL;
    if (rom) sp0256_init_rom(&v.chip, rom, O2VOICE_AT, O2VOICE_SIZE);
}

// the samples up to cycle t (sound_stream_update)
static void update(uint64_t t) {
    if (t <= v.t && v.due < v.hz) return;
    uint32_t cycles = t > v.t ? (uint32_t)(t - v.t) : 0;
    v.t += cycles;
    while (cycles || v.due >= v.hz) {
        const uint32_t c = cycles > 0x10000 ? 0x10000 : cycles;     // (a list is some 6,000)
        cycles -= c;
        v.due += c * O2VOICE_RATE;
        uint32_t n = v.due / v.hz;
        v.due -= n * v.hz;
        while (n) {
            const uint32_t at = v.made % RING, k = n < RING - at ? n : RING - at;
            int16_t *to = v.ring + at;
            sp0256_render(&v.chip, to, (int)k);
#ifdef O2VOICE_LOG
            o2voice_samples(to, (int)k);
#endif
            v.made += k;
            n -= k;
            for (uint32_t i = k; i-- > 0;)
                if (to[i]) {
                    v.sound = v.made - k + i + 1;
                    break;
                }
        }
    }
}

// o2_voice_device::io_write
void o2voice_write(uint64_t t, uint8_t adr, uint8_t data) {
    if (!v.on || !(adr & 0x80)) return;
    update(t);
#ifdef O2VOICE_LOG
    o2voice_log('w', t, adr, data);
#endif
    const bool reset = !(data & 0x20);  // D5: the chip's reset, through a 7474
    if (reset) sp0256_reset(&v.chip);
    else if (!v.reset) {
        sp0256_ald(&v.chip, adr & 0x7F);        // A0-A6: the chip's A1-A7
        if (v.chip.halted && v.chip.filt.cnt > v.idle) v.chip.filt.cnt = v.idle;
    }
    v.reset = reset;
}

// o2_voice_device::t0_read
int o2voice_t0(uint64_t t) {
    if (!v.on) return 0;
    v.heard = true;
    update(t);
    const int busy = !sp0256_lrq(&v.chip);
#ifdef O2VOICE_LOG
    o2voice_log('r', t, 0, busy);
#endif
    return busy;
}

// Nothing is added before the game's first look at T0. All the games that
// talk look at it before their first word is out. Some others write to the
// cartridge for other reasons, which The Voice takes for words: they'd
// babble (in MAME they do).
//
// Each of the n samples gets the speech's mean over its time (1.57 of the
// chip's samples in a list's 5,913 a second)
void o2voice_mix(uint64_t t, int16_t *s, int n) {
    if (!v.on || n <= 0) return;
    update(t);
    const uint64_t num = (t > v.mix_t ? t - v.mix_t : 0) * ((uint64_t)O2VOICE_RATE << 16) + v.rest;
    const uint64_t from = v.pos, span = num / v.hz;
    v.rest = num % v.hz;
    v.mix_t = t > v.mix_t ? t : v.mix_t;
    v.pos = from + span;
    const uint32_t first = (uint32_t)(from >> 16);
    v.last = v.heard && (int32_t)(v.sound - first) > 0;
    if (v.last) v.hold = HOLD;
    else if (v.hold) v.hold--;
    if ((!v.last && !v.hold && v.duck == 256) || span < (uint64_t)n) return;   // (the game's samples stay as they are)
    const int target = v.hold ? HALF : 256;
    const uint32_t step = (uint32_t)(span / (uint32_t)n);
    uint32_t i = first, a = (uint32_t)from & 0xFFFF;    // sample i, and how far into it
    for (int k = 0; k < n; k++) {
        int32_t sum = 0;                // (sixteenths of sample x 1 << 16, to fit)
        if (v.last)
            for (uint32_t left = step; left;) {
                const uint32_t w = left < 0x10000 - a ? left : 0x10000 - a;
                sum += (v.ring[i % RING] * (int32_t)(w >> 2)) >> 2;
                a += w;
                left -= w;
                if (a == 0x10000) {
                    a = 0;
                    i++;
                }
            }
        if (v.duck != target) v.duck += v.duck < target ? STEP : -STEP;
        const int32_t mean = sum / (int32_t)(step >> 4);
        const int32_t y = (s[k] * v.duck + mean * v.gain) >> 8;
        s[k] = (int16_t)(y > 32767 ? 32767 : y < -32768 ? -32768 : y);
    }
}
