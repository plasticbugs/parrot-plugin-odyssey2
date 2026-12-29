// SPDX-License-Identifier: MIT
// test/voice/host.c -- the machine as main.c runs it, a list's time at a
// time, on this computer, with The Voice, for the comparisons with MAME and
// with other versions (test/voice/compare.sh).
//
//   host BIOS GAME VOICE.rom|- LISTS SCRIPT OUTDIR
//
// VOICE.rom: the speech ROMs as src/o2voice.h lays them out
// (test/voice/roms.py makes it). SCRIPT: "frame:keys ...", keys being the
// machine's keys and left, right, up, down and fire, with + between them,
// held until the next entry. OUTDIR gets:
//   model.log    each write to The Voice, as test/voice/tap.lua logs MAME's
//   model.s16    the speech chip's samples
//   out.s16      the sound the console plays (5,913 a second)
//   game.s16     the same before the speech is added
//   lists.txt    a line a list: hashes of the picture and of the sound's
//                list, and whether it talks
// OLD=1 at build time: a version from before The Voice.
//
//   host replay VOICE.rom MAME.log SAMPLES OUT.s16    MAME's writes, at MAME's
//                times, into o2voice.c: the samples have to be MAME's
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

#include "arcade/arcdac.h"
#include "arcade/arclist.h"
#include "arcade/arcrun.h"
#include "arcade/arcscreen.h"
#include "o2glue.h"
#include "o2pic.h"
#include "o2snd.h"
#ifndef OLD
#include "o2voice.h"
#endif

#define LEAD 40                         // as main.c

static arc_screen_t screen;
static arc_dac_t dac;
static arc_run_t run;
static uint8_t list[0x4000], pic[O2PIC_MEM];
static o2spr_mem_t spr;
static uint32_t frames, reads, busy_reads, h_pic = 2166136261u;
static FILE *f_log, *f_model;

static uint32_t fnv(uint32_t h, const void *p, size_t n) {
    for (const uint8_t *b = p; n--; b++) h = (h ^ *b) * 16777619u;
    return h;
}

void o2_frame(const uint8_t *pens) {
    frames++;
    arc_run_vblank(&run, o2_now());
    h_pic = fnv(h_pic, pens, O2_W / 2 * O2_H);
    o2pic_keep(pens);
}

#ifndef OLD
void o2voice_log(char what, uint64_t t, int adr, int data) {
    if (what == 'r') {
        reads++;
        busy_reads += data;
    } else if (f_log) {
        const uint64_t hz = o2_hz(), rest = t % hz;
        fprintf(f_log, "%llu %llu %02x %02x\n", (unsigned long long)(t / hz),
                (unsigned long long)(rest * 1000000000ull / hz) * 1000000000ull, adr, data);
    }
}
void o2voice_samples(const int16_t *s, int n) {
    if (f_model) fwrite(s, 2, (size_t)n, f_model);
}

static uint8_t speech[O2VOICE_SIZE];
static int replay(char **v) {
    FILE *f = fopen(v[2], "rb");
    if (!f || fread(speech, 1, sizeof speech, f) != sizeof speech) return 2;
    fclose(f);
    o2voice_as_mame();
    if (!(f = fopen(v[3], "r")) || !(f_model = fopen(v[5], "wb"))) return 2;
    const uint32_t hz = 1000000000u;    // (nanoseconds)
    o2voice_start(speech, 0, hz);
    long long sec, atto;
    unsigned a, d;
    char line[128];
    static uint64_t now;                // (o2voice.c counts a list's cycles, in 32 bits: a piece at a time)
    while (fgets(line, sizeof line, f))
        if (sscanf(line, "%lld %lld %x %x", &sec, &atto, &a, &d) == 4) {
            const uint64_t t = (uint64_t)sec * hz + (uint64_t)atto / 1000000000u;
            for (; now < t; now += hz / 4) o2voice_t0(now);
            o2voice_write(now = t, (uint8_t)a, (uint8_t)d);
        }
    const uint64_t end = (uint64_t)(atof(v[4]) / O2VOICE_RATE * hz);
    for (; now < end; now += hz / 4) o2voice_t0(now);
    o2voice_t0(end);
    fclose(f_model);
    return 0;
}
#endif

static void press(const char *s, size_t n) {
    uint8_t keys[6] = {0}, stick = 0;
    for (size_t i = 0; i < n;) {
        size_t k = i;
        while (k < n && s[k] != '+') k++;
        const size_t len = k - i;
        static const struct { const char *name; uint8_t bit; } dirs[] = {
            {"left", O2_LEFT}, {"right", O2_RIGHT}, {"up", O2_UP}, {"down", O2_DOWN}, {"fire", O2_FIRE}};
        for (int d = 0; d < 5; d++)
            if (len == strlen(dirs[d].name) && !memcmp(s + i, dirs[d].name, len)) stick |= dirs[d].bit;
        int key = len == 1 ? o2_key_of(s[i]) : len == 5 && !memcmp(s + i, "Enter", 5) ? O2K_ENTER
                  : len == 5 && !memcmp(s + i, "Space", 5) ? O2K_SPACE : len == 5 && !memcmp(s + i, "Clear", 5) ? O2K_CLEAR : -1;
        if (key >= 0) keys[key >> 3] |= (uint8_t)(1u << (key & 7));
        i = k + 1;
    }
    o2_sticks(stick, stick);
    o2_keys(keys);
}

static size_t load(const char *path, uint8_t *to, size_t max) {
    FILE *f = fopen(path, "rb");
    if (!f) {
        fprintf(stderr, "host: can't open %s\n", path);
        exit(2);
    }
    const size_t n = fread(to, 1, max, f);
    fclose(f);
    return n;
}
static FILE *out(const char *dir, const char *name) {
    char path[1024];
    snprintf(path, sizeof path, "%s/%s", dir, name);
    FILE *f = fopen(path, "wb");
    if (!f) exit(2);
    return f;
}

int main(int c, char **v) {
#ifndef OLD
    if (c == 6 && !strcmp(v[1], "replay")) return replay(v);
#endif
    if (c != 7) return fprintf(stderr, "usage: host BIOS GAME VOICE.rom|- LISTS SCRIPT OUTDIR\n"), 2;
    static uint8_t bios[1024], cart[O2_ROM_MAX];
    load(v[1], bios, sizeof bios);
    const size_t size = load(v[2], cart, sizeof cart);
    arc_screen_init(&screen);
    arc_dac_init(&dac);
    if (o2_start(bios, cart, (uint32_t)size) != O2_OK) return fprintf(stderr, "host: not a game\n"), 2;
    FILE *f_out = out(v[6], "out.s16"), *f_game = out(v[6], "game.s16"), *f_lists = out(v[6], "lists.txt");
#ifndef OLD
    f_log = out(v[6], "model.log");
    f_model = out(v[6], "model.s16");
    bool on = false;
    if (strcmp(v[3], "-")) {
        load(v[3], speech, sizeof speech);
        if (o2_crc() != O2_CRC_VOICE_ROM) memset(speech + 0x8000 - O2VOICE_AT, 0, 0x4000);
        on = o2_voice(speech);
    }
    if (getenv("AS_MAME")) o2voice_as_mame();
    if (getenv("GAIN")) o2voice_gain(atoi(getenv("GAIN")));
#endif
    o2pic_init(pic, &spr);
    arc_screen_sprites(&screen, &spr.tables);
    arc_run_start(&run, o2_now(), ARC_CYCLES_Q16(o2_hz()), LEAD, 4);
    o2snd_init(o2_now(), o2_line_q4());
    const char *s = v[5];
    uint32_t talks = 0;
    for (int n = atoi(v[4]), k = 0; k < n; k++) {
        char *e;
        while (*s) {
            const unsigned long at = strtoul(s, &e, 10);
            if (at > frames || *e != ':') break;
            const size_t len = strcspn(e + 1, " ");
            press(e + 1, len);
            s = e + 1 + len;
            s += strspn(s, " ");
        }
        o2_run_to(arc_run_next(&run));
        if (arc_run_picture(&run, screen.dirty || spr.tables.pending) >= 0) o2pic_draw(&screen);
        int16_t p[ARC_PCM_N];
        o2snd_render(run.target - LEAD, p, ARC_PCM_N);
        fwrite(p, 2, ARC_PCM_N, f_game);
        bool talk = false;
#ifndef OLD
        o2voice_mix(run.target - LEAD, p, ARC_PCM_N);
        talk = o2voice_talking();
#endif
        talks += talk;
        fwrite(p, 2, ARC_PCM_N, f_out);
        const size_t len = arc_screen_pcm_list(&screen, list, arc_dac_samples(&dac, p, ARC_PCM_N));
        fprintf(f_lists, "%08x %08x %d\n", h_pic, fnv(2166136261u, list, len), talk);
    }
#ifndef OLD
    printf("%08x %s: %u frames, %u pictures, T0 read %u times (%u busy), %u lists of speech, %u samples past the knee\n",
           (unsigned)o2_crc(), on ? "voice" : "no voice", frames, run.pictures, reads, busy_reads, talks, (unsigned)dac.knee);
#else
    (void)reads; (void)busy_reads; (void)f_log; (void)f_model; (void)talks;
#endif
    return 0;
}
