# Inside the MP3 decoder

mp3mote, the [MP3 decoder](../../readme.md#mp3-decoder-extension) of sid, is one header, [`src/ext/mp3mote.h`](../../src/ext/mp3mote.h): 2500 lines that turn a stream of bytes into sound with integers only, in 13.4 KB of memory. How it is used is on its own page. This chapter is about what happens inside: the way of a frame through the decoder, what the memory is for, the tables - and the measurements: how exact, how fast and how small it is, and how that was found out.

<!-- player: 24_mp3 -->

The jingle of [example 24](../../examples/24_mp3.cpp): 26 KB of MP3 in the program, and what the decoder makes of them.

## What it is made for

An internet radio on a small microcontroller: a core with 32 bit integer arithmetic and no floating point unit, like the RISC-V of an ESP32-C6, some tens of KB of free RAM, a task with a small stack, and a network that delivers the stream in pieces of any size. MP3 is usually decoded with floating point numbers; without a floating point unit every one of those operations is a call into a library, far too slow for such a core. So the decoder was written from the standard for exactly this place:

| Wanted                   | How                                                                                                                      |
| ------------------------ | ------------------------------------------------------------------------------------------------------------------------ |
| No floating point        | 32 bit integers. The one wide operation is the product of two of them, of which mostly the upper half is used: one instruction on RISC-V (`mulh`) and on ARM (`smull`) |
| A fixed, small memory    | all the decoder keeps is in one buffer of 13372 bytes the application gives it: no heap, no static data                  |
| A small stack            | less than 0.8 KB: the large arrays are in the buffer                                                                     |
| Bytes in pieces          | the bytes go in as they come, one or a thousand at a time, each straight to its place: no second buffer for the input   |
| Sound in pieces          | the sound is computed 32 frames at a time into the buffer of the caller: no buffer for a whole frame of sound            |
| A stream that is broken  | every number of the stream is checked before it is used. Damage costs the frames it hits, nothing else                   |

## An MP3 stream in short

A stream is a row of frames. A frame begins with a head of 4 bytes - which kind of MPEG, bit rate, sample rate, mono or stereo - followed by the side info, which says how the rest is packed, and the sound itself as Huffman codes. The sound of a frame is 1152 frames of sound at 32, 44.1 and 48 kHz (MPEG-1) and 576 at the lower rates (MPEG-2, and MPEG-2.5 below 16 kHz). It is stored as spectra: per channel one or two granules of 576 spectral lines, each made by the encoder from 576 samples and their neighbors.

An encoder may put sound into earlier frames that had room left, up to 511 bytes back: the bit reservoir. A frame can only be decoded with the frames before it.

| From     | Steps                                                         | To                                  |
| -------- | ------------------------------------------------------------- | ----------------------------------- |
| bytes    | find the frame, check sum, side info, bit reservoir           | the codes of a frame                |
| codes    | scale factors, Huffman codes, x^(4/3) and gain, stereo        | 576 lines per channel               |
| lines    | alias reduction, transform (IMDCT) with overlap               | 32 subbands of 18 time slots        |
| subbands | transform of 32 values, window of 512 taps                    | 32 frames of sound per time slot    |

## The way of a frame

**Finding the frames** is the work of `write()`. Nothing is read ahead: the decoder looks at the bytes as they come and keeps only what it needs - the 4 bytes of a head, the side info, and the sound bytes, which go straight to their place in the bit reservoir. A head has 11 fixed bits, and random bytes have those too now and then. The first frame of a stream is therefore held until the 4 bytes behind it are a head of the same kind. From then on the stream is locked: a frame is decoded as soon as its last byte is there, and the next head is expected where it ends. Where it is not, the decoder looks for it byte by byte and counts what it passes over (`skipped()`). This is why there is `end()`: the first frame of a file that has only one has nothing behind it that would show its end.

An ID3 tag at the begin is passed over by its length, the frame with the name of the encoder (Xing, Info) has no sound and is passed over too. A tag is believed up to 1 MB: the format allows 256 MB, and a wrong length would make a station silent for as long, so a larger one is searched for frames like any other bytes. Where a stream has check sums (CRC-16 over head and side info), a frame with a wrong one is not played.

**The bit reservoir** is 1955 bytes of the buffer: the 511 bytes frames before can have left, the largest frame, some zeros behind it. The sound bytes of a frame are copied once, from the piece given to `write()` to their place. A frame whose sound begins in bytes that are not there - the stream was entered in the middle, or frames were lost - is not played; its bytes stay for the frame that follows.

**Huffman codes.** The 576 lines of a granule are coded in pairs with one of 32 code books, the small values at the end in quadruples. The decoder reads through a register that holds the next bits at its top, and finds a code in steps: the next 5 bits are the index of a table whose entry is either the pair of values with the length of its code, or the place of a second table for the bits that follow. Most codes are found in the first step. The reader has a hard end: the bits of a granule end where the side info says, and behind the end it reads zeros.

**From codes to lines.** A line is its value to the power of 4/3, times a gain that is a power of 2^(1/4) made of the gain of the granule and the scale factor of the band. The power is a table for the values 0 to 128; a larger one (up to 8206) is computed from the entry near an eighth or a sixty-fourth of it and a short series. The gain of a band is one number and a shift: a product per line. The lines of short blocks are written where the transform wants them, so no pass puts them in order afterwards.

**Stereo.** Joint stereo is undone on the lines: mid and side become left and right (sum and difference by the root of 2), and in intensity stereo the upper bands of one channel are shared between both by a ratio from a table.

**From the lines to the subbands.** The lines of a granule are 32 subbands of 18 lines. Between neighbors the alias of the encoder's filter bank is taken away, 8 rotations per border. Then every subband is transformed back into 18 samples in time: a long block of 18 lines by a transform of 9 values, three short blocks of 6 lines where the encoder switched to them for a sharp attack. A block sounds half in this granule and half in the next one; by the symmetry of the transform the decoder keeps only 9 values per subband for that instead of 18. The window of each block is not a multiplication of its own, it is merged with the last rotation of the transform.

Subbands above the last line that is not zero are not transformed at all. Music at 128 kbit/s ends near 16 kHz: at 44.1 kHz that is a quarter of the work that never happens.

**The filter bank** runs in `read()`. Each of the 18 time slots of a granule has 32 subband samples. A transform of 32 values - computed in butterflies, 80 products instead of 1024 - makes of them the 32 values that go into a ring of the last 16 slots. The 32 frames of sound of the slot are then sums of 16 products each, with the window of the standard: 512 numbers, in the table in the order the loop reads them. A stereo stream gets both channels in one pass. The ring has the two channels side by side, so a number of the window is read once for the two channels; and a value of the ring is read once for the two frames it is a part of, whose two numbers of the window are next to each other in the table. On RISC-V and on a Cortex-M4 that is a tenth fewer instructions than one channel after the other, on Xtensa as many. `read()` does this slot by slot straight into the buffer it is given; only when fewer than 32 frames are wanted, the slot goes to 128 bytes of the decoder's memory first. So no call of `read()` computes more than was asked for, and no sound is stored twice.

## Numbers without a point

A value is a 32 bit integer with 26 bits behind the point, where 1.0 is the full scale of the sound: room for the lines of a loud stream above, 11 bits of precision below a 16 bit sample. The constants have 30 bits behind the point (the window) or 32 (sines, cosines), and no sign.

- A product with a constant below 1.0 is the upper half of a 32 x 32 bit multiplication, with nothing to shift behind it: one instruction. RISC-V has it for a number with a sign times one without (`mulhsu`). A constant below 0.5 is the same number with a sign, so the product of two numbers with a sign does it too, which is the one instruction of ARM (`smull`); where the compiler knows a constant of 0.5 and more, it takes it as 1.0 less and adds the value. All three give the same number.
- A constant of 1.0 and more is halved in the table until it is below 1.0, and its last 5 bits say how often: the product is shifted by them.
- A rotation, of which the transforms are full, takes three such products instead of four: with the tangent of half the angle and the sine.
- The type is unsigned. A sum that gets too large wraps around instead of being an error of the language, and only a broken stream gets that far.
- One place has sums with a sign, the window of a stereo stream. A compiler may add numbers without a sign in an order of its own, and GCC then reads all values and numbers of the window before the first product, more than there are registers. These sums cannot get too large: the 16 numbers of the window that go into a sample are 0.69 x 2^32 together, so the products are below 0.69 x 2^31, whatever is in the ring. The script that makes the table checks that.
- At the very end a sum of the filter bank is rounded to 16 bits and limited to their range.

This arithmetic is all there is. No line of the decoder is written for one processor, and none for a PC, which is there for the tests: every compiler gives the same samples, so what passes on a PC is what a microcontroller computes.

## The 13372 bytes

| What                                                                          | Bytes |
| ----------------------------------------------------------------------------- | ----- |
| the lines of a granule, then in the same place its subband samples: 2 x 576   | 4608  |
| the halves of the blocks that sound in the next granule: 2 x 288              | 2304  |
| the ring of the filter bank, the last 16 time slots: 2 x 512                  | 4096  |
| the bit reservoir with the frame that is decoded                              | 1955  |
| side info, scale factors, a slot of sound, the state of the stream            | 409   |

The decoder of a mono stream needs the same: the buffer has one size. It is the application's again as soon as no decoder is in use.

## The tables

Everything that is a root, a sine or a power is a table in the flash, 7.7 KB in all. [`tools/mp3_tables.py`](../../tools/mp3_tables.py) computes them from their formulas and from the lists of the standard and writes them into the header.

| Table                                                                                   | Bytes |
| --------------------------------------------------------------------------------------- | ----- |
| the Huffman code books, packed for the lookup in steps                                  | 4216  |
| the window of the filter bank                                                           | 2112  |
| x^(4/3)                                                                                 | 516   |
| the widths of the scale factor bands, for 9 sample rates                                | 315   |
| the quadruples                                                                          | 44    |
| rotations of the alias reduction and the transforms, intensity stereo, scale factors    | 488   |

A wider first step of the Huffman lookup was measured and not taken: 7 bits instead of 5 are 2.6 KB more for 1 % fewer instructions on RISC-V.

## How exact it is

The standard has test streams and, for each, the sound its reference decoder makes of it (ISO/IEC 11172-4). It calls a decoder fully accurate when the difference to that sound has a root mean square below 0.289 of a step of a 16 bit sample and is nowhere above 2 steps. [`tools/mp3_conformance.py`](../../tools/mp3_conformance.py) decodes the streams of [`test/vectors`](../../test/vectors/readme.md) and compares every sample:

| Stream                  | What it is                                    | Frames | Largest difference | RMS   |
| ----------------------- | --------------------------------------------- | ------ | ------------------ | ----- |
| `l3-compl`            | 48 kHz mono, the test of everything           | 248832 | 1                  | 0.132 |
| `l3-he_32khz`         | 32 kHz mono                                   | 172800 | 1                  | 0.138 |
| `l3-he_44khz`         | 44.1 kHz mono                                 | 472320 | 1                  | 0.138 |
| `l3-he_48khz`         | 48 kHz mono                                   | 172800 | 1                  | 0.138 |
| `l3-he_mode`          | 44.1 kHz, the channel modes in turn           | 147456 | 1                  | 0.132 |
| `l3-hecommon`         | 44.1 kHz stereo, the bits of the head         | 34560  | 1                  | 0.119 |
| `l3-si`               | 44.1 kHz mono, the side info                  | 135936 | 1                  | 0.143 |
| `l3-si_block`         | 44.1 kHz mono, the block types                | 73728  | 1                  | 0.144 |
| `l3-si_huff`          | 44.1 kHz mono, the Huffman code books         | 86400  | 1                  | 0.173 |
| `l3-sin1k0db`         | 44.1 kHz stereo, a sine of 1 kHz at full scale | 362880 | 1                  | 0.150 |
| `l3-test45`           | 22.05 kHz stereo, MPEG-2                      | 473472 | 1                  | 0.133 |
| `l3-test46`           | 22.05 kHz stereo, MPEG-2                      | 144000 | 1                  | 0.130 |
| `M2L3_bitrate_16_all` | 16 kHz mono, the bit rates in turn            | 274176 | 1                  | 0.129 |
| `M2L3_bitrate_22_all` | 22.05 kHz mono, the bit rates in turn         | 274176 | 1                  | 0.130 |
| `M2L3_bitrate_24_all` | 24 kHz mono, the bit rates in turn            | 274176 | 1                  | 0.129 |
| `M2L3_compl24`        | 24 kHz mono, the test of everything           | 122112 | 1                  | 0.134 |
| `M2L3_noise`          | 22.05 kHz stereo, noise                       | 222336 | 1                  | 0.136 |

An RMS of 0.13 means: 98 of 100 samples are the very number of the reference decoder, the others are one step beside it.

The decoder gives the same samples with every compiler it was built with - MSVC and Clang for x86-64, Clang for x86, GCC for RISC-V - so the tests can hold the check sum of the sound of every stream ([`test/vectors/vectors.h`](../../test/vectors/vectors.h)).

## How fast it is

The target has no floating point unit and no operating system to time a program with, so the instructions were counted: the decoder was built with GCC 15 for RV32IMAC, the instruction set of an ESP32-C6, with `-O2`, and run in QEMU, which counts every instruction it executes.

| Stream                                 | Instructions per second of sound | Of a core at 160 MHz |
| -------------------------------------- | -------------------------------- | -------------------- |
| 128 kbit/s joint stereo, 44.1 kHz      | 13.1 million                     | 8.2 %                |
| 192 kbit/s joint stereo, 44.1 kHz      | 14.5 million                     | 9.1 %                |
| 320 kbit/s stereo, 44.1 kHz            | 16.4 million                     | 10.2 %               |
| 128 kbit/s joint stereo, 48 kHz        | 14.1 million                     | 8.8 %                |
| 64 kbit/s mono, 44.1 kHz               | 7.1 million                      | 4.5 %                |
| `l3-test45`: MPEG-2 stereo, 22.05 kHz | 7.8 million                     | 4.9 %                |

The last column takes one cycle for an instruction. A real core needs more for loads, for branches that are taken and for the 64 bit products, so the true share is higher; the decoder has not been timed on a board yet. The streams of the first five lines are made by a generator. They have the numbers of music - lines up to 16 kHz, long blocks with a short one now and then, joint stereo - but not its sound; the test streams of the standard are too far from what a radio sends to say much about speed.

Where the 13 million instructions of the first line go:

| Part                                  | Instructions per second of sound | Share |
| ------------------------------------- | -------------------------------- | ----- |
| the window of the filter bank         | 5.1 million                      | 39 %  |
| the transforms of the lines (IMDCT)   | 2.4 million                      | 18 %  |
| the transform of 32 values            | 2.2 million                      | 17 %  |
| Huffman codes and x^(4/3)             | 1.9 million                      | 15 %  |
| stereo                                | 0.4 million                      | 3 %   |
| scale factors                         | 0.3 million                      | 2 %   |
| finding frames, side info, the rest   | 0.8 million                      | 6 %   |

Built for size (`-Os`) the first line takes 15.4 million instructions, 17 % more, for 14 % less code.

On a PC, where the decoder only runs for its tests, one core decodes the first stream about a thousand times faster than it plays.

## How small it is

| Code and tables                                             | Cortex-M4 | RV32IMAC |
| ----------------------------------------------------------- | --------- | -------- |
| the decoder, built for size (`-Os`)                       | 18.1 KB   | 20.2 KB  |
| the decoder, built for speed (`-O2`)                      | 22.0 KB   | 23.6 KB  |

7.7 KB of that are the tables. With `parse()`, the `player` and `play_mp3()` it is 19.1 KB on a Cortex-M4 and 21.1 KB on a Cortex-M0, whose compiler library adds the 64 bit multiplication the core does not have ([`tools/embedded_size.sh`](../../tools/embedded_size.sh), a job of CI).

The stack was measured, not estimated: on RV32 the memory below the caller was filled with a pattern, six of the test streams were decoded, and what was left of the pattern counted.

| Stack below the caller              | `-O2`   | `-Os`   |
| ----------------------------------- | --------- | --------- |
| `decoder`: `write()`, `read()`  | 728 bytes | 732 bytes |
| `player::render()`                | 808 bytes | 796 bytes |

`output::play()` of the library adds its block of 256 bytes on top of the player.

## A stream that is broken

A radio stream is entered in the middle, loses bytes and ends where the network likes. The rules the decoder was written by:

- No number of the stream is an index or a length before it is checked against what is there.
- The bits of a granule end where the frame says. A code that would run over the end reads zeros and ends the granule.
- A frame is decoded only when all its bytes and the bytes it needs from frames before are there.
- After a gap the sound before is forgotten: the next frame begins in silence instead of with the rest of another sound. The same holds for the second channel when a stream goes from mono to stereo, and for all that is given after `end()`: that is a new stream.
- The granule is always written in full, so nothing that was in memory before reaches the sound.

The tests hold the decoder to it. Its buffer lies between two fences of a known pattern, the block for the sound has samples behind it that must not change, and it is given a thousand copies of the test streams that are cut off, torn, or have bits turned over, and 200 KB of noise. CI runs all of that with the address and the undefined behavior sanitizer as well.

## How it is tested

[`test/test_mp3mote.cpp`](../../test/test_mp3mote.cpp) has 18 cases with 1700 checks:

- **Frames the test makes itself.** A frame with one spectral line is a pure tone whose pitch and level follow from the format alone. The test writes such frames for every sample rate and bit rate, mono and stereo and the change between them, with right and wrong check sums, with tags in front, and measures pitch and level of what comes out, as the other tests of sid measure the synthesizer.
- **The streams of the standard.** Each one is decoded and the check sum of its sound compared with the one in `vectors.h`. A check sum there is only changed after `mp3_conformance.py` has compared the sound with the reference. The streams are not in the repository: CMake fetches them when the tests are configured ([`tools/mp3_vectors.py`](../../tools/mp3_vectors.py) does it without CMake), and a file is kept only when its SHA-256 is the expected one.
- **Pieces.** The same stream written in pieces of one byte, of seven, of a thousand, and read in blocks of one frame to a whole one, gives the same sound.
- **The end, the begin, a new stream**: files of one frame, `end()` and a stream behind it, `reset()`, a stream with nothing in it, a file without a frame that can be played.
- **Damage**, as above.

All of it runs on Linux, Windows and macOS with C++11 and C++20. The decoder is compiled for Cortex-M0 and Cortex-M4 with every warning as an error.

## The encoder

A clip for a microcontroller needs an encoder, and not every PC has one. [`tools/mp3_encode.py`](../../tools/mp3_encode.py) is the encoder in its plainest form, in Python without a package: the filter bank and the transform of the standard, long blocks only, one step size per granule that is as fine as the bits of the frame allow, the best Huffman code book for each region. It has no model of the ear, no scale factors, no bit reservoir and no joint stereo, so it needs more bits than LAME for the same sound - take LAME or ffmpeg for music. A test sound of some sines comes back from the decoder with a signal to noise ratio of 61 dB at 128 kbit/s in stereo.

[`examples/data/make_jingle.py`](../../examples/data/make_jingle.py) computes the jingle at the top of this page with plucked strings and encodes it: 3.2 seconds, 22.05 kHz stereo, 64 kbit/s, 26 KB.

## What is left out

- **Layer I and II**, and the free format, a bit rate that is not in the table of the format. Their test streams are in the tests: no sound comes out.
- **The exact length of a file.** A decoder is 529 frames late, and an encoder adds silence at the begin and the end. Some encoders write into their first frame how much; the decoder does not read it and plays what is there.
- **Seeking and the texts of the tags.** The decoder plays from the begin, or from wherever a stream is entered.
- **Another sample rate.** The sound has the rate of the stream, and the output is opened with it.
- **A second look.** While no frame is found yet, bytes that look like a head make the decoder wait for the frame they promise. If there is none, the bytes up to its end are passed over, also when a real frame begins among them: the stream is found a frame later.
