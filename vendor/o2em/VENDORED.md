# O2EM's core

The Odyssey 2's CPU (Intel 8048), video and sound chip (Intel 8244) and
machine, from O2EM 2 1.51 as pico-pacPlus ports it to the RP2040 and
RP2350:

- pico-pacPlus: https://github.com/PicoPlus-devel/pico-pacPlus, commit
  `31b5eb3ad8a66272783969e7dfb7ff934f96f3b9`, folder `o2em2-1.51`
- O2EM by Daniel Boris and Andre de la Rocha, O2EM 2 by LABBE Corentin,
  under the Clarified Artistic License (`LICENSE.TXT`, `O2EM.TXT`)

Taken: `audio`, `cpu`, `cset`, `crc32`, `keyboard`, `roms`, `vdc`,
`vmachine`, `voice`, `vpp` (`.c` and `.h`), and `bios.h`, `debug.h`,
`o2em2.h`, `score.h`, `timefunc.h`, `types.h`, `vpp_cset.h`. Left out:
everything that talks to a PC or to pico-pacPlus's board (`main.c`,
`bios.c`, `debug.c`, `score.c`, the Allegro and SDL parts, `o2em_pico.c`,
the DVI, USB and FatFs code). The top-level files of pico-pacPlus, which
state no license, aren't used.

## Changes

Each changed file says so at its top. All of them were made in 2026 for
the Parrot Cart.

| File | Change |
|---|---|
| `o2em_cart.h` | New, made from pico-pacPlus's `o2em_pico.h`: the Allegro stand-ins and key numbers, without the pico-sdk; the core's `printf` goes nowhere and its `rand()` is a small generator of the plugin's; the plugin's hooks (`o2em_clock`, `o2em_stop`, `o2em_sound_write`, `o2em_fps`); the picture packed at 4 bits a pixel |
| `cpu.c` | `cpu_exec()` counts `o2em_clock` and also returns once it reaches `o2em_stop`, so the plugin runs the machine a list's time at a time |
| `vdc.c` | The picture and collision buffers are static memory, not the heap. With `O2EM_CART_PACK_VSCREEN` the picture is 4 bits a pixel (as pico-pacPlus's RP2040 build has it) and the collision buffer stays whole (as its RP2350 build has it), and `mputvid()` draws a run at a time: two pixels a byte, the collision buffer a word at a time, and the run's collisions into `coltab` once; `draw_grid()` works out which of a bar's 24 lines are in the clip window instead of trying each (the same frames, as checked below). With `O2EM_CART_SPRITES` the four sprites, and the characters the plugin asks for, are recorded for it instead of drawn, with their collisions kept as they were, and `o2em_sprite_draw()` puts one into the picture |
| `roms.c` | `load_cart_from_memory()` knows Musician and 4 in 1 Row by their CRC, as O2EM's `load_cart()` does (the pico build never set it, so they showed nothing), and their data ROM is the whole 4K file, as in MAME |
| `vmachine.c` | The data ROM is 4K and its reads stay in it; writes to the sound registers ($A7-$AA) go to the plugin's sound too; `o2em_fps()` says the frame rate the game was set to (60, or 50 for a European game), so the plugin runs each game as fast as O2EM does; writes to The Voice go to the plugin's (`src/o2voice.c`), on the P1 bits MAME has them on; the matrix's two empty places are no key, where they were the A key's number, so A typed a $ in Type & Tell! |
| `crc32.c` | `crc32_file()` left out (it read FatFs files) |
| `voice.c`, `vmachine.h` | With `O2EM_CART_SPRITES`, no table of voice samples (O2EM plays The Voice from recordings, and the plugin has the chip itself), which frees 4.6 KB |
| `voice.c`, `o2em_cart.h` | `get_voice_status()`, the CPU's T0, asks the plugin's Voice (`o2em_voice_t0`) |
| `types.h` | `MAXC` is 32: the paths in `app_data`, never set here, take 160 bytes in place of 5 KB |
| `audio.c`, `keyboard.c`, `voice.c`, `vpp.c`, `vdc.h`, `vmachine.h` | Include `o2em_cart.h` in place of `o2em_pico.h` |

## Checked

Built for the Mac, the core as changed here and pico-pacPlus's untouched
files (with a stand-in for `pico/stdlib.h`) were run side by side on 87
games for 1,100 frames each, with the same keys and joystick moves,
the plugin's copy run in pieces of a list's time as the cart runs it.
Every frame's picture and the CPU's state (registers, internal and
external RAM, the 8244's registers) were the same in 85. The other two
are Musician and 4 in 1 Row, which show nothing in the untouched build
and play now.
