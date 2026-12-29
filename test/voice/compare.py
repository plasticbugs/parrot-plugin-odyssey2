#!/usr/bin/env python3
# SPDX-License-Identifier: MIT
# test/voice/compare.py DIR -- test/voice/compare.sh's results: what the game
# wrote to The Voice in MAME and in the plugin, and MAME's writes played
# to the plugin's chip, sample for sample.
import struct, sys
d = sys.argv[1]


def words(path):                        # (time, address), -1 for a reset; resets in a row as one
    out = []
    for line in open(path):
        f = line.split()
        word = int(f[2], 16) if int(f[3], 16) & 0x20 else -1
        if word == -1 and out and out[-1][1] == -1:
            continue
        out.append((int(f[0]) + int(f[1]) / 1e18, word))
    return out


a, b = words(d + '/mame.log'), words(d + '/model.log')
n = 0
while n < min(len(a), len(b)) and a[n][1] == b[n][1]:
    n += 1
late = [b[i][0] - a[i][0] for i in range(1, n)]
print(f'  writes: MAME {len(a)}, plugin {len(b)}, the first {n} the same' +
      (f' (to {a[n - 1][0]:.1f} s, the plugin\'s {min(late):+.3f} to {max(late):+.3f} s)' if late else ''))
if n < min(len(a), len(b)):
    show = lambda x: ' '.join(f'{t:.2f}:{w:02x}' for t, w in x[max(0, n - 2):n + 5])
    print(f'    then MAME   {show(a)}\n         plugin {show(b)}')
m = open(d + '/mame.f32', 'rb').read()
m = [round(x * 32768) for x in struct.unpack('<%df' % (len(m) // 4), m[:len(m) // 4 * 4])]
r = open(d + '/replay.s16', 'rb').read()
r = struct.unpack('<%dh' % (len(r) // 2), r)
k = min(len(m), len(r))
bad = [i for i in range(k) if m[i] != r[i]]
print(f'  speech: {k - len(bad)} of {k} samples the same, {sum(x != 0 for x in m)} of MAME\'s not silent' +
      (f', the first other one at {bad[0] / 9285:.3f} s' if bad else ''))
