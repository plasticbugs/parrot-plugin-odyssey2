Changes since 0.1.2:

- The Switch 2 Pro Controller works, plugged in with a cable.
- New USB pads work as soon as the cart's firmware knows them (firmware 1.17 and later), without a new version of this plugin.
- When the cart's light is turned off in the menu (firmware 1.18), it stays off while you play.
- Files stored on the card in more than 1,024 pieces open now.
- The plugin's folder on the card is /Odyssey2 now. The BIOS can go in /BIOS, which the plugin looks in first. A card with the old /ODYSSEY2 folder still works.

It's made with O2EM (Daniel Boris, Andre de la Rocha and Arlindo M. de Oliveira) and O2EM 2 (LABBE Corentin) under the Clarified Artistic License, as pico-pacPlus ports them to the RP2350. The 8244's sound follows MAME's i8244 (BSD 3-Clause). It also uses the Parrot Cart plugin template and SDK (MIT), TinyUSB (MIT), OGX-Mini's Xbox pad drivers (MIT) and the Raspberry Pi Pico SDK (BSD 3-Clause). The plugin's code is MIT. `vendor/o2em/VENDORED.md` lists the changes to O2EM, and the README and THIRD-PARTY.md have the full credits. The plugin has no BIOS or games in it.

Source: https://github.com/plasticbugs/parrot-plugin-odyssey2/tree/v0.1.3
