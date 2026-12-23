#!/usr/bin/env python3
# ------------------------------------------------------------------------------
# \author (c) Marco Paland (info@paland.design)
#             2026, PALANDesign, LLC
#
# \license The MIT License (MIT)
#          This file is part of the sid library (https://github.com/mpaland/sid), see LICENSE.
#
# \brief Makes the MP3 clip of example 24: jingle.h, with the encoder tools/mp3_encode.py
#        The sound is computed here, so the clip has no other source: plucked strings (Karplus-Strong, as in
#        make_clip.py) play a figure that walks from the left to the right, a bass below it, a chord at the end.
#        22050 Hz, stereo, 3.2 s, 64 kbit/s: 26 KB. The noise is seeded: every run gives the same file.
#
#          python make_jingle.py
# ------------------------------------------------------------------------------

import os
import random
import sys

RATE = 22050
LENGTH = int(RATE * 3.2)
KBPS = 64


def pluck(left, right, start, freq, level, pan):
    """add one plucked string from frame 'start' to the end; pan: 0.0 = left .. 1.0 = right"""
    period = int(RATE / freq + 0.5)
    line = [random.uniform(-1.0, 1.0) for _ in range(period)]
    # the burst without its mean, so the string does not carry an offset
    mean = sum(line) / period
    line = [v - mean for v in line]
    for i in range(start, len(left)):
        k = (i - start) % period
        value = line[k]
        left[i] += value * level * (1.0 - pan)
        right[i] += value * level * pan
        # feedback: the mean of two neighbours (low-pass), a little damping
        line[k] = 0.997 * 0.5 * (value + line[(k + 1) % period])


def main():
    random.seed(1993)
    left = [0.0] * LENGTH
    right = [0.0] * LENGTH
    d3, a3, d4, fis4, a4, d5, fis5, a5 = 146.83, 220.00, 293.66, 369.99, 440.00, 587.33, 739.99, 880.00
    step = int(RATE * 0.16)
    figure = (d4, a4, fis4, d5, a4, fis5, d5, a5)
    for n, freq in enumerate(figure):
        pluck(left, right, n * step, freq, 0.45, n / (len(figure) - 1.0))
    pluck(left, right, 0, d3, 0.5, 0.5)
    pluck(left, right, 4 * step, a3, 0.5, 0.5)
    chord = len(figure) * step
    for n, (freq, pan) in enumerate(((d3, 0.5), (d4, 0.2), (fis4, 0.8), (a4, 0.35), (d5, 0.65))):
        pluck(left, right, chord + n * int(RATE * 0.015), freq, 0.4, pan)
    # fade out over the last 300 ms, then normalise to 90 % of full scale
    fade = int(RATE * 0.3)
    for i in range(fade):
        left[LENGTH - 1 - i] *= i / fade
        right[LENGTH - 1 - i] *= i / fade
    peak = max(max(abs(v) for v in left), max(abs(v) for v in right))
    left = [round(v / peak * 0.9 * 32767.0) / 32768.0 for v in left]     # the steps of 16 bit samples
    right = [round(v / peak * 0.9 * 32767.0) / 32768.0 for v in right]

    here = os.path.dirname(os.path.abspath(__file__))
    sys.path.insert(0, os.path.join(here, '..', '..', 'tools'))
    import mp3_encode
    data = mp3_encode.encode([left, right], RATE, KBPS)
    note = 'in examples/data/make_jingle.py: %d Hz, stereo, %d kbit/s, %d ms, %d bytes' % (RATE, KBPS, LENGTH * 1000 // RATE, len(data))
    with open(os.path.join(here, 'jingle.h'), 'w', newline='\n') as f:
        f.write(mp3_encode.header(data, 'jingle', note))


if __name__ == '__main__':
    main()
