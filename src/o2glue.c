// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Parrot Cart
//
// o2glue.c -- O2EM's platform side on the cart (o2em_cart.h), and the
// machine as o2glue.h gives it to the plugin. The start follows
// pico-pacPlus's order: the settings, the BIOS, the cartridge, the
// keyboard, the sound, the display, the CPU, the system.
#include "o2glue.h"

#include <stdio.h>
#include <string.h>

#include "audio.h"
#include "cpu.h"
#include "crc32.h"
#include "keyboard.h"
#include "o2em2.h"
#include "o2em_cart.h"
#include "roms.h"
#include "types.h"
#include "vdc.h"
#include "vmachine.h"
#include "vpp.h"

#include "o2snd.h"
#include "o2voice.h"

// ---- what the core expects of its platform ----------------------------------------------
struct Joystick joy[2];
unsigned char key[KEY_MAX];
char allegro_error[1];
int key_shifts;
int num_joysticks = 2;
void *font;
BITMAP *screen;
uint64_t o2em_clock, o2em_stop;

char *strlwr(char *s) {
    for (char *p = s; *p; p++)
        if (*p >= 'A' && *p <= 'Z') *p = (char)(*p + 32);
    return s;
}
char *strupr(char *s) {
    for (char *p = s; *p; p++)
        if (*p >= 'a' && *p <= 'z') *p = (char)(*p - 32);
    return s;
}
void o2em_clean_quit(int exitcode) { (void)exitcode; }

int o2em_rand(void) {
    static uint32_t x = 0x2545F491u;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    return (int)(x & 0x7FFFFFFF);
}

void o2em_render_frame(Byte *vs, Byte *colbuf, int width, int height, const unsigned short *lut, int vpp) {
    (void)colbuf; (void)width; (void)height; (void)lut; (void)vpp;
    o2_frame(vs);
}
// the core's own sound (a frame's worth, 8 bits, at 44.1 kHz) isn't played:
// o2snd.c makes it from the registers instead
void o2em_sound_output(unsigned char *buffer, int len) { (void)buffer; (void)len; }
void o2em_sound_write(int reg, int value) { o2snd_write(o2em_clock, reg, value); }

void o2em_voice_write(int adr, int data) { o2voice_write(o2em_clock, (uint8_t)adr, (uint8_t)data); }
int o2em_voice_t0(void) { return o2voice_t0(o2em_clock); }

// ---- the controls -------------------------------------------------------------------------
static uint8_t stick[2];               // O2EM's joy[0] and joy[1]: the right joystick and the left
static uint8_t keys_down[6];

// in_bus() reads joy[0] when P2 selects 1 (MAME's right joystick, JOY.1)
// and joy[1] otherwise (MAME's left, JOY.0)
void o2_sticks(uint8_t left, uint8_t right) {
    stick[0] = right;
    stick[1] = left;
}

// the matrix as vmachine.c's key_map_G7400 has it (MAME's KEY.0 to KEY.5)
static const uint8_t matrix[O2K_COUNT] = {
    KEY_0, KEY_1, KEY_2, KEY_3, KEY_4, KEY_5, KEY_6, KEY_7,
    KEY_8, KEY_9, 0, 0, KEY_SPACE, KEY_SLASH, KEY_L, KEY_P,
    KEY_PLUS_PAD, KEY_W, KEY_E, KEY_R, KEY_T, KEY_U, KEY_I, KEY_O,
    KEY_Q, KEY_S, KEY_D, KEY_F, KEY_G, KEY_H, KEY_J, KEY_K,
    KEY_A, KEY_Z, KEY_X, KEY_C, KEY_V, KEY_B, KEY_M, KEY_STOP,
    KEY_MINUS, KEY_ASTERISK, KEY_SLASH_PAD, KEY_EQUALS, KEY_Y, KEY_N, KEY_DEL, KEY_ENTER,
};
static const char *const names[O2K_COUNT] = {
    "0", "1", "2", "3", "4", "5", "6", "7",
    "8", "9", "", "", "SPACE", "?", "L", "P",
    "+", "W", "E", "R", "T", "U", "I", "O",
    "Q", "S", "D", "F", "G", "H", "J", "K",
    "A", "Z", "X", "C", "V", "B", "M", ".",
    "-", "*", "/", "=", "Y", "N", "CLEAR", "ENTER",
};

void o2_keys(const uint8_t down[6]) { memcpy(keys_down, down, sizeof keys_down); }

// Called by the core at each VBLANK (keyboard.c's handle_key()), as
// pico-pacPlus polls its controllers there: the controls the plugin set
// since reach the machine now, a frame at a time.
void o2em_poll_input(void) {
    for (int i = 0; i < 2; i++) {
        const uint8_t s = stick[i];
        joy[i].stick[0].axis[1].d1 = (s & O2_UP) != 0;
        joy[i].stick[0].axis[0].d2 = (s & O2_RIGHT) != 0;
        joy[i].stick[0].axis[1].d2 = (s & O2_DOWN) != 0;
        joy[i].stick[0].axis[0].d1 = (s & O2_LEFT) != 0;
        joy[i].button[0].b = (s & O2_FIRE) != 0;
    }
    for (int k = 0; k < O2K_COUNT; k++)
        if (k != 10 && k != 11) key[matrix[k]] = (keys_down[k >> 3] >> (k & 7)) & 1;
}

int o2_key_of(char c) {
    if (c >= 'a' && c <= 'z') c = (char)(c - 32);
    if (c >= '0' && c <= '9') return c <= '7' ? c - '0' : O2K_8 + (c - '8');
    for (int k = 12; k < O2K_COUNT; k++)
        if (names[k][1] == 0 && names[k][0] == c) return k;
    switch (c) {
    case ' ': return O2K_SPACE;
    case '\b': return O2K_CLEAR;
    case '\r': case '\n': return O2K_ENTER;
    default: return -1;
    }
}

const char *o2_key_name(int k) { return k >= 0 && k < O2K_COUNT ? names[k] : ""; }

// ---- the machine ------------------------------------------------------------------------
static Byte roms[8][4096];

o2_load_t o2_start(const uint8_t *bios, const uint8_t *cart, uint32_t size) {
    const uint32_t crc = crc32_buf(cart, (long)size);
    if (size == 1024 && (crc == O2_BIOS_O2 || crc == O2_BIOS_C52)) return O2_IS_BIOS;
    // 2K a bank, or 3K a bank (12K); MegaCarts (32K and up) aren't taken
    if (size == 0 || size > O2_ROM_MAX || size % 1024 || (size % 2048 && size % 3072)) return O2_BAD_SIZE;

    // pico-pacPlus's settings (its main.cpp), with the core's own sound
    // filter off: its sound isn't played
    memset(&app_data, 0, sizeof app_data);
    app_data.bank = 1;
    app_data.limit = 1;
    app_data.sound_en = 1;              // (the sound interrupt comes from the core's sound)
    app_data.speed = 100;
    app_data.wsize = 2;
    app_data.filter = 0;
    app_data.svolume = 100;
    app_data.vvolume = 100;
    app_data.need_bios = 1;
    app_data.stick[0] = 1;
    app_data.stick[1] = 1;
    app_data.sticknumber[0] = 0;
    app_data.sticknumber[1] = 1;

    rom_table = roms;
    memset(roms, 0, sizeof roms);
    memcpy(rom_table[0], bios, 1024);
    for (int i = 1; i < 8; i++) memcpy(rom_table[i], rom_table[0], 1024);     // as load_bios() does
    const uint32_t bcrc = crc32_buf(rom_table[0], 1024);
    app_data.vpp = 0;
    app_data.bios = bcrc == O2_BIOS_C52 ? ROM_C52 : ROM_O2;
    if (load_cart_from_memory(cart, (long)size, &app_data) != O2EM_SUCCESS) return O2_BAD_SIZE;
    o2em_init_keyboard();
    o2em_init_audio();
    init_display();
    init_cpu();
    init_system();
    o2em_clock = 0;
    o2em_stop = 0;
    o2snd_init(0, o2_line_q4());
    o2voice_start(NULL, 0, o2_hz());
    return O2_OK;
}

// A 16K cart (its banks are picked by the same writes that talk) and one
// with a data ROM on the bus don't work through The Voice, in MAME either
bool o2_voice(const uint8_t *rom) {
    const bool ok = app_data.bank != 4 && !app_data.exrom;
    o2voice_start(ok ? rom : NULL, o2em_clock, o2_hz());
    return o2voice_on();
}

uint32_t o2_crc(void) { return (uint32_t)app_data.crc; }

void o2_reset(void) {
    // as the core's own RESET key does (keyboard.c)
    init_cpu();
    init_roms();
    init_vpp();
    clearscr();
}

void o2_run_to(uint64_t t) {
    o2em_stop = t;
    while (o2em_clock < t) cpu_exec();
}

uint64_t o2_now(void) { return o2em_clock; }
uint32_t o2_hz(void) { return (uint32_t)evblclk * (uint32_t)o2em_fps(); }
int o2_line_q4(void) {
    const int lines = o2em_fps() == 50 ? 312 : 262;
    return (4 * evblclk + lines / 2) / lines;
}
