Changes since 0.1.4:

- Sprites keep their colors. The Odyssey 2's sprites are drawn with the ColecoVision's sprites now. So are characters that would lose a color, when there's room.
- SPR on the on-screen keyboard (keypad \*) turns this off and on, so you can compare.
- A sprite leaving at the right edge no longer shows up at the left.

It's made with O2EM (Daniel Boris, Andre de la Rocha and Arlindo M. de Oliveira) and O2EM 2 (LABBE Corentin) under the Clarified Artistic License, as pico-pacPlus ports them to the RP2350. The 8244's sound follows MAME's i8244 (BSD 3-Clause). It also uses the Parrot Cart plugin template and SDK (MIT), TinyUSB (MIT), OGX-Mini's Xbox pad drivers (MIT) and the Raspberry Pi Pico SDK (BSD 3-Clause). The plugin's code is MIT. `vendor/o2em/VENDORED.md` lists the changes to O2EM, and the README and THIRD-PARTY.md have the full credits. The plugin has no BIOS or games in it.

Source: https://github.com/plasticbugs/parrot-plugin-odyssey2/tree/v0.1.5
