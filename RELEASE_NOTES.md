Fixes the full-screen flashes and most of the stray lines on consoles without the Super Game Module.

Changes since 0.1.0:

- The console now reads each frame's picture from the same part of the cart as the code that draws it. Before, it switched between two parts of the cart on almost every read, and without the Super Game Module that sometimes put garbage over the whole screen for a frame.
- Works with more USB pads: Xbox 360, Xbox One and Series pads, and the Logitech F310 in either mode. Fixes pads that were found but never sent their buttons.

It's made with O2EM (Daniel Boris, Andre de la Rocha and Arlindo M. de Oliveira) and O2EM 2 (LABBE Corentin) under the Clarified Artistic License, as pico-pacPlus ports them to the RP2350. The 8244's sound follows MAME's i8244 (BSD 3-Clause). It also uses the Parrot Cart plugin template and SDK (MIT), TinyUSB (MIT) and the Raspberry Pi Pico SDK (BSD 3-Clause). The plugin's code is MIT. `vendor/o2em/VENDORED.md` lists the changes to O2EM, and the README and THIRD-PARTY.md have the full credits. The plugin has no BIOS or games in it.

Source: https://github.com/plasticbugs/parrot-plugin-odyssey2/tree/v0.1.2
