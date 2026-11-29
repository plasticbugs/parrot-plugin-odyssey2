The first release.

- Odyssey 2 and Videopac games as `.bin` files. Press A on one in the menu to play it.
- It needs the Odyssey 2 BIOS, `o2rom.bin` (1K), in `/ODYSSEY2` on the card. MAME's `odyssey2.zip` and the French C52 BIOS work too.
- The stick and fire buttons are the joystick, the keypad is the number keys and ENTER, and `*` puts the Odyssey 2's keyboard on the screen.
- A USB keyboard and USB pads work on a powered hub.
- Games that talk play without the speech, and Videopac+ (G7400) games don't run.

It's made with O2EM (Daniel Boris, Andre de la Rocha and Arlindo M. de Oliveira) and O2EM 2 (LABBE Corentin) under the Clarified Artistic License, as pico-pacPlus ports them to the RP2350. The 8244's sound follows MAME's i8244 (BSD 3-Clause). It also uses the Parrot Cart plugin template and SDK (MIT), TinyUSB (MIT) and the Raspberry Pi Pico SDK (BSD 3-Clause). The plugin's code is MIT. `vendor/o2em/VENDORED.md` lists the changes to O2EM, and the README and THIRD-PARTY.md have the full credits. The plugin has no BIOS or games in it.

Source: https://github.com/plasticbugs/parrot-plugin-odyssey2/tree/v0.1.0
