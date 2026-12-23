# MP3 test vectors

The bit streams the tests of `src/ext/mp3mote.h` decode (`test/test_mp3mote.cpp`). A `.bit` file is an MP3 stream as it is:
frames one behind the other, no tag. The streams are **not a part of this repository**: they are fetched, see below.

| Files | What they are |
|---|---|
| `l3-*.bit` | Layer III of MPEG-1 (ISO/IEC 11172-4), with `l3-test45` and `l3-test46` of MPEG-2: every sample rate, bit rate and mode, all Huffman tables, block types, intensity and MS stereo, scale factor selection |
| `M2L3_*.bit` | Layer III of MPEG-2 (ISO/IEC 13818-4): the low sample rates and their bit rates |
| `l3-he_free.bit` | Free format: a bit rate that is not in the table. The decoder does not decode it: no sound comes out |
| `ILL4_*.bit` | Layer II streams with errors. The decoder is for layer III: no sound comes out |

## Where they come from

They are the conformance bit streams of the MPEG audio standards. They are fetched from the folder `vectors` of
[lieff/minimp3](https://github.com/lieff/minimp3) at commit `eeac2cfdd459f29581132419f870c55cb76c1ddc`, 23 files
with 1.8 MB, into this folder, where git ignores them:

- **CMake** fetches the files that are missing when the tests are configured (`-DSID_FETCH_VECTORS=OFF`: it does
  not).
- **`python tools/mp3_vectors.py`** does the same without CMake. With `--reference <folder>` it also gets the
  reference sound of each stream (`.pcm`, 10 MB for the streams of layer III), which `tools/mp3_conformance.py`
  needs; `--check` gets nothing and says what is missing.

A file is kept only when its SHA-256 is the one of [`sha256.txt`](sha256.txt), which has the check sums of the bit
streams and of the reference sound (`sha256sum -c --ignore-missing sha256.txt` checks them too). Without the streams the MP3 tests
that decode them fail, and say which file is missing.

## What is checked

`vectors.h` has for every stream the number of frames the decoder gives and the CRC-32 of these frames, one for each
of the two kinds of arithmetic of the decoder. The CRC says that the sound has not changed; that it is the right sound
says `tools/mp3_conformance.py`: it compares every sample with the reference sound, and it writes `vectors.h`
(`--update`) only when every stream is fully accurate as the standard defines it - the difference it measures is one
step at most. With `--fetch` it gets the bit streams and the reference sound that are missing, as
`tools/mp3_vectors.py` does.
