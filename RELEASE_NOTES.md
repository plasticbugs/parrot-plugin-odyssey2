Changes since 0.1.5:

- The Voice works. Type & Tell!, K.C.'s Krazy Chase!, Smithereens!, Sid the Spellbinder! and the other games made for it talk. Put MAME's `o2_voice.zip` in the card's `/BIOS` folder. Without it, everything plays as before.
- While a game talks, its other sounds are at half volume, so the words are clear.
- The A key works. In Type & Tell! it typed a $.

It's made with O2EM (Daniel Boris, Andre de la Rocha and Arlindo M. de Oliveira) and O2EM 2 (LABBE Corentin) under the Clarified Artistic License, as pico-pacPlus ports them to the RP2350. The 8244's sound follows MAME's i8244, The Voice is MAME's (Fabio Priuli), and so is its SP0256 speech chip (Joseph Zbiciak and Tim Lindner), all BSD 3-Clause. It also uses the Parrot Cart plugin template and SDK (MIT), TinyUSB (MIT), OGX-Mini's Xbox pad drivers (MIT) and the Raspberry Pi Pico SDK (BSD 3-Clause). The plugin's code is MIT. `vendor/o2em/VENDORED.md` lists the changes to O2EM, and the README and THIRD-PARTY.md have the full credits. The plugin has no BIOS, games or speech ROMs in it.

Source: https://github.com/plasticbugs/parrot-plugin-odyssey2/tree/v0.1.6
