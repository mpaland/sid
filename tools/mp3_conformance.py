#!/usr/bin/env python3
# ------------------------------------------------------------------------------
# \author (c) Marco Paland (info@paland.design)
#             2026, PALANDesign, LLC
#
# \license The MIT License (MIT)
#          This file is part of the sid library (https://github.com/mpaland/sid), see LICENSE.
#
# \brief mp3_conformance - compares the MP3 decoder (src/ext/mp3mote.h) with the reference decoder of the standard
#        Every bit stream of test/vectors is decoded by example 24 (examples/24_mp3.cpp, which writes what
#        mp3mote::decoder gives into a WAV file) and each sample is compared with the reference sound of the stream.
#        The standard (ISO/IEC 11172-4) calls a decoder fully accurate when the difference to the reference has
#        a root mean square below 2^-15 / sqrt(12) of full scale and is nowhere above 2^-14: with 16 bit
#        samples that is 0.289 of a step, and two steps. The table shows both numbers for each stream.
#        Neither the bit streams nor the reference sound (10 MB) are a part of this repository: --fetch gets the
#        files that are missing (as tools/mp3_vectors.py does), every file is checked with its SHA-256
#        (test/vectors/sha256.txt).
#        test/vectors/vectors.h holds the CRC-32 of what the decoder gives, for the tests. --update writes it,
#        and only when every stream is fully accurate. The decoder computes the same on every processor, so
#        the sound of the program on a PC is the sound of a microcontroller.
#        Usage (from the root of the repository; the program is in the build folder of the examples):
#          python tools/mp3_conformance.py build/examples/Release/sid_example_24_mp3 ../reference
#          python tools/mp3_conformance.py <program> <folder> --fetch
#          python tools/mp3_conformance.py <program> <folder> --update
# ------------------------------------------------------------------------------

import argparse
import array
import math
import os
import re
import subprocess
import sys
import tempfile
import wave
import zlib

import mp3_vectors

RATES = {3: (44100, 48000, 32000), 2: (22050, 24000, 16000), 0: (11025, 12000, 8000)}
KBPS_1 = (0, 32, 40, 48, 56, 64, 80, 96, 112, 128, 160, 192, 224, 256, 320)
KBPS_2 = (0, 8, 16, 24, 32, 40, 48, 56, 64, 80, 96, 112, 128, 144, 160)

RMS_LIMIT = 1.0 / math.sqrt(12.0)       # [steps of a 16 bit sample]
MAX_LIMIT = 2


def frame_at(data, at):
    """\\return (bytes, samples, channels, sample rate) of the layer III frame whose head is at 'at', or None"""
    if at + 4 > len(data) or data[at] != 0xFF or (data[at + 1] & 0xE0) != 0xE0:
        return None
    version, layer = (data[at + 1] >> 3) & 3, (data[at + 1] >> 1) & 3
    speed, pitch, padding = data[at + 2] >> 4, (data[at + 2] >> 2) & 3, (data[at + 2] >> 1) & 1
    if version == 1 or layer != 1 or speed in (0, 15) or pitch == 3:
        return None
    if version == 3:
        return 144000 * KBPS_1[speed] // RATES[3][pitch] + padding, 1152, 1 if (data[at + 3] >> 6) == 3 else 2, RATES[3][pitch]
    return 72000 * KBPS_2[speed] // RATES[version][pitch] + padding, 576, 1 if (data[at + 3] >> 6) == 3 else 2, RATES[version][pitch]


def frames_of(data):
    """\\return [(samples, channels, sample rate)] of the frames of a stream"""
    at = 0
    while at < len(data):
        frame = frame_at(data, at)
        if frame and (at + frame[0] == len(data) or frame_at(data, at + frame[0])):
            break
        at += 1
    result = []
    while True:
        frame = frame_at(data, at)
        if not frame or at + frame[0] > len(data):
            return result
        result.append(frame[1:])
        at += frame[0]


def decode(program, stream):
    """\\return (the samples L R L R ..., their CRC-32) of what the decoder gives; no samples: no sound"""
    with tempfile.TemporaryDirectory() as folder:
        done = subprocess.run([os.path.abspath(program), os.path.abspath(stream)], cwd=folder, capture_output=True)
        path = os.path.join(folder, '24_mp3.wav')
        if done.returncode != 0 or not os.path.exists(path):
            return array.array('h'), 0
        with wave.open(path, 'rb') as f:
            if f.getnchannels() != 2 or f.getsampwidth() != 2:
                sys.exit('mp3_conformance: %s did not write a stereo file of 16 bit' % program)
            data = f.readframes(f.getnframes())
    samples = array.array('h')
    samples.frombytes(data)
    if sys.byteorder == 'big':
        samples.byteswap()
    return samples, zlib.crc32(data) & 0xFFFFFFFF


def compare(samples, reference, layout):
    """
    The difference to the reference sound
    \\param samples What the decoder gave: L R L R ...
    \\param reference The reference: a mono frame of the stream has one sample per frame of sound, a stereo one two.
                     Some of the files end a frame before the stream does: what there is of it is compared
    \\param layout [(samples, channels, sample rate)] of the frames of the stream that were decoded
    \\return (largest difference, root mean square of the difference) [steps], or None if the lengths do not fit
    """
    if sum(frame[0] for frame in layout) * 2 != len(samples):
        return None
    mine = array.array('h')
    at = 0
    for count, channels, _ in layout:
        part = samples[at:at + 2 * count]
        if channels == 1:
            if part[0::2] != part[1::2]:
                return None                 # a mono frame has the same sound on both sides
            part = part[0::2]
        mine.extend(part)
        at += 2 * count
    if len(reference) > len(mine) or len(mine) - len(reference) > 2 * 1152:
        return None
    largest = 0
    squares = 0
    for a, b in zip(mine, reference):
        if a != b:
            d = abs(a - b)
            squares += d * d
            if d > largest:
                largest = d
    return largest, math.sqrt(squares / len(reference)) if len(reference) else 0.0


def main():
    parser = argparse.ArgumentParser(description='compares the MP3 decoder of sid with the reference decoder of the standard')
    parser.add_argument('program', help='the built example 24 (sid_example_24_mp3)')
    parser.add_argument('reference', help='folder with the reference sound (<name>.pcm)')
    parser.add_argument('--fetch', action='store_true', help='get the bit streams and the reference files that are missing')
    parser.add_argument('--update', action='store_true', help='write the CRCs of the sound into test/vectors/vectors.h')
    args = parser.parse_args()

    table_path = os.path.join('test', 'vectors', 'vectors.h')
    with open(table_path, newline='') as f:
        text = f.read()
    begin, end = text.index('// vectors: begin'), text.index('// vectors: end')
    rows = re.findall(r'\{ "([^"]+)",\s*(\d+)U,\s*(\d+)U,\s*(\d+)U,\s*(\d+)U,\s*0x([0-9A-F]+)U \}', text[begin:end])
    if not rows:
        sys.exit('mp3_conformance: no vectors in %s (start it from the root of the repository)' % table_path)

    sums = mp3_vectors.sums()

    def have(name, folder):
        # a file of the list: there, and the one that is expected
        try:
            found = mp3_vectors.get(name, folder, sums, args.fetch)
        except OSError as error:
            sys.exit('mp3_conformance: %s%s: %s' % (mp3_vectors.ORIGIN, name, error))
        if found == 'missing':
            sys.exit('mp3_conformance: %s is missing (--fetch gets it)' % os.path.join(folder, name))
        if found == 'wrong':
            sys.exit('mp3_conformance: %s is not the file that is expected (test/vectors/sha256.txt)' % os.path.join(folder, name))
        return os.path.join(folder, name)

    print('%-22s %9s %5s %7s' % ('stream', 'frames', 'max', 'rms'))
    passed = True
    lines = []
    same = True
    for name, size, old_rate, old_channels, old_frames, old_crc in rows:
        stream = have(name + '.bit', os.path.join('test', 'vectors'))
        with open(stream, 'rb') as f:
            data = f.read()
        samples, crc = decode(args.program, stream)
        frames = len(samples) // 2
        layout = frames_of(data)
        # frames at the begin of a stream whose sound begins before the stream are not decoded
        while layout and sum(frame[0] for frame in layout) > frames:
            layout.pop(0)
        channels, rate = layout[-1][1:] if (layout and frames) else (0, 0)
        note = ''
        if frames == 0:
            note = 'no layer III stream of the table: no sound, as it has to be' if int(old_frames) == 0 else 'NO SOUND'
            passed = passed and int(old_frames) == 0
            print('%-22s %9d %5s %7s  %s' % (name, 0, '-', '-', note))
        else:
            with open(have(name + '.pcm', args.reference), 'rb') as f:
                content = f.read()
            reference = array.array('h')
            reference.frombytes(content[:len(content) & ~1])
            if sys.byteorder == 'big':
                reference.byteswap()
            result = compare(samples, reference, layout)
            if result is None:
                note = 'NOT THE LENGTH OF THE REFERENCE'
                passed = False
                print('%-22s %9d %5s %7s  %s' % (name, frames, '-', '-', note))
            else:
                good = result[0] <= MAX_LIMIT and result[1] < RMS_LIMIT
                passed = passed and good
                same = same and '%08X' % crc == old_crc
                print('%-22s %9d %5d %7.4f  %s' % (name, frames, result[0], result[1], 'fully accurate' if good else 'NOT ACCURATE'))
        lines.append('  { %-24s %6sU, %5dU, %dU, %6dU, 0x%08XU },' % ('"%s",' % name, size, rate, channels, frames, crc))

    print()
    if not passed:
        sys.exit('mp3_conformance: FAILED - the decoder is not fully accurate' + (', vectors.h is left as it is' if args.update else ''))
    print('every stream is fully accurate: rms below %.3f, no difference above %d' % (RMS_LIMIT, MAX_LIMIT))
    if args.update:
        eol = '\r\n' if '\r\n' in text else '\n'
        text = text[:begin] + '// vectors: begin' + eol + eol.join(lines) + eol + '  ' + text[end:]
        with open(table_path, 'w', newline='') as f:
            f.write(text)
        print('%s: the CRCs are written' % table_path)
    elif same:
        print('the sound is the one of %s' % table_path)
    else:
        print('the sound is NOT the one of %s: the tests will fail (--update writes it)' % table_path)


if __name__ == '__main__':
    main()
