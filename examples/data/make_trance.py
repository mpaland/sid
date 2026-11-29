#!/usr/bin/env python3
# ------------------------------------------------------------------------------
# \author (c) Marco Paland (info@paland.design)
#             2026, PALANDesign, LLC
#
# \license The MIT License (MIT)
#          This file is part of the sid library (https://github.com/mpaland/sid), see LICENSE.
#
# \brief Makes the samples of example 21: trance.h, the instruments of the trance pop of the late 90s in 14 KB
#        The sounds are computed here, so the samples have no other source. The instruments are made the way
#        the instruments of that time were - FM synthesis, detuned saws, the circuits of drum machines - and
#        kept the way a ROM synthesizer kept them: the attack as it is, then a loop. The envelope of the
#        synthesizer shapes the rest.
#          epiano    an FM electric piano (two pairs of operators: the body 1:1, the tine 1:14 that barks in the
#                    attack), 16 bit, 92 ms of attack and a loop of one period                     3.2 KB
#          bass      an FM bass (1:1, the index falls from a growl to a round tone), 16 bit, 46 ms and a loop
#                    of one period                                                                    2 KB
#          supersaw  three saws, detuned by 27 cents, band limited: the pad of trance. The loop holds 64
#                    periods, so the saws beat against each other without a seam, 8 bit             3 KB
#          kick      a sine that falls from 230 to 50 Hz with a click, 8 bit, 11025 Hz              180 ms
#          clap      three bursts of noise and a tail, through a band pass, 8 bit, 11025 Hz         150 ms
#          hat       six square waves of metallic pitches through a high pass (the circuit of the drum machines
#                    of the 80s and 90s), long enough for an open hat, 8 bit, 11025 Hz              150 ms
#        Piano and bass run at 16744 Hz (c4 is 64 frames, c2 256), the supersaw at 12558 Hz (c4 is 48 frames):
#        whole periods loop without a seam. The noise is a xorshift, seeded: every run gives the same file.
#
#          python make_trance.py
# ------------------------------------------------------------------------------

import math
import os

DRUM_RATE = 11025
KEY_RATE = 16744            # 64 frames per period of c4 (261.63 Hz)
SAW_RATE = 12558            # 48 frames per period of c4
C2, C4 = 36, 60


class noise:
    """xorshift (32 bit): the same numbers on every machine"""

    def __init__(self, seed):
        self.state = seed

    def next(self):
        x = self.state
        x ^= (x << 13) & 0xFFFFFFFF
        x ^= x >> 17
        x ^= (x << 5) & 0xFFFFFFFF
        self.state = x
        return (x / 2147483648.0) - 1.0


def epiano():
    """FM, two pairs: the body (1:1) and the tine (1:14). After the attack the timbre stands still for the loop"""
    period = 64
    attack = 24 * period
    out = []
    for i in range(attack + period):
        t = min(i, attack) / KEY_RATE           # the time of the timbre: it stops at the loop
        phase = 2.0 * math.pi * i / period
        body_index = 0.5 + 1.5 * math.exp(-t / 0.060)
        tine_index = 2.2 * math.exp(-t / 0.020)
        tine_level = 0.55 * math.exp(-t / 0.050)
        out.append(math.sin(phase + body_index * math.sin(phase))
                   + tine_level * math.sin(phase + tine_index * math.sin(14.0 * phase)))
    return out, attack, period


def bass():
    """FM 1:1 with a second modulator an octave up: a growl at the start, then round"""
    period = 256
    attack = 3 * period
    out = []
    for i in range(attack + period):
        t = min(i, attack) / KEY_RATE
        phase = 2.0 * math.pi * i / period
        index = 0.9 + 2.5 * math.exp(-t / 0.030)
        out.append(math.sin(phase + index * math.sin(phase) + 0.3 * math.sin(2.0 * phase)) + 0.4 * math.sin(phase))
    return out, attack, period


def supersaw():
    """63, 64 and 65 periods in a loop of 64 periods of c4: three saws 27 cents apart, harmonics below Nyquist"""
    period = 48
    cycles = 64
    length = period * cycles
    saws = ((cycles - 1, 0.8, 0.3), (cycles, 1.0, 1.9), (cycles + 1, 0.8, 4.1))     # periods, level, phase
    out = [0.0] * length
    for periods, level, offset in saws:
        harmonics = int((period / 2 - 1) * cycles / periods)
        for n in range(1, harmonics + 1):
            a = level / n * (1.0 - 0.5 * n / harmonics)     # a gentle roll off: no ringing at the edge
            w = 2.0 * math.pi * n * periods / length
            for i in range(length):
                out[i] += a * math.sin(w * i + n * offset)
    return out, period * cycles


def kick():
    rnd = noise(0x909)
    out = []
    phase = 0.0
    for i in range(int(DRUM_RATE * 0.180)):
        t = i / DRUM_RATE
        phase += 2.0 * math.pi * (50.0 + 180.0 * math.exp(-t / 0.025)) / DRUM_RATE
        body = math.sin(phase) * min(1.0, math.exp(-(t - 0.04) / 0.090))
        out.append(body + rnd.next() * 0.4 * math.exp(-t / 0.002))
    return out


def clap():
    """three short bursts 11 ms apart, then the tail: noise through a resonator at 1.2 kHz"""
    rnd = noise(0x808)
    out = []
    y1 = y2 = 0.0
    r = 0.93
    c = 2.0 * r * math.cos(2.0 * math.pi * 1200.0 / DRUM_RATE)
    for i in range(int(DRUM_RATE * 0.150)):
        t = i / DRUM_RATE
        if t < 0.033:
            level = math.exp(-(t % 0.011) / 0.003)
        else:
            level = 0.8 * math.exp(-(t - 0.033) / 0.045)
        y = rnd.next() * level + c * y1 - r * r * y2
        out.append(y)
        y1, y2 = y, y1
    return out


def hat():
    pitches = (205.3, 304.4, 369.6, 522.7, 540.0, 800.0)
    out = []
    before = [0.0, 0.0]
    for i in range(int(DRUM_RATE * 0.150)):
        t = i / DRUM_RATE
        metal = sum(1.0 if math.sin(2.0 * math.pi * f * t) >= 0.0 else -1.0 for f in pitches) / 6.0
        first = metal - before[0]               # two differences: a high pass of the second order
        out.append((first - before[1]) * math.exp(-t / 0.060))
        before = [metal, first]
    return out


def to_bytes(sound, bits):
    """normalized to 95 % of full scale: 8 bit unsigned, or 16 bit signed little endian, as in a WAV file"""
    peak = max(abs(v) for v in sound)
    if bits == 8:
        return [max(0, min(255, int(round(128.0 + v / peak * 0.95 * 127.0)))) for v in sound]
    data = []
    for v in sound:
        s = int(round(v / peak * 0.95 * 32767.0)) & 0xFFFF
        data += [s & 0xFF, s >> 8]
    return data


def main():
    piano, piano_attack, piano_period = epiano()
    low, bass_attack, bass_period = bass()
    saw, saw_loop = supersaw()
    # name, samples, bits, loop start, loop length, sample rate, root key, what it is
    sounds = (
        ('epiano', piano, 16, piano_attack, piano_period, KEY_RATE, C4, 'an FM electric piano: the attack, then one period'),
        ('bass', low, 16, bass_attack, bass_period, KEY_RATE, C2, 'an FM bass: the attack, then one period'),
        ('supersaw', saw, 8, 0, saw_loop, SAW_RATE, C4, 'three detuned saws: 64 periods in a loop'),
        ('kick', kick(), 8, 0, 0, DRUM_RATE, C4, 'a kick: a falling sine and a click'),
        ('clap', clap(), 8, 0, 0, DRUM_RATE, C4, 'a clap: three bursts of noise and a tail'),
        ('hat', hat(), 8, 0, 0, DRUM_RATE, C4, 'a hi-hat: six metallic square waves through a high pass'),
    )

    lines = []
    w = lines.append
    total = sum(len(s[1]) * s[2] // 8 for s in sounds)
    w('// generated by make_trance.py - do not edit')
    w('// the samples of example 21: %d bytes together' % total)
    w('')
    w('#ifndef _SID_EXAMPLE_TRANCE_H_')
    w('#define _SID_EXAMPLE_TRANCE_H_')
    w('')
    w('#include "sid/src/synth.h"')
    w('')
    w('')
    w('namespace trance {')
    for name, sound, bits, loop_start, loop_length, rate, root, what in sounds:
        data = to_bytes(sound, bits)
        w('')
        w('// %s: %d frames of %d bit at %d Hz%s' % (what, len(sound), bits, rate,
          ', loop from frame %d' % loop_start if loop_length else ' = %d ms' % (len(sound) * 1000 // rate)))
        w('const std::uint8_t %s_samples[%dU] = {' % (name, len(data)))
        for i in range(0, len(data), 24):
            w('  ' + ','.join('0x%02X' % b for b in data[i:i + 24]) + ',')
        lines[-1] = lines[-1].rstrip(',')
        w('};')
        w('const sid::recording %s = { %s_samples, %dU, %dU, %dU, %dU, %dU, %dU };'
          % (name, name, len(sound), loop_start, loop_length, rate, root, bits))
    w('')
    w('} // namespace trance')
    w('')
    w('#endif  // _SID_EXAMPLE_TRANCE_H_')

    here = os.path.dirname(os.path.abspath(__file__))
    with open(os.path.join(here, 'trance.h'), 'w', newline='\n') as f:
        f.write('\n'.join(lines) + '\n')


if __name__ == '__main__':
    main()
