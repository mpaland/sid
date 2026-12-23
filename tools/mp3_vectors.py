#!/usr/bin/env python3
# ------------------------------------------------------------------------------
# \author (c) Marco Paland (info@paland.design)
#             2026, PALANDesign, LLC
#
# \license The MIT License (MIT)
#          This file is part of the sid library (https://github.com/mpaland/sid), see LICENSE.
#
# \brief mp3_vectors - gets the bit streams the tests of the MP3 decoder (src/ext/mp3mote.h) decode
#        The bit streams of the MPEG audio standards are not a part of this repository (test/vectors/readme.md).
#        This tool gets the ones that are missing into test/vectors and checks every file with its SHA-256
#        (test/vectors/sha256.txt): a file that is not the expected one is not kept. CMake does the same when the
#        tests are configured, so the tool is for a build without CMake, and for the reference sound: the sound
#        the reference decoder of the standard makes of each stream (10 MB), which tools/mp3_conformance.py
#        compares the decoder with.
#        Usage:
#          python tools/mp3_vectors.py                          the bit streams, into test/vectors
#          python tools/mp3_vectors.py --reference ../reference and the reference sound, into this folder
#          python tools/mp3_vectors.py --check                  get nothing: say what is missing or wrong
# ------------------------------------------------------------------------------

import argparse
import hashlib
import os
import sys
import urllib.request

# where the files are: the folder 'vectors' of lieff/minimp3 at a commit that does not change
ORIGIN = 'https://raw.githubusercontent.com/lieff/minimp3/eeac2cfdd459f29581132419f870c55cb76c1ddc/vectors/'

# test/vectors of this repository
FOLDER = os.path.join(os.path.dirname(os.path.dirname(os.path.abspath(__file__))), 'test', 'vectors')


def sums():
    """\\return {file name: SHA-256} of test/vectors/sha256.txt"""
    table = {}
    with open(os.path.join(FOLDER, 'sha256.txt'), encoding='utf-8') as f:
        for line in f:
            parts = line.split()
            if len(parts) == 2:
                table[parts[1]] = parts[0]
    return table


def state(name, folder, table):
    """\\return 'ok', 'missing' or 'wrong' for a file of the list in a folder"""
    path = os.path.join(folder, name)
    if not os.path.exists(path):
        return 'missing'
    with open(path, 'rb') as f:
        return 'ok' if hashlib.sha256(f.read()).hexdigest() == table[name] else 'wrong'


def get(name, folder, table, fetch=True):
    """
    A file of the list in a folder, checked with its SHA-256
    \\param name Its name: <stream>.bit or <stream>.pcm
    \\param folder Where it is, or where it is written
    \\param table The list (sums())
    \\param fetch Get the file when it is missing
    \\return 'ok', 'fetched', 'missing' or 'wrong'; the file is in the folder for the first two only
    """
    found = state(name, folder, table)
    if found != 'missing' or not fetch:
        return found
    with urllib.request.urlopen(ORIGIN + name) as source:
        content = source.read()
    if hashlib.sha256(content).hexdigest() != table[name]:
        return 'wrong'
    os.makedirs(folder, exist_ok=True)
    with open(os.path.join(folder, name), 'wb') as f:
        f.write(content)
    return 'fetched'


def main():
    parser = argparse.ArgumentParser(description='gets the bit streams the tests of the MP3 decoder of sid decode')
    parser.add_argument('--reference', metavar='FOLDER', help='also the reference sound (<name>.pcm, 10 MB), into this folder')
    parser.add_argument('--check', action='store_true', help='get nothing: say what is missing or wrong')
    args = parser.parse_args()

    table = sums()
    counts = {'ok': 0, 'fetched': 0, 'missing': 0, 'wrong': 0}
    for name in table:
        if name.endswith('.pcm') and not args.reference:
            continue
        folder = args.reference if name.endswith('.pcm') else FOLDER
        try:
            found = get(name, folder, table, not args.check)
        except OSError as error:
            sys.exit('mp3_vectors: %s%s: %s' % (ORIGIN, name, error))
        counts[found] += 1
        if found != 'ok':
            print('%-28s %s%s' % (name, found, ': it is not the file of %s' % os.path.join('test', 'vectors', 'sha256.txt') if found == 'wrong' else ''))
    print('%d files are there, %d of them fetched now' % (counts['ok'] + counts['fetched'], counts['fetched']))
    if counts['missing'] or counts['wrong']:
        sys.exit('mp3_vectors: %d files are missing, %d are wrong' % (counts['missing'], counts['wrong']))


if __name__ == '__main__':
    main()
