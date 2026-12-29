// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Parrot Cart
//
// Odyssey 2: Magnavox Odyssey 2 and Philips Videopac games on the
// ColecoVision. The machine is O2EM's core (vendor/o2em, pico-pacPlus's
// port of O2EM 2), run on core 0 a list's time at a time; its picture
// goes to the console as a bitmap (o2pic.c, lib/arcade's screen) and its
// sound as samples through the sound chip (o2snd.c, lib/arcade's DAC), in
// lists that run back to back.
//
// The game is the file the menu opened it with (a .bin). The BIOS,
// o2rom.bin (1K, CRC 8016A315, or the C52's), is found by its size and
// CRC, whatever its name: in /BIOS first, then in /Odyssey2 (or /ODYSSEY2:
// names match in any case), or in /ODYSSEY2.ZIP (MAME's odyssey2.zip). A
// zip in either folder counts too.
//
// With The Voice's ROMs in /BIOS too (MAME's o2_voice.zip, or its files; the
// zip can be in /Odyssey2), the machine has The Voice (o2voice.c). They're 34K, kept in
// the cart's PSRAM: the chip reads a few hundred bytes a second as it talks.
//
//   note "O2 7108E058 60/s 0 late"   the game's CRC, pictures a second,
//                                    lists the console ran again
//                                    ("voice" after it: The Voice is there)
#include <stdio.h>
#include <string.h>

#include "pico/stdlib.h"

#include "arcade/arcdac.h"
#include "arcade/arclist.h"
#include "arcade/arcroms.h"
#include "arcade/arcrun.h"
#include "arcade/arcscreen.h"
#include "cvframes.h"
#include "cvinput.h"
#include "cvpsram.h"
#include "cvsd.h"
#include "cvusb.h"
#include "font8.h"                      // the menu's 8x8 font, ASCII 32-95
#include "gbkernel.h"
#include "handoff.h"

#include "o2glue.h"
#include "o2osk.h"
#include "o2pic.h"
#include "o2snd.h"
#include "o2voice.h"

#define LEAD 40                         // the sound's distance behind the machine, in its cycles
#define HOME "/Odyssey2"                // CMakeLists.txt's HOME

static arc_screen_t screen;
static arc_dac_t dac;
static arc_run_t run;
static arc_late_t late;
// the list being made (CVF_LIST_MAX at most); at the start, the BIOS's and
// the game's room, which is bigger
static uint8_t list[O2_ROM_MAX] __attribute__((aligned(8)));
// (and after the start, past the list's end, the console's sprites')
#define SPRITES ((o2spr_mem_t *)(void *)(list + CVF_LIST_MAX))
_Static_assert(sizeof list >= CVF_LIST_MAX + sizeof(o2spr_mem_t) && CVF_LIST_MAX % 8 == 0, "the list's room and the sprites'");
// the card's file system at the start, the picture after (o2pic.h)
static union {
    fs_t fs;
    uint8_t pic[O2PIC_MEM];
} mem;
#define fs mem.fs
static fs_file_t file;
static uint8_t bios[1024];

// ---- the console ---------------------------------------------------------------------
// between the card's sectors: the console is served all along
static void tick(void) { cvf_task(time_us_32()); }

static void send(size_t n) {
    while (!cvf_publish(list, n)) {
        cvf_task(time_us_32());
        cvusb_task();
    }
    arc_late_published(&late);
    cvf_task(time_us_32());
}

// a message on a black screen, with the controls under it, sent until the
// console goes back to the menu
static void __attribute__((noreturn)) stop(const char *l1, const char *l2, const char *note) {
    const char *text[24] = {0};
    text[4] = "ODYSSEY 2";
    text[7] = l1;
    text[8] = l2;
    text[13] = "STICK AND FIRE  JOYSTICK ";
    text[14] = "KEYPAD 0-9      KEYS 0-9 ";
    text[15] = "KEYPAD #        ENTER    ";
    text[16] = "KEYPAD *        KEYBOARD ";
    text[17] = "CONTROLLER 2    STICK 2  ";
    for (int row = 0; row < 24; row++)
        for (int r = 0; r < 8; r++) {
            uint8_t line[ARC_W];
            memset(line, ARC_BLACK, sizeof line);
            const char *s = text[row];
            if (s) {
                const int n = (int)strlen(s) > 32 ? 32 : (int)strlen(s), col0 = (32 - n) / 2;
                for (int i = 0; i < n; i++) {
                    const int c = s[i] >= 32 && s[i] < 96 ? s[i] : '?';
                    for (int x = 0; x < 8; x++)
                        if (font8[c - 32][r] >> (7 - x) & 1) line[(col0 + i) * 8 + x] = row == 4 ? 11 : row > 12 ? 14 : 15;
                }
            }
            for (int cx = 0; cx < 32; cx++) arc_screen_span(&screen, (unsigned)(row * 256 + cx * 8 + r), line + cx * 8);
        }
    for (unsigned b = 0; b < 24; b++) arc_screen_band(&screen, b);
    arc_screen_done(&screen);
    cvf_note(note);
    uint8_t psg[10];
    const int np = arc_dac_silence(&dac, psg);
    for (;;) send(arc_screen_plain_list(&screen, list, psg, np));
}

// ---- the machine's frames --------------------------------------------------------------
// Each frame as the core finishes it. A game runs at 60 frames a second
// and the console's lists at 59.92, so about every 12 seconds two frames
// end in one list's time: the second is shown, and arc_run still counts the
// list's own (arcrun.h). A European game's 50 leave one list in 6 without
// a new picture.
void o2_frame(const uint8_t *pens) {
    arc_run_vblank(&run, o2_now());
    o2pic_keep(pens);
}

// ---- the controls ------------------------------------------------------------------------
static cvin_t in;
// the joysticks: both from controller 1, or one each (controller 2 or USB
// pad 2 moving sets that, once), the other way round on the screen's
// keyboard
enum { STICKS_BOTH, STICKS_1L, STICKS_1R };
static int sticks = STICKS_BOTH;
static bool sticks_chosen;
static const char *const sticks_label[] = {"STICKS BOTH", "STICKS 1L 2R", "STICKS 1R 2L"};
static bool star_clean, star_was;       // * goes down and up with no fire button: the keyboard
static bool start_clean, start_was;     // the same for USB pad 1's +

// the USB keyboard's keys held, and how long each has to stay down yet
// (a tap shorter than the machine's look at its keys still counts)
static uint8_t kb_down[6], kb_stick;
static uint8_t kb_hold[O2K_COUNT];
static int8_t kb_usage_key[256];

static void keyboard(void) {
    cvkey_t k;
    while (cvusb_key(&k)) {
        uint8_t dir = 0;
        switch (k.usage) {
        case 0x52: dir = O2_UP; break;
        case 0x51: dir = O2_DOWN; break;
        case 0x50: dir = O2_LEFT; break;
        case 0x4F: dir = O2_RIGHT; break;
        }
        if (dir) {
            kb_stick = k.down ? kb_stick | dir : (uint8_t)(kb_stick & ~dir);
            continue;
        }
        int key;
        if (k.down) {
            key = o2_key_of(k.ascii);
            if (k.usage == 0x2A) key = O2K_CLEAR;               // Backspace
            if (k.usage == 0x58) key = O2K_ENTER;               // the keypad's Enter
            kb_usage_key[k.usage] = (int8_t)key;
            if (key >= 0) {
                kb_down[key >> 3] |= (uint8_t)(1u << (key & 7));
                kb_hold[key] = 3;
            }
        } else {
            key = kb_usage_key[k.usage];
            kb_usage_key[k.usage] = -1;
            if (key >= 0) kb_hold[key] |= 0x80;                 // up, once it has been down long enough
        }
    }
    for (int key = 0; key < O2K_COUNT; key++) {
        if (kb_hold[key] & 0x7F) kb_hold[key]--;
        if (kb_hold[key] == 0x80) {
            kb_hold[key] = 0;
            kb_down[key >> 3] &= (uint8_t)~(1u << (key & 7));
        }
    }
}

static uint8_t pad_dirs(uint32_t d) {
    return (uint8_t)((d & GP_UP ? O2_UP : 0) | (d & GP_DOWN ? O2_DOWN : 0) | (d & GP_LEFT ? O2_LEFT : 0) |
                     (d & GP_RIGHT ? O2_RIGHT : 0));
}

static void controls(void) {
    uint8_t joy, fire, lines;
    cvf_input(&joy, &fire, &lines);
    cvin_frame(&in, joy, fire, lines);
    cvin_update(&in);
    (void)cvin_pressed(&in);
    (void)cvin_key(&in);
    keyboard();

    // player 1: the console's controller 1 and USB pad 1 (cvin has both)
    uint8_t p1 = (uint8_t)((in.held & 15) | (in.held & (CVIN_FIRE_L | CVIN_FIRE_R) ? O2_FIRE : 0) | kb_stick);
    // player 2: controller 2 and USB pad 2
    uint8_t joy2, fire2, lines2;
    cvf_input2(&joy2, &fire2, &lines2);
    uint8_t p2 = (uint8_t)((~joy2 & 15) | ((~fire2 & 3) ? O2_FIRE : 0));
    gamepad_t pad;
    if (cvusb_pad(1, &pad))
        p2 |= (uint8_t)(pad_dirs(cvusb_pad_dirs(&pad)) | (pad.buttons & (GP_SOUTH | GP_EAST | GP_WEST | GP_NORTH) ? O2_FIRE : 0));
    if (p2 && !sticks_chosen) {
        sticks = STICKS_1L;
        sticks_chosen = true;
    }

    uint8_t down[6];
    memcpy(down, kb_down, sizeof down);
    // the keypads' digits are the machine's, and # its Enter
    const int keys[2] = {in.key, cvin_decode_key(lines2)};
    for (int i = 0; i < 2; i++) {
        const int k = keys[i];
        const int o2k = k >= 0 && k <= 9 ? o2_key_of((char)('0' + k)) : k == CVIN_HASH ? O2K_ENTER : -1;
        if (o2k >= 0) down[o2k >> 3] |= (uint8_t)(1u << (o2k & 7));
    }

    // * (or pad 1's top button, which cvin makes *), or pad 1's +: the
    // screen's keyboard, on and off, when let go with no fire button held
    // on the way (the SDK's way back to the menu is both fire buttons and *)
    const bool star = in.key == CVIN_STAR;
    if (star && !star_was) star_clean = true;
    if (star && (in.held & (CVIN_FIRE_L | CVIN_FIRE_R))) star_clean = false;
    bool toggle = !star && star_was && star_clean;
    star_was = star;
    gamepad_t pad1;
    const bool start = cvusb_pad(0, &pad1) && (pad1.buttons & GP_PLUS);
    if (start && !start_was) start_clean = true;
    if (start && (pad1.buttons & GP_MINUS)) start_clean = false;
    toggle |= !start && start_was && start_clean;
    start_was = start;
    if (toggle) {
        if (osk_is_open()) osk_close();
        else osk_open();
    }

    if (osk_is_open()) {
        osk_sticks_label(sticks_label[sticks]);
        switch (osk_step(in.held, down)) {
        case OSK_RESET: o2_reset(); break;
        case OSK_STICKS:
            sticks = (sticks + 1) % 3;
            sticks_chosen = true;
            osk_sticks_label(sticks_label[sticks]);
            break;
        case OSK_SPRITES:               // (to compare, or if a game looks better without)
            o2spr_on(!o2spr_is_on());
            osk_sprites(o2spr_is_on());
            break;
        default: break;
        }
        p1 = 0;                         // the stick is the keyboard's while it's up
    }
    if (osk_is_open()) o2pic_over(osk_line, osk_version(), OSK_Y, ARC_H);
    else o2pic_over_off();

    switch (sticks) {
    case STICKS_BOTH: o2_sticks(p1, p1); break;
    case STICKS_1L: o2_sticks(p1, p2); break;
    default: o2_sticks(p2, p1); break;
    }
    o2_keys(down);
}

// ---- the start ---------------------------------------------------------------------------
// The Voice's ROMs into the PSRAM, laid out as the chip sees them, or NULL.
// The third is one game's, so it isn't missed here.
static const uint8_t *load_voice(void) {
    if (!cvpsram_init()) return NULL;
    uint8_t *const at = CVPSRAM_CACHED;
    memset(at, 0, O2VOICE_SIZE);
    const arc_rom_t roms[] = {{"sp0256b-019.bin", 0x800, 0x4BB43724, at + 0x1000 - O2VOICE_AT},
                              {"spr128-003.bin", 0x4000, 0x509367B5, at + 0x4000 - O2VOICE_AT},
                              {"spr128-004.bin", 0x4000, 0xE79DFB75, at + 0x8000 - O2VOICE_AT}};
    // the zip by its name first, as /BIOS can hold a lot; then any file there
    // (list is too small for one of its ROMs packed and unpacked: the PSRAM isn't)
    uint8_t *const buf = at + 0x10000;
    const uint32_t max = 0x10000;
    uint32_t found = arc_roms_load(&fs, NULL, "/BIOS/o2_voice.zip", roms, 3, buf, max, tick);
    if (found != 7) found |= arc_roms_load(&fs, "/BIOS", HOME "/o2_voice.zip", roms, 3, buf, max, tick);
    return (found & 3) == 3 ? at : NULL;
}

static void start(void) {
    const cvl_t *b = cvf_launch();
    if (!b || !b->path[0]) stop("PICK A GAME IN THE MENU", "(A .BIN FILE)", "Odyssey 2: no game");
    const char *slash = strrchr(b->path, '/');
    const char *name = slash ? slash + 1 : b->path;
    static char note[40];
    const int r = cvsd_open_launched(&fs, b, false, &file);
    if (r != FS_OK) {
        snprintf(note, sizeof note, "Odyssey 2: can't open %.17s", name);
        stop(r == FS_EIO ? "THE CARD DIDN'T START" : "THE GAME WON'T OPEN", "", note);
    }
    if (file.size > O2_ROM_MAX) stop("THIS GAME IS TOO BIG", "(16K AT MOST)", "Odyssey 2: game too big");

    // the BIOS, through the list's room as scratch, then the game into it:
    // /BIOS's, then HOME's (or MAME's zip); the O2's, then the C52's
    uint8_t *cart = list;
    static const char *const dirs[] = {"/BIOS", HOME};
    const arc_rom_t roms[] = {{"o2rom.bin", 1024, O2_BIOS_O2, bios}, {"c52.bin", 1024, O2_BIOS_C52, bios}};
    uint32_t found = 0;
    for (int d = 0; d < 2 && !found; d++)
        for (int k = 0; k < 2 && !found; k++)
            found = arc_roms_load(&fs, dirs[d], d && !k ? "/ODYSSEY2.ZIP" : NULL, &roms[k], 1, cart, O2_ROM_MAX, tick);
    if (!found) stop("PUT THE BIOS IN /BIOS", "O2ROM.BIN, 1K", "Odyssey 2: no BIOS in /BIOS");

    const uint8_t *speech = load_voice();

    // the game: open again, as finding the BIOS opened other files (fs_t has
    // one open file, and fs_lba reads that one's)
    if (fs_open(&fs, &file) != FS_OK) stop("THE GAME WON'T OPEN", "", "Odyssey 2: can't open the game");
    memset(cart, 0, O2_ROM_MAX);
    for (uint32_t k = 0; k * 512 < file.size; k++) {
        const uint32_t lba = fs_lba(&fs, k);
        if (!lba || !cvsd_read(lba, cart + k * 512)) stop("THE GAME WON'T READ", "", "Odyssey 2: read failed");
        tick();
    }
    switch (o2_start(bios, cart, file.size)) {
    case O2_IS_BIOS: stop("THAT'S THE BIOS", "PICK A GAME", "Odyssey 2: that's the BIOS");
    case O2_BAD_SIZE: stop("NOT AN ODYSSEY 2 GAME", "(2K, 4K, 8K, 12K OR 16K)", "Odyssey 2: not a game");
    default: break;
    }
    // (the third ROM is on one game's cartridge, and only that game finds it)
    if (speech && o2_crc() != O2_CRC_VOICE_ROM) memset(CVPSRAM_CACHED + 0x8000 - O2VOICE_AT, 0, 0x4000);
    o2_voice(speech);
}

int main(void) {
    static const cvf_config_t cfg = {gbkernel_bin, GBKERNEL_BIN_LEN, handoff_bin, HANDOFF_BIN_LEN};
    cvf_start(&cfg);
    arc_screen_init(&screen);
    arc_dac_init(&dac);
    cvin_init(&in);
    memset(kb_usage_key, -1, sizeof kb_usage_key);
    cvusb_start();
    start();
    o2pic_init(mem.pic, SPRITES);       // (the card is done with: its RAM is the picture's now)
    arc_screen_sprites(&screen, &SPRITES->tables);

    arc_run_start(&run, o2_now(), ARC_CYCLES_Q16(o2_hz()), LEAD, 4);
    o2snd_init(o2_now(), o2_line_q4());
    arc_late_start(&late, cvf_frames(), cvf_waiting());
    uint32_t pics = 0, t_note = time_us_32();
    for (;;) {
        cvusb_task();
        controls();
        o2_run_to(arc_run_next(&run));
        if (arc_run_picture(&run, screen.dirty || SPRITES->tables.pending) >= 0) o2pic_draw(&screen);
        int16_t s[ARC_PCM_N];
        o2snd_render(run.target - LEAD, s, ARC_PCM_N);
        o2voice_mix(run.target - LEAD, s, ARC_PCM_N);
        send(arc_screen_pcm_list(&screen, list, arc_dac_samples(&dac, s, ARC_PCM_N)));
        if (time_us_32() - t_note >= 1000000) {
            static char note[48];
            snprintf(note, sizeof note, "O2 %08lX %lu/s %lu late%s", (unsigned long)o2_crc(),
                     (unsigned long)(run.pictures - pics), (unsigned long)arc_late(&late, cvf_frames(), cvf_waiting()),
                     o2voice_on() ? " voice" : "");
            cvf_note(note);
            pics = run.pictures;
            t_note += 1000000;
        }
    }
}
