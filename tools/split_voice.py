#!/usr/bin/env python3
"""Cuts the two ElevenLabs takes into the game's voice clips.
   split_voice.py dispatch.mp3 civilian.mp3 <out dir>
Needs ffmpeg. Each take is decoded to 22050 Hz mono, split where there is silence, and the pieces
are written as raw 16-bit PCM: v00.raw ... (dispatch first, then the civilian lines), in the order
of the V_ list in src/game.h. Prints the length of each clip so you can check the cut."""
import os, struct, subprocess, sys

RATE = 22050
EXPECT = (12, 7)   # dispatch lines, civilian lines

def decode(path):
    raw = subprocess.run(['ffmpeg', '-v', 'error', '-i', path, '-ac', '1', '-ar', str(RATE), '-f', 's16le', '-'],
                         check=True, stdout=subprocess.PIPE).stdout
    return list(struct.unpack('<%dh' % (len(raw) // 2), raw))

def split(samples, want):
    win = RATE // 50                                   # 20 ms windows
    loud = [max(abs(v) for v in samples[i:i + win]) > 900 for i in range(0, len(samples), win)]
    for gap_ms in (600, 500, 400, 320, 250, 200, 160):
        gap = gap_ms // 20
        pieces, start, quiet = [], None, 0
        for i, l in enumerate(loud):
            if l:
                if start is None: start = i
                quiet = 0
            elif start is not None:
                quiet += 1
                if quiet >= gap:
                    pieces.append((start, i - quiet + 1)); start = None; quiet = 0
        if start is not None: pieces.append((start, len(loud)))
        pieces = [p for p in pieces if p[1] - p[0] >= 8]    # drop clicks shorter than 160 ms
        if len(pieces) == want:
            break
    out = []
    for a, b in pieces:
        a = max(0, a * win - RATE // 20); b = min(len(samples), b * win + RATE // 10)
        out.append(samples[a:b])
    return out

def main():
    if len(sys.argv) < 4:
        print(__doc__); sys.exit(1)
    os.makedirs(sys.argv[3], exist_ok=True)
    for path, want, first in zip(sys.argv[1:3], EXPECT, (0, EXPECT[0])):
        pieces = split(decode(path), want)
        print('%s: %d pieces (expected %d)' % (os.path.basename(path), len(pieces), want))
        for k, p in enumerate(pieces[:want]):
            n = first + k
            with open(os.path.join(sys.argv[3], 'v%02d.raw' % n), 'wb') as f:
                f.write(struct.pack('<%dh' % len(p), *p))
            print('  v%02d  %.2f s' % (n, len(p) / RATE))

main()
