#!/usr/bin/env python3
# ------------------------------------------------------------------------------
# \author (c) Marco Paland (info@paland.design)
#             2026, PALANDesign, LLC
#
# \license The MIT License (MIT)
#          This file is part of the sid library (https://github.com/mpaland/sid), see LICENSE.
#
# \brief mp3_encode - a small MP3 encoder: a WAV file into an MP3 file, for the clips of examples and tests
#        Layer III of MPEG-1, MPEG-2 and MPEG-2.5 (the sample rate of the WAV file says which), mono or stereo,
#        a constant bit rate. It is the encoder in its plainest form: the filter bank and the transform of the
#        standard (ISO/IEC 11172-3), long blocks only, one step size per granule that is as fine as the bits
#        of the frame allow, the best Huffman table for each region. It has no model of the ear, no scale
#        factors, no bit reservoir and no joint stereo, so it needs more bits than LAME for the same sound -
#        take LAME or ffmpeg for music. Its use: a clip can be made where nothing else is installed, and what
#        it writes is plain to see.
#        The tables are those of tools/mp3_tables.py. Python only, no other package: a second of 44100 Hz
#        stereo takes some seconds.
#
#          python mp3_encode.py clip.wav clip.mp3 [--kbps 128]
#          python mp3_encode.py clip.wav clip.h --name clip      a C++ header with the file as a byte array
# ------------------------------------------------------------------------------

import argparse
import math
import os
import sys
import wave
from operator import mul

sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import mp3_tables as tables     # noqa: E402

RATES = {44100: (3, 0, 5), 48000: (3, 1, 6), 32000: (3, 2, 7), 22050: (2, 0, 2), 24000: (2, 1, 3), 16000: (2, 2, 4),
         11025: (0, 0, 0), 12000: (0, 1, 0), 8000: (0, 2, 1)}     # version bits, rate index, row of the band table
KBPS_1 = [32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320]
KBPS_2 = [8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160]

# the window of the analysis filter bank: the one of the synthesis / 32
WINDOW = [(-1) ** (i // 64) * (tables.WINDOW[i] if i <= 256 else tables.WINDOW[512 - i]) / (65536.0 * 32.0) for i in range(512)]
MATRIX = [[math.cos((2 * band + 1) * (i - 16) * math.pi / 64.0) for i in range(64)] for band in range(32)]
# the transform of 36 values to 18 lines with its sine window
MDCT = [[math.sin(math.pi / 36.0 * (n + 0.5)) * math.cos(math.pi / 72.0 * (2 * n + 19) * (2 * k + 1)) / 9.0 for n in range(36)]
        for k in range(18)]
ALIAS = [-0.6, -0.535, -0.33, -0.185, -0.095, -0.041, -0.0142, -0.0037]
ALIAS_CS = [1.0 / math.sqrt(1.0 + c * c) for c in ALIAS]
ALIAS_CA = [c / math.sqrt(1.0 + c * c) for c in ALIAS]


def books():
    """\\return {table number: (largest value, bits of an escaped value, {(x, y): code with the sign bits left out})}"""
    result = {}
    for number, text in tables.HUFFMAN.items():
        codes = text.split()
        side = int(round(len(codes) ** 0.5))
        pairs = {(i // side, i % side): code for i, code in enumerate(codes)}
        if number in (16, 24):
            for n in range(8):
                linbits = tables.LINBITS[n + (0 if number == 16 else 8)]
                result[number + n] = (15 + (1 << linbits) - 1, linbits, pairs)
        else:
            result[number] = (side - 1, 0, pairs)
    return result


BOOKS = books()


def analysis(samples):
    """the filter bank: samples (-1 .. 1) into time slots of 32 subband samples"""
    x = [0.0] * 512
    slots = []
    for at in range(0, len(samples), 32):
        x = samples[at:at + 32][::-1] + x[:480]         # the newest sample first
        z = list(map(mul, WINDOW, x))
        y = [sum(z[i::64]) for i in range(64)]
        slots.append([sum(map(mul, row, y)) for row in MATRIX])
    return slots


def transform(before, now):
    """the 576 lines of a granule from the 18 time slots of it and the 18 before it"""
    lines = []
    for band in range(32):
        column = [slot[band] for slot in before] + [slot[band] for slot in now]
        if band & 1:
            column = [-v if n & 1 else v for n, v in enumerate(column)]     # the filter bank turns every second band around
        lines += [sum(map(mul, row, column)) for row in MDCT]
    for band in range(31):                              # the alias of the neighbour bands
        for i in range(8):
            up, down = lines[band * 18 + 17 - i], lines[band * 18 + 18 + i]
            lines[band * 18 + 17 - i] = up * ALIAS_CS[i] + down * ALIAS_CA[i]
            lines[band * 18 + 18 + i] = down * ALIAS_CS[i] - up * ALIAS_CA[i]
    return lines


def candidates(top):
    """the tables that can code values up to 'top': the smallest ones without escaped values, and of each of the two
    tables with escaped values the one with the fewest bits for them"""
    plain = [n for n in BOOKS if n < 16 and BOOKS[n][0] >= top]
    least = min(BOOKS[n][0] for n in plain) if plain else 0
    result = [n for n in plain if BOOKS[n][0] == least]
    if top >= 15:
        result += [min(n for n in range(16, 24) if BOOKS[n][0] >= top), min(n for n in range(24, 32) if BOOKS[n][0] >= top)]
    return result


def region_bits(values, begin, end):
    """\\return (bits, table number) of the best Huffman table for the pairs values[begin:end]"""
    if begin >= end:
        return 0, 0
    top = max(values[begin:end])
    if top == 0:
        return 0, 0
    best = None
    for number in candidates(top):
        largest, linbits, pairs = BOOKS[number]
        bits = 0
        for i in range(begin, end, 2):
            x, y = values[i], values[i + 1]
            bits += len(pairs[(min(x, 15), min(y, 15))]) + (1 if x else 0) + (1 if y else 0)
            if linbits:
                bits += (linbits if x >= 15 else 0) + (linbits if y >= 15 else 0)
        if best is None or bits < best[0]:
            best = (bits, number)
    return best


def region_code(values, signs, begin, end, number):
    """the bits of a region as text"""
    if number == 0:
        return ''
    _, linbits, pairs = BOOKS[number]
    out = []
    for i in range(begin, end, 2):
        x, y = values[i], values[i + 1]
        out.append(pairs[(min(x, 15), min(y, 15))])
        for n, v in ((i, x), (i + 1, y)):
            if linbits and v >= 15:
                out.append(format(v - 15, '0%db' % linbits))
            if v:
                out.append('1' if signs[n] else '0')
    return ''.join(out)


def layout(values, bands):
    """how the lines of a granule are coded: the regions of pairs with their tables and the quadruples"""
    end = 576
    while end > 1 and values[end - 1] == 0 and values[end - 2] == 0:
        end -= 2
    quads = 0
    big = end
    while big > 3 and max(values[big - 4:big]) <= 1:
        big -= 4
        quads += 1
    # three regions of pairs: the borders are borders of scale factor bands
    count = sum(1 for b in bands if b < big)
    region0 = max(0, min(15, count // 3 - 1))
    region1 = max(0, min(7, count // 3 - 1))
    first = min(bands[region0 + 1], big)
    second = min(bands[min(region0 + region1 + 2, 22)], big)
    regions = [region_bits(values, 0, first), region_bits(values, first, second), region_bits(values, second, big)]
    # the quadruples: table A or the 4 bits of table B
    bits_a = sum(len(tables.COUNT1[(values[i] << 3) | (values[i + 1] << 2) | (values[i + 2] << 1) | values[i + 3]])
                 for i in range(big, big + 4 * quads, 4))
    ones = sum(values[big:big + 4 * quads])
    bits = sum(r[0] for r in regions) + min(bits_a, 4 * quads) + ones
    return {'bits': bits, 'big': big, 'quads': quads, 'region0': region0, 'region1': region1, 'borders': (first, second),
            'books': [r[1] for r in regions], 'table_b': 1 if (4 * quads) < bits_a else 0}


def quantize(lines, budget, bands):
    """the finest step size whose code fits into 'budget' bits: \\return (global gain, values, signs, layout)"""
    signs = [v < 0.0 for v in lines]
    powers = [abs(v) ** 0.75 for v in lines]
    peak = max(powers)
    low, high = 0, 255
    found = None
    while low <= high:
        gain = (low + high) // 2
        step = 2.0 ** (-(gain - 210) * 3.0 / 16.0)
        fits = None
        if peak * step < 8191.0:
            values = [int(p * step + 0.4054) for p in powers]
            how = layout(values, bands)
            if how['bits'] <= budget:
                fits = (gain, values, signs, how)
        if fits is not None:
            found = fits
            high = gain - 1         # try a finer step
        else:
            low = gain + 1
    return found


def granule_code(values, signs, how):
    """the bits of the sound of a granule as text"""
    first, second = how['borders']
    out = [region_code(values, signs, 0, first, how['books'][0]),
           region_code(values, signs, first, second, how['books'][1]),
           region_code(values, signs, second, how['big'], how['books'][2])]
    for i in range(how['big'], how['big'] + 4 * how['quads'], 4):
        index = (values[i] << 3) | (values[i + 1] << 2) | (values[i + 2] << 1) | values[i + 3]
        out.append(format(15 - index, '04b') if how['table_b'] else tables.COUNT1[index])
        out += ['1' if signs[n] else '0' for n in range(i, i + 4) if values[n]]
    return ''.join(out)


def encode(channels, rate, kbps):
    """
    Encode sound
    \\param channels One or two lists of samples (-1.0 .. 1.0)
    \\param rate Sample rate [Hz]: one of the nine of the format
    \\param kbps Bit rate [kbit/s]: one of the table of the format
    \\return The MP3 stream [bytes]
    """
    if rate not in RATES:
        raise ValueError('sample rate %d Hz: MP3 has %s' % (rate, ', '.join(str(r) for r in sorted(RATES))))
    version, rate_index, row = RATES[rate]
    table = KBPS_1 if version == 3 else KBPS_2
    if kbps not in table:
        raise ValueError('%d kbit/s: %d Hz has %s' % (kbps, rate, ', '.join(str(k) for k in table)))
    count = len(channels)
    granules = 2 if version == 3 else 1
    side = (17 if count == 1 else 32) if version == 3 else (9 if count == 1 else 17)
    bands = [sum(tables.BANDS_LONG[row][:n]) for n in range(23)]
    # the sound to its end through the filter bank and the transform: 1105 samples of silence, to whole frames
    frame_samples = 576 * granules
    length = len(channels[0]) + 1105
    length += -length % frame_samples
    slots = [analysis(list(c) + [0.0] * (length - len(c))) for c in channels]
    out = bytearray()
    rest = 0
    for at in range(0, length // 32, 18 * granules):
        # the size of the frame: a byte more now and then keeps the bit rate
        size = (144000 if version == 3 else 72000) * kbps // rate
        rest += (144000 if version == 3 else 72000) * kbps % rate
        padding = 1 if rest >= rate else 0
        rest -= rate * padding
        size += padding
        budget = (size - 4 - side) * 8
        parts = []
        for g in range(granules):
            for c in range(count):
                begin = at + 18 * g
                before = slots[c][begin - 18:begin] if begin >= 18 else [[0.0] * 32] * 18
                lines = transform(before, slots[c][begin:begin + 18])
                left = granules * count - len(parts)
                part = quantize(lines, min(4095, (budget - sum(p[3]['bits'] for p in parts)) // left), bands)
                parts.append(part)
        # the head: layer III, no check sum
        bits = [format(0x7FF, '011b'), format(version, '02b'), '01', '1', format(table.index(kbps) + 1, '04b'),
                format(rate_index, '02b'), str(padding), '0', '11' if count == 1 else '00', '00', '0', '1', '00']
        # the side info: the sound begins in this frame, no scale factors
        if version == 3:
            bits.append('0' * (9 + (5 if count == 1 else 3) + 4 * count))
        else:
            bits.append('0' * (8 + count))
        for gain, values, signs, how in parts:
            bits += [format(how['bits'], '012b'), format(how['big'] // 2, '09b'), format(gain, '08b'),
                     '0' * (4 if version == 3 else 9), '0',
                     ''.join(format(b, '05b') for b in how['books']), format(how['region0'], '04b'), format(how['region1'], '03b'),
                     '0' if version == 3 else '', '0', str(how['table_b'])]
        for gain, values, signs, how in parts:
            code = granule_code(values, signs, how)
            assert len(code) == how['bits']
            bits.append(code)
        text = ''.join(bits)
        assert len(text) <= size * 8
        text += '0' * (size * 8 - len(text))
        out += int(text, 2).to_bytes(size, 'big')
    return bytes(out)


def read_wav(path):
    """\\return (channels as lists of samples -1.0 .. 1.0, sample rate) of a WAV file with 16 bit samples"""
    with wave.open(path, 'rb') as f:
        if f.getsampwidth() != 2 or f.getnchannels() not in (1, 2) or f.getcomptype() != 'NONE':
            raise ValueError('only uncompressed PCM with 16 bit, mono or stereo')
        count = f.getnchannels()
        data = f.readframes(f.getnframes())
        rate = f.getframerate()
    values = [int.from_bytes(data[i:i + 2], 'little', signed=True) / 32768.0 for i in range(0, len(data) - 1, 2)]
    return [values[c::count] for c in range(count)], rate


def header(data, name, note):
    """\\return the text of a C++ header with the bytes as an array"""
    guard = '_' + name.upper() + '_H_'
    lines = [
        '// generated by tools/mp3_encode.py %s - do not edit' % note,
        '',
        '#ifndef %s' % guard,
        '#define %s' % guard,
        '',
        '#include <cstdint>',
        '',
        '',
        '// an MP3 file for sid::play_mp3(out, ram, sizeof(ram), %s, sizeof(%s))' % (name, name),
        'static const std::uint8_t %s[%dU] = {' % (name, len(data)),
    ]
    for i in range(0, len(data), 24):
        lines.append('  ' + ','.join('0x%02X' % b for b in data[i:i + 24]) + (',' if i + 24 < len(data) else ''))
    lines += ['};', '', '#endif  // %s' % guard, '']
    return '\n'.join(lines)


def main():
    parser = argparse.ArgumentParser(description='a small MP3 encoder: WAV file to MP3 file or C++ header')
    parser.add_argument('wav', help='input: WAV file (PCM, 16 bit, mono or stereo)')
    parser.add_argument('out', help='output: MP3 file, or a header file (.h) with the MP3 file as a byte array')
    parser.add_argument('--kbps', type=int, help='bit rate [kbit/s] (default: 64 per channel, the half below 32000 Hz)')
    parser.add_argument('--name', help='name of the array in a header (default: the name of the header file)')
    args = parser.parse_args()
    try:
        channels, rate = read_wav(args.wav)
        kbps = args.kbps or (64 if rate >= 32000 else 32) * len(channels)
        data = encode(channels, rate, kbps)
    except (ValueError, wave.Error, OSError) as e:
        sys.exit('mp3_encode: %s: %s' % (args.wav, e))
    if args.out.endswith('.h'):
        name = args.name or os.path.splitext(os.path.basename(args.out))[0]
        note = 'from %s: %d Hz, %s, %d kbit/s, %d bytes' % (os.path.basename(args.wav), rate, 'stereo' if len(channels) == 2 else 'mono',
                                                            kbps, len(data))
        with open(args.out, 'w', newline='\n') as f:
            f.write(header(data, name, note))
    else:
        with open(args.out, 'wb') as f:
            f.write(data)


if __name__ == '__main__':
    main()
