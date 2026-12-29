// SPDX-License-Identifier: MIT
// test/bench.c -- the plugin's work for each list, for the kit's
// tools/armcount (how long it takes on the cart's M33; docs/testing.md,
// "Fast enough on the cart"). It runs a game as main.c does, without the
// console, the card or USB: the machine for a list's time, the picture when
// a frame is new, the sound, the list. A script of keys and moves plays it.
//
// The BIOS and the game come from a file of your own (never in the repo):
// its size as 4 bytes (little end first), the 1K BIOS, then the game.
//
//   test/bench.sh BIOS GAME [armcount.py options]      (makes the file, builds, runs)
#include <stdint.h>
#include <string.h>

#include "arcade/arcdac.h"
#include "arcade/arclist.h"
#include "arcade/arcrun.h"
#include "arcade/arcscreen.h"
#include "benchclock.h"

#include "o2glue.h"
#include "o2pic.h"
#include "o2snd.h"
#include "o2voice.h"

#define LEAD 40                         // as main.c

// The Voice's ROMs are in the PSRAM, as on the cart (test/bench.sh, VOICE)
#define PSRAM ((uint8_t *)0x11000000)
uint8_t bench_voice;                    // 1: they're there

uint8_t bench_data[4 + 1024 + O2_ROM_MAX];

static arc_screen_t screen;
static arc_dac_t dac;
static arc_run_t run;
static uint8_t list[0x4000];
static uint8_t pic[O2PIC_MEM];
static o2spr_mem_t spr;
static uint32_t lists, pictures;

void o2_frame(const uint8_t *pens) {
    arc_run_vblank(&run, o2_now());
    o2pic_keep(pens);
}

// the script: 1 to start (most games' first question), then the stick
// round and round with fire now and then
static void controls(void) {
    uint8_t keys[6] = {0};
    if (lists >= 120 && lists < 130) keys[O2K_1 >> 3] |= 1u << (O2K_1 & 7);
    if (lists >= 300 && lists < 306) keys[O2K_ENTER >> 3] |= 1u << (O2K_ENTER & 7);
    static const uint8_t moves[] = {O2_LEFT, O2_UP, O2_RIGHT, O2_DOWN, O2_LEFT | O2_UP, O2_RIGHT | O2_DOWN};
    uint8_t s = lists >= 200 ? moves[(lists / 45) % sizeof moves] : 0;
    if (lists % 37 < 6) s |= O2_FIRE;
    o2_sticks(s, s);
    o2_keys(keys);
}

static void bench_list(void) {
    controls();
    o2_run_to(arc_run_next(&run));
    if (arc_run_picture(&run, screen.dirty || spr.tables.pending) >= 0) {
        o2pic_draw(&screen);
        pictures++;
    }
    int16_t s[ARC_PCM_N];
    o2snd_render(run.target - LEAD, s, ARC_PCM_N);
    o2voice_mix(run.target - LEAD, s, ARC_PCM_N);
    arc_screen_pcm_list(&screen, list, arc_dac_samples(&dac, s, ARC_PCM_N));
    lists++;
}

#ifdef BENCH_HOST
#include <stdio.h>
#include <stdlib.h>
void bench_mark(void) {
    static uint32_t limit, t0;
    if (!limit) {
        const char *n = getenv("BENCH_LISTS");
        limit = n && atoi(n) > 0 ? (uint32_t)atoi(n) : 600;
        t0 = bench_us();
    }
    if (lists >= limit) {
        printf("%u lists, %u pictures, in %u ms on this computer\n", (unsigned)lists, (unsigned)pictures,
               (unsigned)((bench_us() - t0) / 1000));
        exit(0);
    }
}
#else
void __attribute__((noinline)) bench_mark(void) { __asm volatile("" ::: "memory"); }
#endif

int main(void) {
    uint32_t size;
    memcpy(&size, bench_data, 4);
    if (size > O2_ROM_MAX) size = O2_ROM_MAX;
    static uint8_t cart[O2_ROM_MAX];
    memcpy(cart, bench_data + 4 + 1024, size);
    arc_screen_init(&screen);
    arc_dac_init(&dac);
    if (o2_start(bench_data + 4, cart, size) != O2_OK)
        for (;;) bench_mark();
    if (bench_voice) o2_voice(PSRAM);
    o2pic_init(pic, &spr);
    arc_screen_sprites(&screen, &spr.tables);
    arc_run_start(&run, o2_now(), ARC_CYCLES_Q16(o2_hz()), LEAD, 4);
    o2snd_init(o2_now(), o2_line_q4());
    for (;;) {
        bench_list();
        bench_mark();
    }
}

#ifndef BENCH_HOST
extern uint32_t __stack_top;
void __attribute__((naked, noreturn)) _start(void) {
    __asm volatile("ldr sp, =__stack_top\n bl main\n b .");
}
void *_sbrk(int n) { (void)n; return (void *)-1; }
#endif
