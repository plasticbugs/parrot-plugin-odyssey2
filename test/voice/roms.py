#!/usr/bin/env python3
# test/voice/roms.py O2_VOICE.ZIP OUT [GAME] -- The Voice's ROMs (MAME's zip,
# yours) as src/o2voice.h lays them out, for test/voice/host.c and
# test/bench.sh. The third is left out unless GAME is the one that has it.
import sys, zipfile, zlib
AT, SIZE = 0x1000, 0xB000
z = zipfile.ZipFile(sys.argv[1])
by_crc = {i.CRC: z.read(i) for i in z.infolist()}
rom = bytearray(SIZE)
own = len(sys.argv) > 3 and zlib.crc32(open(sys.argv[3], 'rb').read()) == 0x1B9F2F16
for crc, at in ((0x4BB43724, 0x1000), (0x509367B5, 0x4000), (0xE79DFB75, 0x8000)):
    if at == 0x8000 and not own:
        continue
    if crc not in by_crc:
        sys.exit('roms.py: no ROM with CRC %08x in %s' % (crc, sys.argv[1]))
    rom[at - AT:at - AT + len(by_crc[crc])] = by_crc[crc]
open(sys.argv[2], 'wb').write(rom)
