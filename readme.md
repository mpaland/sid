# Sound Interface Driver library

[![Docs](https://img.shields.io/badge/docs-mpaland.github.io%2Fsid-f5a524)](https://mpaland.github.io/sid/)
[![Release](https://img.shields.io/github/v/tag/mpaland/sid?label=release&sort=semver)](https://github.com/mpaland/sid/tags)
[![CI](https://github.com/mpaland/sid/actions/workflows/ci.yml/badge.svg?branch=main)](https://github.com/mpaland/sid/actions/workflows/ci.yml)
[![CodeQL](https://github.com/mpaland/sid/actions/workflows/codeql.yml/badge.svg?branch=main)](https://github.com/mpaland/sid/actions/workflows/codeql.yml)
[![C++11](https://img.shields.io/badge/C%2B%2B-11-blue.svg?logo=cplusplus)](https://en.cppreference.com/w/cpp/11)
[![Header only](https://img.shields.io/badge/header--only-yes-brightgreen.svg)](#highlights)
[![No heap](https://img.shields.io/badge/heap-none-brightgreen.svg)](#highlights)
[![Compilers](<https://img.shields.io/badge/compilers-MSVC%20%7C%20GCC%20%7C%20Clang-informational.svg>)](.github/workflows/ci.yml)
[![Last commit](https://img.shields.io/github/last-commit/mpaland/sid.svg)](https://github.com/mpaland/sid/commits/main)
[![Stars](https://img.shields.io/github/stars/mpaland/sid.svg?style=social)](https://github.com/mpaland/sid/stargazers)
[![License: MIT](https://img.shields.io/badge/license-MIT-blue.svg)](LICENSE)

### Sound for embedded systems in the style of home computers of the 80s: beeps, melodies, synthesizer and a sequencer - header-only C++11, no float, no heap

**Website and documentation: [mpaland.github.io/sid](https://mpaland.github.io/sid/)** (listen to every example, with its code)

This library is a long standing one. Back in 2010 I was playing around with generic sound generation on embedded boards which should go a little further than putting a square wave on a beeper.
So the basics of this library where created. I looked at the famous "SID" chip of MOS used in the Commodore 64, which is able to produce rather cool sounds with minimum effort. Ideas of this part went in the `synth.h` module.
Simplicity first, so a tone generation should be rather easy like this:

```cpp
#include "sid/src/sid.h"

sid::output out(device);                        // the sound output of your platform
out.open(22050U);                               // sample rate, output on
sid::beep(out, 880U, 150U);                     // 880 Hz for 150 ms
sid::play(out, song);                           // a whole tune on four synthesizer voices
out.close();                                    // plays out, output off
```

Lately I needed an universal but simple sound library for making the turnkeyboard project audible and got back to my ancient SID sources.
I fix bugs some bugs, added test cases and some new modules like the sfx module.
And here we are:

## Highlights

- **Beeps and melodies** in one line: sine, square and triangle tones, melodies as arrays of notes
- **Recorded sound**: WAV files (PCM, 8 or 16 bit, mono or stereo) straight from memory or flash, with a tool that
  turns a file into a header
- **A synthesizer** with the building blocks of the sound chips of the 80s: sawtooth, pulse with variable width, triangle and noise - also combined - an envelope per voice, LFO for vibrato and pulse width modulation, arpeggio, glide, pitch sweeps, ring modulation, hard sync and a resonant low / band / high pass / notch filter
- **The 90s on top**: short recorded samples (drums, a voice, an instrument) as a waveform of the synthesizer, pitched by the key, through envelope and filter - and the effect units of that time: **chorus**, **delay** and **reverb**, with RAM you choose (3.5 KB for all three by default, half with 8 bit delay lines)
- **A sequencer** that plays songs written as patterns, the way the tunes of that time were made. A song is constant data: 46 seconds of four voice music take 3.3 KB of flash
- **Everything is a source**: tones, clips, the synthesizer and your own generators and effects all implement one function and are played the same way
- **Extensions**, each one header to include when it is needed: a mixer that plays several sources at once (music with sound effects), a level meter for a VU display or a bar of LEDs, a spectrum for a display of bars, both also for sound that comes from a decoder or a microphone, an **equalizer** of eight bands with profiles (pop, rock, jazz, a small speaker), effects (chorus, delay, reverb), ring tones as text (**RTTTL**), ready sound effects for games and devices, **a player for MOD files** and **a player for MIDI files** with the instruments of General MIDI as patches of the synthesizer
- **An MP3 decoder**, motemp3, in one header, an extension too: layer III of MPEG-1, 2 and 2.5 in integers only, with all it keeps in a buffer of 13.4 KB and less than 1 KB of stack - a clip from the flash or a radio station from the network, on a microcontroller without a floating point unit. How it works, how exact and how fast it is: the chapter [Inside the MP3 decoder](https://mpaland.github.io/sid/extensions/mp3-inside/) of the website
- **One small interface to port**: three functions (`start`, `write`, `stop`) connect the library to a DAC, a codec, an I2S or PDM output, a sound card or a file. Ready devices: WAV file, Windows sound output, raw PCM for a pipe
- **HEADER ONLY**, no module compilation; platform and CPU independent, NO dependencies, NO heap, NO `float`, no exceptions, no run time type information - clean C++11
- Small: the whole library is 4.3 KB of code on a Cortex-M4, the synthesizer needs 472 bytes of RAM ([footprint](#footprint))
- Band limited sawtooth and pulse waves, so high notes stay clean at the low sample rates of small outputs
- The same sound everywhere: integer arithmetic only, so nothing depends on the floating point of a platform - the MSVC and the GCC build write identical files
- Tested: the sound is measured in the tests (pitch, loudness, spectrum), built and run with MSVC, GCC and Clang and cross compiled for Cortex-M on every commit
- MIT license

## What is SID _not_?

SID is not an emulation of the MOS 6581 / 8580 "SID" chip of the Commodore 64 and cannot play `.sid` files. Those are programs for a 6502 CPU that write the registers of the chip; this lib has no registers. It is a synthesizer of its own with the same kind of building blocks and a similar kind of sound, made to be programmed directly:

|                                  | MOS SID chip                                                                | SID library                                                           |
| -------------------------------- | --------------------------------------------------------------------------- | --------------------------------------------------------------------- |
| Voices                           | 3                                                                           | 4 (`SID_VOICES`)                                                    |
| Waveforms                        | triangle, sawtooth, pulse, noise and their combinations                     | the same                                                              |
| Envelope                         | attack, decay, sustain, release in 16 fixed rates                           | the same four stages, times in ms                                     |
| Ring modulation, hard sync       | by the neighbouring voice                                                   | by the neighbouring voice, or by a second oscillator inside the voice |
| Filter                           | low, band, high pass and sums of them, resonance, one for all voices        | the same                                                              |
| Vibrato, arpeggio, glide, sweeps | not in the chip: the player routine rewrote the registers 50 times a second | built in, set in the patch                                            |
| Programming                      | 29 registers                                                                | `note_on()` / `note_off()` with a patch; songs as patterns        |
| Play recorded sound              | a trick with the volume register                                            | a regular PCM / WAV player, and samples as a waveform of a voice      |
| Effects                          | none                                                                        | chorus, delay, reverb (extension)                                     |
| Character                        | analogue filter with its distortion                                         | clean and band limited                                                |

SID is not a general audio framework either: one sample format (16 bit stereo), no resampling (the [mixer](#mixer-extension) adds sources of one sample rate; only the [samples](#samples) of the synthesizer play at the speed their key asks for), and of the compressed formats MP3 alone (the [MP3 decoder](#mp3-decoder-extension), an extension).

## Quick start

Take the [WAV file device](src/port/wav_file.h) to hear something without any sound hardware:

```cpp
#include "sid/src/sid.h"
#include "sid/src/port/wav_file.h"

// a bass: a sawtooth through the resonant low pass, which closes while the note sounds
static sid::patch make_bass()
{
  sid::patch p = { };
  p.wave       = sid::osc_saw;
  p.level      = 150U;
  p.attack     = 2U;        // [ms]
  p.decay      = 150U;
  p.sustain    = 200U;      // of 255
  p.release    = 200U;
  p.filter     = sid::filter_low;
  p.resonance  = 170U;
  p.cutoff     = 2200U;     // [Hz] when the note starts
  p.cutoff_end = 350U;      // where it moves to
  p.cutoff_ms  = 400U;      // in this time
  return p;
}

static const sid::patch patches[] = { make_bass() };

int main()
{
  sid::port::wav_file file("hello.wav");
  sid::output out(file);
  if (!out.open(22050U)) {
    return 1;
  }

  // a beep and a melody
  sid::beep(out, 880U, 150U);
  static const sid::note notes[] = { { sid::c5, 200U }, { sid::e5, 200U }, { sid::g5, 400U } };
  sid::play(out, notes, 3U, sid::wave_triangle);

  // a note on the synthesizer
  sid::synth synth(out.rate());
  synth.note_on(0U, patches[0], sid::key::a2);
  out.play(synth, 800U);                        // the synthesizer never ends: it is played for a time
  synth.note_off(0U);
  out.play(synth, 300U);

  out.close();
  return 0;
}
```

This is [examples/00_hello.cpp](examples/00_hello.cpp), which is built and run with every commit.

On Windows replace the device by `sid::port::win32` ([port/win32.h](src/port/win32.h)) and the same program plays on the sound output of the PC. On Linux and macOS write raw samples to stdout ([port/pcm_stream.h](src/port/pcm_stream.h)) and pipe them into `aplay`, `ffplay` or `sox`.

## Listen

The [examples](#examples) write WAV files. Build them, or download the artifact `sid-examples-wav` of the latest [CI run](https://github.com/mpaland/sid/actions/workflows/ci.yml):

```sh
cmake -S . -B build
cmake --build build --config Release
ctest --test-dir build -C Release           # runs the tests and every example: the WAV files are in build/examples/wav
```

Live:

```sh
build\examples\Release\sid_example_12_song.exe --play                           # Windows
build/examples/sid_example_12_song --stdout | aplay -f S16_LE -c 2 -r 22050     # Linux (ALSA)
build/examples/sid_example_12_song --stdout | ffplay -f s16le -ch_layout stereo -ar 22050 -nodisp -autoexit -
```

## Use it in your project

SID is header-only. The headers are included as `"sid/src/<name>.h"`.

**With CMake** - as a sub folder or fetched; the target `sid::sid` gives the include path whatever the folder is called:

```cmake
include(FetchContent)
FetchContent_Declare(sid GIT_REPOSITORY https://github.com/mpaland/sid.git GIT_TAG main)
FetchContent_MakeAvailable(sid)

target_link_libraries(app PRIVATE sid::sid)
```

**Without** - copy or clone the repository as a folder named `sid` into your project and put the folder above it on
the include path. Nothing to compile.

| Header                                | Content                                                                                                                                 |
| ------------------------------------- | --------------------------------------------------------------------------------------------------------------------------------------- |
| [`src/sid.h`](src/sid.h)             | all of the following in one include                                                                                                     |
| [`src/source.h`](src/source.h)       | `sid::source` (something that makes sound), `sid::device` (the output of the platform), `sid::output` (plays sources on a device) |
| [`src/tone.h`](src/tone.h)           | `sid::tone`, `sid::melody`, the note names `sid::c3` .. `sid::b6`, `sid::beep()`, `sid::play(out, notes, count)`            |
| [`src/wav.h`](src/wav.h)             | `sid::wav::parse()`: format and samples of a WAV file in memory                                                                       |
| [`src/player.h`](src/player.h)       | `sid::pcm` (recorded samples as a source), `sid::play_wav()`                                                                        |
| [`src/synth.h`](src/synth.h)         | `sid::synth`, `sid::patch`, `sid::recording` (a sample), the keys `sid::key::c1` .. `sid::key::b7`                              |
| [`src/sequencer.h`](src/sequencer.h) | `sid::sequencer`, `sid::song`, `sid::step`, `sid::slot`, `sid::play(out, song)`                                               |
| [`src/port/`](src/port)              | ready devices: `wav_file.h`, `win32.h`, `pcm_stream.h`, `turnkeyboard.h`                                                        |
| [`src/ext/mixer.h`](src/ext/mixer.h) | extension, not in `sid.h`: `sid::mixer<N>`, several sources at the same time                                                        |
| [`src/ext/meter.h`](src/ext/meter.h) | extension, not in `sid.h`: `sid::meter`, the level of a source or of given frames for a VU meter or a bar of LEDs: peak, held peak, RMS |
| [`src/ext/spectrum.h`](src/ext/spectrum.h) | extension, not in `sid.h`: `sid::spectrum_meter<>`, the spectrum of a source or of given frames in bands; `sid::spectrum<>`, the transform alone |
| [`src/ext/equalizer.h`](src/ext/equalizer.h) | extension, not in `sid.h`: `sid::equalizer`, eight bands for a source or for given frames, and the profiles `sid::eq::rock`, `sid::eq::small_speaker` ... |
| [`src/ext/fx.h`](src/ext/fx.h)       | extension, not in `sid.h`: `sid::chorus<>`, `sid::delay<>`, `sid::reverb<>`, effects around a source                                |
| [`src/ext/rtttl.h`](src/ext/rtttl.h) | extension, not in `sid.h`: `sid::rtttl::player`, ring tones as text (RTTTL), `sid::play_rtttl()`                                  |
| [`src/ext/sfx.h`](src/ext/sfx.h)     | extension, not in `sid.h`: `sid::sfx::player` and 13 ready sound effects, `sid::play_sfx()`                                       |
| [`src/ext/mod.h`](src/ext/mod.h)     | extension, not in `sid.h`: `sid::mod::player`, a player for MOD files (ProTracker, 4 channels), `sid::play_mod()`                 |
| [`src/ext/midi.h`](src/ext/midi.h)   | extension, not in `sid.h`: `sid::midi::player`, a player for MIDI files (format 0 and 1), `sid::midi::general`, `sid::play_midi()` |
| [`src/ext/motemp3.h`](src/ext/motemp3.h)     | extension, not in `sid.h`: `sid::motemp3::decoder`, an MP3 decoder for streams, `sid::motemp3::player` for files in memory, `sid::play_mp3()` |

## Sources and the output

Everything that makes sound is a **source**: one function, `render(stereo, frames)`, fills frames of two `std::int16_t` (left, right) when it is asked and returns fewer frames than asked for when the sound has ended.
The **output** plays sources on a device:

| `sid::output`          |                                                                                                                                                               |
| ------------------------ | ------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `open(sample_rate)`    | switches the device on. Open with another rate: the sound plays out first, then the device starts with the new rate. False if the device cannot make the rate |
| `play(source)`         | plays a source to its end; returns when all its frames are written (the device paces it)                                                                      |
| `play(source, ms)`     | plays a source for a time: for sources that never end (the synthesizer, a song that loops)                                                                    |
| `pause(ms)`            | silence                                                                                                                                                       |
| `set_volume(0 .. 255)` | volume of the device, false if it has none                                                                                                                    |
| `close()`              | lets the sound play out and switches the device off                                                                                                           |
| `rate()`, `dev()`    | the sample rate of the open output (0: not open), the device                                                                                                  |
| `frames()`             | frames written to the device since `open()`: the position of the sound. What is heard is behind it by what the device has not played yet                    |

A source is made for the sample rate of the output (`out.rate()`); nothing is resampled. A source of your own - a generator or an effect around another source - is a class with that one function, see [04_custom_source.cpp](examples/04_custom_source.cpp).

A module that changes or measures sound - the equalizer, an effect, a level meter - is a source around another source. So modules are **chained** by making each one with the one before it, and the output plays the last one:

```cpp
sid::motemp3::player music(ram, sizeof(ram), clip);     // makes the sound
sid::equalizer       tone(out.rate(), music);           // plays the player
sid::reverb<>        room(out.rate(), tone);            // plays the equalizer
sid::meter           vu(out.rate(), room);              // plays the reverb
out.play(vu);                                           // MP3 player -> equalizer -> reverb -> level meter -> output
```

[25_equalizer.cpp](examples/25_equalizer.cpp) is this chain. What can be a link, in which order, what a chain costs and how sound that no source plays goes the same way is a chapter of the website: [Chains of modules](https://mpaland.github.io/sid/library/chains/).

## Tones, melodies and recorded clips

```cpp
sid::beep(out, 440U, 400U, sid::wave_square, 64U);          // frequency [Hz], duration [ms], waveform, level 0 .. 255

static const sid::note fanfare[] = { { sid::g4, 140U }, { sid::c5, 140U }, { sid::e5, 140U }, { sid::g5, 280U }, { sid::rest, 60U } };
sid::play(out, fanfare, 5U, sid::wave_triangle, 160U);      // an array of { frequency, duration }

#include "clip.h"                                           // made by: python tools/wav2h.py clip.wav clip.h
sid::play_wav(out, clip, sizeof(clip));                     // opens the output with the sample rate of the file
```

Tones fade in and out over 4 ms, so they do not click. A frequency of half the sample rate or more is silent.
`sid::wav::parse()` reads RIFF / WAVE files with uncompressed PCM of 8 or 16 bit, mono or stereo; the samples are played from where they are, nothing is copied. `sid::pcm` is the source for samples without a file header.

## The synthesizer

`sid::synth` has `SID_VOICES` voices (4). `note_on(voice, patch, key)` starts a note, `note_off(voice)` lets it fade (its release). Keys count 12 per octave, `sid::key::a4` = 69 = 440 Hz. `bend(voice, offset)` bends the pitch of a voice the way the wheel of a keyboard does, in 1 / 256 of a semitone and up to two octaves; the bend stays until it is set again. What a note sounds like is a **patch** - a plain struct, so the instruments of a tune are constant data:

| Field                                     | Unit            | What it does                                                                                                                                                                                         |
| ----------------------------------------- | --------------- | ---------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| `wave`                                  |                 | `osc_saw`, `osc_pulse`, `osc_triangle`, `osc_noise` (the key is its colour); several combined with `\|` give the AND of their values, the trick of the chip of the 80s. `osc_sample`: the recording of `pcm` instead of an oscillator |
| `level`                                 | 0 .. 255        | loudness                                                                                                                                                                                             |
| `attack`, `decay`, `release`        | ms              | time to rise to full level, to fall to the sustain level, to fall to silence after `note_off` (the falling parts are exponential)                                                                  |
| `sustain`                               | 0 .. 255        | level while the note is held; 0: the note ends by itself (drums, plucks)                                                                                                                             |
| `pulse`                                 | 8 .. 248 of 256 | width of the pulse, 128 = square; narrower or wider (also by `pwm`) is limited to 8 or 248                                                                                                         |
| `pwm`                                   | 0 .. 127 of 256 | depth of the pulse width modulation by the LFO                                                                                                                                                       |
| `lfo_rate`                              | 0.1 Hz          | rate of the LFO (a triangle)                                                                                                                                                                         |
| `lfo_delay`                             | 10 ms           | time until the vibrato sets in                                                                                                                                                                       |
| `vibrato`                               | cents           | depth of the pitch modulation by the LFO, up to 2400                                                                                                                                                 |
| `sweep`                                 | semitones / s   | pitch slide while the note sounds, negative = down (drums, lasers)                                                                                                                                   |
| `glide`                                 | ms              | time to slide from the last note of the voice to this one                                                                                                                                            |
| `arp[2]`, `arp_ms`                    | semitones, ms   | arpeggio: the note, `arp[0]` and `arp[1]` semitones above it, each for `arp_ms` - a chord on one voice                                                                                         |
| `mod`                                   |                 | `mod_ring`, `mod_sync`: ring modulation / hard sync by a second oscillator of the voice; `mod_ring_voice`, `mod_sync_voice`: by the oscillator of the voice before (voice 0: the last voice) |
| `mod_pitch`                             | semitones       | pitch of the second oscillator (`mod_ring`) or of the audible one (`mod_sync`) relative to the note                                                                                              |
| `filter`                                |                 | `filter_off`, `filter_low`, `filter_band`, `filter_high`; several combined with `\|` are summed, `filter_low \| filter_high` is a notch                                                    |
| `resonance`                             | 0 .. 255        | emphasis at the cutoff                                                                                                                                                                               |
| `cutoff`, `cutoff_end`, `cutoff_ms` | Hz, Hz, ms      | the cutoff when the note starts, where it moves to, and in which time (0: it stays)                                                                                                                  |
| `pcm`                                   |                 | `osc_sample`: the recording the voice plays, see [samples](#samples); `nullptr` (the default) is silent                                                                                            |

Things to know:

- There is one filter for all voices that ask for it; the last note that uses it sets it. The cutoff can go up to a third of the sample rate.
- The mix of the voices is clipped, not wrapped: the levels of the patches of voices that sound together should add up to about 255. A pulse swings around its mean, so a narrow one reaches higher than its level.
- A voice that modulates the voice behind it (`mod_ring_voice`, `mod_sync_voice`) must play a note; with a patch of level 0 it is not heard itself.
- Sawtooth and pulse are band limited. Combined waveforms have plain edges and are not as clean on high notes.
- Envelope, LFO and pitch are computed once per millisecond, the oscillators and the filter per frame.
- The synthesizer is a source that never ends: play it with `out.play(synth, ms)` between your `note_on` calls.
  `note_on` / `note_off` come from the thread or task that plays.

The examples [05](examples/05_patches.cpp) to [09](examples/09_arpeggio_chords.cpp) and [11](examples/11_sound_effects.cpp) are a tour of patches: leads, basses, pads, drums, bells, filters, effects.

### Samples

The instruments of the 90s were recordings. A voice plays one instead of its oscillator when the patch has `wave = sid::osc_sample` and `pcm` points to a `sid::recording` - constant data, played from the flash where it is:

```cpp
static const std::uint8_t kick_samples[2205] = { ... };                 // 8 bit unsigned, mono
static const sid::recording kick = {
  kick_samples, 2205U,      // the samples and their number [frames]
  0U, 0U,                   // loop start and length [frames]; length 0: it plays once
  11025U,                   // sample rate of the recording [Hz]
  sid::key::c4,             // the key at which it plays as it was recorded
  8U                        // 8 bit unsigned or 16 bit signed (little endian), as in a WAV file
};

sid::patch p = { };
p.wave    = sid::osc_sample;
p.pcm     = &kick;
p.level   = 150U;
p.sustain = 255U;           // the note ends with the sample
synth.note_on(0U, p, sid::key::c4);
```

- **Pitch**: at the root key the recording plays as it was recorded, an octave higher twice as fast (and half as long). The frames are interpolated (linear). Vibrato, glide, sweep and the arpeggio move it like an oscillator.
- **Envelope and filter** work on it as on every voice; ring modulation too, hard sync does not.
- **Once or in a loop**: a recording without a loop ends the note after its last frame, and the voice is free. With a loop it plays the loop for as long as the note is held, then the release. A loop of one period is an instrument in a few bytes (a "single cycle" wave): the organ of [example 20](examples/20_nineties.cpp) is 64 bytes.
- **Parts**: a part of a longer recording is the same `data` from an offset with a shorter `length`, so several sounds can share one clip.
- **From a WAV file**: `sid::wav::parse()` gives `data`, `frames`, `rate` and `bits` of a mono file for a recording made at run time.
- The sequencer plays samples like any patch: drums as samples, the bass on an oscillator.

The `pcm` field is the last one of the patch, so an initializer of the fields before it gets `nullptr` for it; GCC and Clang with `-Wextra` ask for it to be written in a full aggregate initializer (`..., 0U, nullptr }`).

## The sequencer

A song is written the way the tunes of the 80s were, in **patterns**. A pattern is one bar for one voice: an array of steps `{ key, patch }`. A step starts a note, ends the running one (`sid::key::off`) or lets it go on (`sid::key::hold`). The **order** of the song has one row per bar and names, for every track, the pattern it plays and a transposition - so a bass line is written once and moved through the chords. Track n plays on voice n.

```cpp
#include "sid/src/sequencer.h"

// the instruments (the bass of the quick start), one pattern of four steps, and the order: the bar in A, then in F
static const sid::patch patches[] = { make_bass() };
static const sid::step  line[4]   = { { sid::key::a2, 0U }, { sid::key::hold, 0U }, { sid::key::a3, 0U }, { sid::key::off, 0U } };
static const sid::step* const patterns[] = { line };
static const sid::slot  order[]   = { { 0U, 0 }, { 0U, -4 } };
static const sid::song  tune      = { patches, patterns, order, 2U, 1U, 4U, 250U };     // 2 rows, 1 track, 4 steps of 250 ms

sid::play(out, tune);                           // the song from its first to its last row
```

For a product the patches are a constant table, so they need no RAM and no start-up code - see [10_drum_pattern.cpp](examples/10_drum_pattern.cpp).

The sequencer is a source: it ends after the last row, when the last notes have faded (`SID_SONG_TAIL_MS` at most). `sid::sequencer(rate, song, loops)` plays a song several times, with 0 loops for ever - played in slices of time with `out.play(sequencer, ms)`, the app can start notes of its own in between on the voices the song leaves free (`sequencer::voices()`): music with sound effects, see [13_loop_and_notes.cpp](examples/13_loop_and_notes.cpp). `row()` and `step()` tell where the song is (the step rendered last), `ended()` that its last step has started - for what shall follow the music: a display of the pattern, lights on the beat.

[`examples/data/make_invention13.py`](examples/data/make_invention13.py) shows how to turn written music into a song: it holds the notes of a two part invention by Bach in LilyPond notation, arranges them for four voices and writes the patterns.

## MOD player (extension)

[`src/ext/mod.h`](src/ext/mod.h) plays the music files of the Amiga: MOD files of ProTracker and its relatives with 4 channels and 31 samples (`M.K.`, `M!K!`, `FLT4`, `4CHN`). Like a WAV clip the file is played from where it is, in the flash or in RAM; nothing is copied. It is not part of `sid.h`, include it on its own:

```cpp
#include "sid/src/ext/mod.h"

sid::mod::info tune;
if (sid::mod::parse(file, size, tune) && out.open(22050U)) {      // false: no MOD file of 4 channels
  sid::mod::player music(out.rate(), tune);                       // a source; (rate, tune, loops, separation)
  out.play(music);                                                // or in slices: out.play(music, 100U)
}
sid::play_mod(out, file, size);                                   // the same in one line, on an open output
```

- **Effects**: `0` arpeggio, `1` / `2` portamento, `3` tone portamento, `4` vibrato, `5` / `6` those two with a volume slide, `9` sample offset, `A` volume slide, `B` position jump, `C` volume, `D` pattern break, `F` speed and tempo, `E1` / `E2` fine portamento, `EA` / `EB` fine volume slide, `EC` note cut, `ED` note delay. Others (tremolo, pattern loop, retrigger, ...) are ignored.
- **The end**: a song ends after its last position, or when it jumps back to a position that has played - the way most MOD files loop. `loops` plays it several times, 0 for ever; the sound fades out over 10 ms at the end.
- **Sound**: the samples are interpolated (linear); the channels are panned as on the Amiga (left, right, right, left), `separation` sets that from 0 (mono) to 255 (hard); 128 by default, easier on headphones. The mix never clips: two channels on a side are halved.
- `order()` and `row()` say where the song is, `mod::title()` and `mod::sample_of()` read the file for a display.
- A finetune other than 0 is computed, not taken from the 576 periods of ProTracker; a period can differ by 1 or 2 from its table (a few cents). Not supported: MOD files of 6, 8 or more channels and the old ones with 15 samples.

[14_mod_player.cpp](examples/14_mod_player.cpp) plays a file given on its command line (`--play` live on Windows); without one it plays a short tune it makes as a MOD file in memory.

## MIDI player (extension)

[`src/ext/midi.h`](src/ext/midi.h) plays Standard MIDI Files (`.mid`, format 0 and 1), the music files of the PCs and keyboards of the 90s. A MIDI file has no sound of its own, only the notes: the sound is that of the synthesizer. Like a MOD file it is played from where it is, in the flash or in RAM; nothing is copied. It is not part of `sid.h`, include it on its own:

```cpp
#define SID_VOICES 16U                                            // before the first include of sid, see "Voices"
#include "sid/src/ext/midi.h"

sid::midi::info tune;
if (sid::midi::parse(file, size, tune) && out.open(22050U)) {     // false: no MIDI file of format 0 or 1
  sid::midi::player music(out.rate(), tune);                      // a source; (rate, tune, loops, sounds)
  out.play(music);                                                // or in slices: out.play(music, 100U)
}
sid::play_midi(out, file, size);                                  // the same in one line, on an open output
```

- **Sounds**: a `sid::midi::bank` has a patch for the programs (the instruments) of General MIDI and a drum for the keys of the drum channel (10). The bank of the header, `sid::midi::general`, has 16 patches, one for each family of 8 programs - pianos, bells, organs, guitars, basses, strings, ensembles, brass, reeds, flutes, synth leads, pads and effects, plucked and percussive instruments, noises - and 8 drums for the 47 keys of the drum kit: 1 KB of constant data. A piece sounds the way a home computer would have played it. A bank of your own is a constant: its `count` patches are spread over the 128 programs, so there can be one for each, and patches of `osc_sample` make instruments of recordings.
- **Voices**: a MIDI file plays as many notes at a time as it likes, the synthesizer has `SID_VOICES`. When all are busy a new note takes the voice whose note has ended the longest time ago, else that of the oldest note. A file of a few parts is fine with the 4 voices of the default, most files want 8 to 16.
- **What is played**: notes with their velocity, programs, the pitch bend and its range (RPN 0), tempo changes and the controllers 1 (modulation: a vibrato), 7 (volume), 11 (expression), 64 (the pedal that holds notes), 120 and 123 (all notes off) and 121 (reset). The loudness goes by the square of velocity, volume and expression, as General MIDI asks for. The mix is that of the synthesizer: it is clipped when very many loud notes meet.
- **What is not**: pan (the synthesizer is mono), the sends to reverb and chorus (the [effects](#effects-extension) around the player are a room for all of it), aftertouch and system exclusive messages. Files of format 2 and files whose time is in frames per second (SMPTE) are refused by `parse()`.
- **Tracks**: of a file of format 1 the first `SID_MIDI_TRACKS` tracks (24) play, the tracks behind them are mute. A track takes 16 bytes of RAM: a product that plays its own files of format 0 sets it to 1. A file that is cut off or broken plays as far as it goes.
- **The end**: a song ends after its last event, when the last notes have faded (`SID_MIDI_TAIL_MS` at most). `loops` plays it several times, 0 for ever. `ticks()` says where the song is (`info::division` ticks are a quarter note), `ended()` that it is over.
- The player takes about 1.3 KB of RAM with the defaults: its synthesizer, the 16 channels and 24 tracks.

[22_midi_player.cpp](examples/22_midi_player.cpp) plays a file given on its command line (`--play` live on Windows) on 16 voices; without one it plays a short tune it makes as a MIDI file in memory.

## MP3 decoder (extension)

motemp3 ([`src/ext/motemp3.h`](src/ext/motemp3.h)) decodes MP3: layer III of MPEG-1, MPEG-2 and MPEG-2.5, that is every sample rate from 8000 to 48000 Hz and every bit rate, constant and variable, mono, stereo and joint stereo. It computes with integers only and has no memory of its own: all it keeps is in a buffer of `sid::motemp3::ram_size` bytes (13.4 KB) the application gives it, and it takes less than 1 KB of the stack. So a microcontroller without a floating point unit plays MP3: a clip from its flash, or a radio station from the network. It is not part of `sid.h`, include it on its own:

```cpp
#include "sid/src/ext/motemp3.h"

static std::uint8_t ram[sid::motemp3::ram_size];                  // the working memory of the decoder

sid::play_mp3(out, ram, sizeof(ram), jingle, sizeof(jingle));     // a file in the flash: opens the output with its rate, plays it

sid::motemp3::info clip;
if (sid::motemp3::parse(jingle, sizeof(jingle), clip) && out.open(clip.rate)) {     // false: no MP3 frame in it
  sid::motemp3::player music(ram, sizeof(ram), clip);             // a source; (ram, size, clip, loops)
  out.play(music);                                                // or in slices, or in a mixer with other sources
}
```

A stream has no end and comes in pieces. `sid::motemp3::decoder` takes the bytes as they come and gives the sound frame by frame:

```cpp
sid::motemp3::decoder mp3(ram, sizeof(ram));
std::int16_t          block[sid::motemp3::frames_max * 2U];       // a frame of the stream is 1152 frames of sound at most
for (;;) {
  const std::size_t frames = mp3.read(block, sid::motemp3::frames_max);
  if (frames != 0U) {
    play(block, frames, mp3.rate());                              // the sound: L, R, L, R ...
  }
  else {
    have -= mp3.write(bytes, have);                               // it wants more of the stream (and move the rest up)
  }
}
```

| `sid::motemp3::decoder`          |                                                                                                              |
| -------------------------------- | ------------------------------------------------------------------------------------------------------------ |
| `decoder(ram, size)`             | a decoder in the memory of the application; `ok()` is false when that is smaller than `motemp3::ram_size`     |
| `write(data, size)`              | takes bytes of the stream, in pieces of any size, and returns how many: fewer than given (also 0) when a frame is complete |
| `read(stereo, frames)`           | gives the sound of that frame, in parts of any size; fewer frames than wanted (also 0): `write()` again    |
| `end()`                          | no more bytes will come: the last frame, which has no frame behind it, is played. What is given later is a new stream |
| `reset()`                        | a new stream begins: the next station, the next file                                                         |
| `rate()`, `channels()`, `kbps()` | of the sound `read()` gave last; 0 before the first frame                                                  |
| `skipped()`                      | bytes of the stream that were no part of a frame: the measure of a bad connection                            |

- **It finds the frames by itself**: it passes over an ID3 tag at the begin (up to 1 MB), over the frame with the name of the encoder (Xing, Info) and over anything that is no frame, and it starts again behind damage. A frame with a wrong check sum (CRC) is not played. No stream, however broken, makes it read or write outside its buffers: the tests give it a thousand damaged streams and plain noise.
- **The sound** is always 16 bit stereo, a mono stream has the same sound left and right. Its sample rate is the one of the stream - nothing is resampled, so the output is opened with `rate()` (a radio) or `info::rate` (a clip).
- **Exact**: every sample is within one step of the reference decoder of the standard, on all its test streams ([`test/vectors`](test/vectors/readme.md)); [`tools/mp3_conformance.py`](tools/mp3_conformance.py) measures that. The standard calls it fully accurate.
- **Small and fast**: 19.1 KB of code and tables on a Cortex-M4. On a RISC-V core without a floating point unit (RV32IMAC, as an ESP32-C6) a second of stereo sound at 128 kbit/s takes 13 million instructions, about 8 % of that core at 160 MHz (counted in an emulator, not yet timed on a board).
- **One arithmetic**: the decoder computes the same on every processor, and every compiler gives the same samples. Nothing in it is written for a PC, which is there for the tests: what passes on it is what a microcontroller computes.
- **Not decoded**: layer I and II and the free format (a bit rate that is not in the table). The texts of the tags are not read, there is no seeking, and what an encoder adds at the begin and the end of a file is played as it is: a clip is some hundredths of a second longer than its WAV file, with the delay of the decoder (529 frames) in front.
- `write()`, `read()` and `end()` are called from one task. The buffer is free for something else when no decoder is in use.
- **Making a clip**: any encoder does - LAME, ffmpeg. [`tools/mp3_encode.py`](tools/mp3_encode.py) is a small one in Python for where none is installed: a WAV file to an MP3 file, or to a header with a byte array.

[24_mp3.cpp](examples/24_mp3.cpp) plays a jingle of 26 KB that is in the program; with a file on its command line it decodes that file in pieces, as a radio does (`--play` live on Windows).

**How it works inside** - the way of a frame, what the 13.4 KB are, the tables, the measurements of accuracy, speed and memory, and how it is tested - is a chapter of the website: [Inside the MP3 decoder](https://mpaland.github.io/sid/extensions/mp3-inside/).

## Mixer (extension)

The output plays one source after the other. [`src/ext/mixer.h`](src/ext/mixer.h) is a source that plays several at the same time, each with its level: music with sound effects, a clip with a tone on top.

```cpp
#include "sid/src/ext/mixer.h"

sid::sequencer music(out.rate(), tune, 0U);     // loops for ever
sid::tone      beep(out.rate());
sid::mixer<2>  mix;                             // up to 2 inputs
mix.add(music, 160U);                           // level 0 .. 255 (255: the source as it is)
for (;;) {
  if (button()) {
    beep.set(880U, 100U);
    mix.add(beep);                              // over the music; it leaves the mixer when it has ended
  }
  out.play(mix, 20U);
}
```

| `sid::mixer<N>`                 |                                                                                                                                       |
| --------------------------------- | ------------------------------------------------------------------------------------------------------------------------------------- |
| `add(source, level)`            | the source plays from now on. False if all N inputs are taken. A source that is an input already goes on as it is, with the new level |
| `remove(source)`, `clear()`   | takes it out, or all of them                                                                                                          |
| `set_level(source, level)`      | the level of an input, also while it plays: a fade, music that goes quiet for a message                                               |
| `playing(source)`, `inputs()` | true while the source is an input; the number of inputs                                                                               |

- **The end**: an input that has ended is taken out, so its place is free again. The mixer ends when its last input has ended. `sid::mixer<N> mix(true)` never ends: it plays silence while it has no input, for the loop of an app that adds a sound when something happens.
- **Levels**: the sum is clipped, not wrapped. The levels of inputs that are loud together should add up to about 255.
- The mixer does not own its inputs: a source must stay valid while it is an input. All inputs are made for the sample rate of the output. No heap: a mixer is N pointers and levels, `render()` needs `SID_CHUNK_FRAMES * 4` bytes of stack.

[17_mixer.cpp](examples/17_mixer.cpp) is a scene of a game: a song in the background, sound effects, and a ring tone for which the music goes quiet.

## Level meter (extension)

One sample says nothing about how loud the sound is: it swings around zero. [`src/ext/meter.h`](src/ext/meter.h) keeps the level of each channel: the peak, which rises at once and falls slowly - what a VU meter or a bar of LEDs shows -, the highest peak, which stays for a while, and the RMS level. As a source around another source it is played in place of that source and passes the sound on as it is:

```cpp
#include "sid/src/ext/meter.h"

sid::mixer<3>  mix(true);                       // or any other source: a song, a MOD player, the synthesizer
sid::meter     vu(out.rate(), mix);             // plays the mixer and measures it
for (;;) {
  out.play(vu, 20U);                            // the meter is played, not the mixer
  leds_left((vu.left() * 10U) / 255U);          // 10 LEDs per channel, the last one is on at full scale
  leds_right((vu.right() * 10U) / 255U);
}
```

Sound that no source plays - the blocks of an MP3 decoder, the frames of a microphone - is given to a meter without a source:

```cpp
sid::meter vu(44100U);                          // no source
for (;;) {
  const std::size_t frames = decoder.next(block);     // stereo frames from anywhere
  vu.add(block, frames);                        // measured; the time of the meter goes on by them
  dac.write(block, frames);
  show_db(vu.level_db10(sid::meter_rms));       // tenths of dBFS: -960 .. 0
}
```

| `sid::meter`                                       |                                                                                                        |
| -------------------------------------------------- | ------------------------------------------------------------------------------------------------------ |
| `meter(rate, source, scale)`                       | a meter around the source; the scale is `sid::meter_log` if none is given                              |
| `meter(rate, scale)`                               | a meter without a source                                                                               |
| `add(stereo, frames)`                              | measure frames: the way of the sound into a meter without a source                                     |
| `left()`, `right()`, `level()`                     | the level of a channel, or the higher one of both: 0 .. 255 (full scale)                               |
| `left_db10()`, `right_db10()`, `level_db10()`      | the same in tenths of dBFS, whatever the scale is: `sid::meter_floor` (-960) .. 0 (full scale)         |
| `left(what)` and the other five                    | what is read: `sid::meter_peak` (if nothing is given), `sid::meter_rms` or `sid::meter_held`           |
| `clipped()`, `left_clipped()`, `right_clipped()`   | a sample was at full scale: true as long as the held peak stays                                        |
| `set_scale(scale)`, `scale()`                      | the switch between `sid::meter_log` and `sid::meter_linear`, also while it plays                       |
| `set_range(dB)`                                    | what the logarithmic scale shows: 48 dB by default, 1 .. 96                                            |
| `set_fall(ms)`                                     | the time in which the level falls by 20 dB: 300 ms by default, 0 = no fall                             |
| `set_hold(ms)`                                     | the time the held peak stays before it falls: 1500 ms by default, 0 = it is the level                  |
| `set_average(ms)`                                  | the time the RMS level is the mean of: 50 ms by default, 0 = the last frames                           |
| `reset()`                                          | all levels are 0                                                                                       |

- **Logarithmic** (`sid::meter_log`): the level is in decibels, as the ear hears. 255 is full scale and 0 is the range below it, so every step is the same number of decibels: with 48 dB and 8 LEDs, 6 dB per LED. Quiet sound and the tail of a note are seen as long as they are heard.
- **Linear** (`sid::meter_linear`): the level is the amplitude, half of it reads 128. Only loud sound moves the bar - right for a light that pulses with the beat.
  | amplitude  |        | linear | logarithmic, 48 dB |
  | ---------- | ------ | ------ | ------------------ |
  | full scale | 0 dB   | 255    | 255                |
  | 1/2        | -6 dB  | 128    | 223                |
  | 1/4        | -12 dB | 64     | 191                |
  | 1/16       | -24 dB | 16     | 127                |
  | 1/256      | -48 dB | 1      | 0                  |
- **Peak, held peak and RMS** are measured all the time, the reading picks one. The peak is what a bar shows. The held peak is the mark above the bar: the highest peak stays for the time of `set_hold()`, then it falls as fast as the level does; `clipped()` is true as long as a sample at full scale is held. The RMS level is the mean power of the last milliseconds, the loudness: for a sine it is 3 dB below the peak.
- **Decibels**: the functions with `_db10` read tenths of dBFS, -60 for half the amplitude, for a display with figures or a scale of its own. They do not depend on the scale and the range of the meter.
- **The switch**: both scales read 0 .. 255 from the same measurement. `set_scale()` changes how the level is read, at once and without a new frame, so what shows the level stays the same.
- **Reading**: `left()`, `right()` and `level()` do not change the level, so it is read at the pace of the display, and no peak between two readings is lost. When the source has ended, the level is 0.
- **Timing**: the meter sees the frames when they are written, so the level is ahead of the sound by what the device buffers - a few milliseconds on a DAC, more on a PC.
- **Without a source** time passes for the meter with the frames it is given: when no frames come, the level stays; `reset()` sets it to 0.
- It is the level of the source: the volume of the device (`set_volume`) comes after it. The meter does not own its source, which must stay valid while the meter plays. No heap: a meter is 72 bytes.

[18_meter.cpp](examples/18_meter.cpp) plays sound effects through a meter and prints the level as a bar in both scales.

## Spectrum (extension)

The level meter says how loud the sound is, [`src/ext/spectrum.h`](src/ext/spectrum.h) says where it is: how much of it there is at each frequency - the bars that dance on a hi-fi, or a waterfall. The last samples get a Hann window and are transformed (FFT) in integers. `sid::spectrum_meter<>` gets the sound the way the level meter does: as a source around another source, or without a source by `add()`.

```cpp
#include "sid/src/ext/spectrum.h"

sid::sequencer        music(out.rate(), song, 0U);
sid::spectrum_meter<> bars(out.rate(), music);  // plays the song and keeps its last 1024 samples
for (;;) {
  out.play(bars, 40U);                          // the meter is played, not the song
  bars.update();                                // the transform, done when the picture is shown
  for (std::size_t i = 0U; i < 16U; ++i) {
    show_bar(i, (bars.band(i, 16U) * 8U) / 255U);     // 16 bars of 8 LEDs between 60 Hz and 12 kHz
  }
}
```

| `sid::spectrum_meter<Stages>`             |                                                                                                  |
| ----------------------------------------- | ------------------------------------------------------------------------------------------------ |
| `spectrum_meter(rate, source)`            | a meter around the source                                                                        |
| `spectrum_meter(rate)`                    | a meter without a source                                                                         |
| `add(stereo, frames)`                     | take frames: the way of the sound into a meter without a source                                  |
| `update()`                                | transform the last samples: the levels are those of the sound up to now                          |
| `band(index, count)`                      | the level of band `index` when `count` bands share the span: 0 .. 255 (full scale)               |
| `band_db10(index, count)`                 | the same in tenths of dBFS: `sid::meter_floor` (-960) .. 0 (full scale)                          |
| `set_span(low, high)`                     | the frequencies the bands share [Hz]: 60 .. 12000 by default                                     |
| `set_range(dB)`                           | what 0 .. 255 shows: 48 dB by default, 1 .. 96                                                   |
| `analysis()`                              | the `sid::spectrum<Stages>` in it, for the single lines                                          |
| `reset()`                                 | the sound is forgotten, all levels are the lowest                                                |

- **Bands** share the span evenly by octaves, as the ear hears: every band is the same step in pitch. A band reads its strongest line. A line is as wide as the sample rate divided by the size of the block (21.5 Hz at 22050 Hz and 1024 samples), so the lowest bands of a fine picture share their lines.
- **Levels**: a sine of full scale reads 0 dBFS and 255, as with the level meter; between two lines it reads up to 1.5 dB less. The left and the right channel are mixed.
- **A new picture with every `update()`**: the levels do not fall by themselves. Bars that fall slowly and peaks that stay are a matter of what shows them.
- **The size of the block** is the template parameter, as a power of 2: `sid::spectrum_meter<>` takes 1024 samples (10 KB of RAM), `sid::spectrum_meter<8>` 256 samples (2.6 KB) with lines four times as wide - enough for a few bars. 16 .. 4096 samples are possible.
- **The work** is in `update()`, not in what plays the sound: call it when the picture is drawn. It is called from the task that plays or gives the frames; with two tasks the application keeps `update()` and `add()` apart by its lock.

`sid::spectrum<Stages>` is the transform alone, for an application that holds the samples itself (8 KB of RAM at 1024 samples, 8 bytes per sample):

| `sid::spectrum<Stages>`                               |                                                                                      |
| ----------------------------------------------------- | ------------------------------------------------------------------------------------ |
| `run(samples)`, `run(ring, first)`                    | transform `size` samples of one channel; `first` is the oldest sample of a ring      |
| `line(index)`, `line_db10(index)`                     | the level of a line, 1 .. `lines` - 1                                                |
| `band(low, high, rate)`, `band_db10(low, high, rate)` | the level of a range of frequencies [Hz] at a sample rate                            |
| `edge(index, count, low, high)`                       | the frequency where band `index` of `count` begins: the bands share `low` .. `high`  |
| `set_range(dB)`, `reset()`                            | as above                                                                             |

[23_spectrum.cpp](examples/23_spectrum.cpp) plays a bass that walks up three octaves through a level meter and a spectrum, and prints the bands as a waterfall of text.

## Equalizer (extension)

The row of sliders of a hi-fi, and its switch for pop, rock and jazz: [`src/ext/equalizer.h`](src/ext/equalizer.h) lifts and lowers eight bands, an octave apart from 63 Hz to 8 kHz, by up to 12 dB each. A profile sets all of them at once - the taste of a genre, or the sound for what the board drives: a small speaker, a piezo. Like the level meter the equalizer is a source around another source, one more link of a [chain](#sources-and-the-output):

```cpp
#include "sid/src/ext/equalizer.h"

sid::motemp3::player music(ram, sizeof(ram), clip);     // or any other source: a song, a MOD player, a mixer
sid::equalizer       tone(out.rate(), music);           // plays the player
tone.set(sid::eq::rock);                                // a profile
tone.set_band(0U, 60);                                  // a slider: 63 Hz at +6 dB
out.play(tone);                                         // the equalizer is played, not the player
```

Sound that no source plays - the blocks of an MP3 stream - goes through an equalizer without a source, which changes the frames in place:

```cpp
sid::equalizer tone(44100U);                            // no source
tone.set(sid::eq::small_speaker);
for (;;) {
  const std::size_t frames = mp3.read(block, sid::motemp3::frames_max);
  if ((frames != 0U) && (mp3.rate() != tone.rate())) {
    tone.set_rate(mp3.rate());                          // the stream says its sample rate
  }
  tone.process(block, frames);                          // the same frames, changed
  dac.write(block, frames);
}
```

| `sid::equalizer`                         |                                                                                             |
| ---------------------------------------- | ------------------------------------------------------------------------------------------- |
| `equalizer(rate, source)`                | an equalizer around the source; all bands are at 0 dB                                       |
| `equalizer(rate)`                        | an equalizer without a source                                                               |
| `process(stereo, frames)`                | change frames in place: the way of the sound through an equalizer without a source          |
| `set(profile)`                           | a profile: the eight gains and the preamp at once                                           |
| `set_band(index, gain)`, `band(index)`   | the gain of band 0 (63 Hz) .. 7 (8 kHz) in tenths of dB: -120 .. 120, 0 = the band is off   |
| `set_preamp(gain)`, `preamp()`           | the gain in front of the bands in tenths of dB: -120 .. 120                                 |
| `frequency(index)`                       | the frequency of a band [Hz], for what shows the sliders                                    |
| `available(index)`                       | false for a band the sample rate has no room for                                            |
| `set_bypass(on)`, `bypass()`             | the sound as it is, for a comparison; what is set stays                                     |
| `set_rate(rate)`, `rate()`               | another sample rate: the next stream of a radio                                             |
| `clear()`                                | the filters are silent                                                                      |

The profiles, gains in dB:

| `sid::eq::`     |  63 | 125 | 250 | 500 |  1k |  2k |  4k |  8k | Preamp |                                                    |
| --------------- | --: | --: | --: | --: | --: | --: | --: | --: | -----: | -------------------------------------------------- |
| `flat`          |   0 |   0 |   0 |   0 |   0 |   0 |   0 |   0 |      0 | nothing is changed                                 |
| `clean`         |   0 |  -1 |  -3 |  -2 |   0 |   2 |   3 |   2 |   -4.0 | less mud, more presence                            |
| `bass`          |   6 |   5 |   2 |   0 |   0 |   0 |   0 |   0 |   -7.5 |                                                    |
| `treble`        |   0 |   0 |   0 |   0 |   0 |   2 |   4 |   6 |   -6.5 |                                                    |
| `loudness`      |   6 |   4 |   1 |   0 |  -1 |   0 |   2 |   5 |   -6.5 | bass and treble for quiet listening                |
| `vocal`         |  -6 |  -3 |   0 |   2 |   4 |   4 |   2 |  -1 |   -5.0 | speech and song in front                           |
| `pop`           |  -1 |   1 |   3 |   4 |   3 |   1 |  -1 |  -1 |   -5.0 |                                                    |
| `rock`          |   5 |   3 |  -1 |  -3 |  -1 |   2 |   4 |   5 |   -6.0 |                                                    |
| `jazz`          |   4 |   3 |   1 |   2 |  -2 |  -1 |   1 |   3 |   -4.5 |                                                    |
| `classic`       |   4 |   3 |   2 |   0 |  -1 |   0 |   2 |   3 |   -5.0 |                                                    |
| `dance`         |   7 |   5 |   2 |   0 |   0 |  -2 |   1 |   4 |   -8.0 |                                                    |
| `small_speaker` | -12 |  -6 |   3 |   2 |   0 |   2 |   3 |   1 |   -4.0 | no bass it cannot play, more of what it can        |
| `piezo`         | -12 | -12 |  -6 |   0 |   2 |  -3 |  -4 |   0 |   -1.5 | a piezo disc, a speaker of 15 mm: its peak is tamed |
| `headphones`    |   3 |   2 |   0 |   0 |   0 |   1 |   2 |   3 |   -3.5 |                                                    |

- **A profile** is 9 bytes of constant data, and only the profiles a program uses get into it. One of your own is a `sid::eq::profile` with its gains in tenths of dB: `static const sid::eq::profile mine = { { 30, 20, 0, 0, 0, 0, 10, 20 }, -30 };`
- **The profiles as a list**, for a menu or for a setting that is kept by number or by name: `sid::eq::profiles` is their number, `sid::eq::get(index)` a profile in the order of the table, `sid::eq::name(index)` its name as it is written there (`"small_speaker"`) and `sid::eq::find(name)` its place, which is `sid::eq::profiles` if no profile has this name. So `tone.set(sid::eq::get(sid::eq::find("rock")));` sets what `tone.set(sid::eq::rock);` sets, and a place the list does not have is `flat`. The list is a copy of all profiles, 322 bytes with the names, and only in a program that uses it. Use it rather than a table of pointers to the profiles: every source file has its own constants, so such a table in a function of a header is not the same in every file and may not link.
- **The bands**: 125 Hz to 4 kHz are bells one octave wide - the gain of the band at its frequency, 2 of 12 dB an octave away, less than 1 dB two octaves away. The band of 63 Hz is a low shelf: it moves all that is below it too. The band of 8 kHz is a high shelf that begins at 4.8 kHz and moves all that is above. Bands next to each other add up: all bands at +6 dB are 6 to 9 dB.
- **Preamp and clipping**: a lifted band makes the sound louder, and sound that is at full scale already has no room for that. So the preamp of a profile is as far below 0 dB as its highest lift is above: sound of full scale stays below full scale, and a profile that lifts is quieter than flat. What goes over full scale is clipped, not wrapped. `set_preamp()` after `set()` trades that room for loudness.
- **A change while the sound plays** is made in steps of 0.2 dB per 64 frames, 12 dB in 87 ms at 44.1 kHz: nothing clicks. Before the first frame, and after `clear()` and `set_rate()`, what is set plays at once.
- **Flat costs nothing**: a band at 0 dB is not computed, and with all bands and the preamp at 0 dB the frames pass bit for bit.
- **Sample rates**: the filters are computed for the sample rate, any one - an MP3 stream has 8000 to 48000 Hz. A band whose filter is above 0.4 of the rate is off: at 8000 Hz the bands of 4 and 8 kHz, at 11025 Hz the one of 8 kHz.
- **Exact**: the tests compare every sample with the same filters in floating point. What differs is the rounding of the output, 0.3 steps of a sample (RMS), also for sound of -60 dB at 63 Hz and 48 kHz, where a filter in integers has the most to lose. The gains are right to 0.01 dB, and silence comes out as silence.
- **Small**: 5.8 KB of code on a Cortex-M0, 5.0 KB on a Cortex-M4, 384 bytes of RAM, 0.7 KB of stack. Integer only, no heap.
- **The work**: per band and sample three multiplications of 32 x 32 bit of which the upper half is used - one instruction on RISC-V (`mulh`) and on ARM from the Cortex-M3 on (`smull`) - in a loop of its own for every kind of band, which is where the code goes. On RV32IMAC, as an ESP32-C6, a band takes 1.2 million instructions for a second of stereo sound at 44.1 kHz and all eight take 11.9 million, about 7 % of that core at 160 MHz and less than the MP3 decoder in front of it; half of it at 22050 Hz (counted in an emulator as for the MP3 decoder, not yet timed on a board). A Cortex-M0 has no such multiplication and calls the compiler library for each: there the equalizer is for a few bands at a low sample rate.
- The equalizer does not own its source, which must stay valid while the equalizer plays. Its functions are called from the task that plays.

[25_equalizer.cpp](examples/25_equalizer.cpp) plays an MP3 jingle through a chain of equalizer, reverb and level meter, with another profile in every round, then moves a lifted band from 63 Hz up to 8 kHz.

## Effects (extension)

The sound of the 90s came out of effect units. [`src/ext/fx.h`](src/ext/fx.h) has the three that were on every record: a chorus, a delay and a reverb. Each is a source around another source, like the level meter, and effects are chained by putting one around the other:

```cpp
#include "sid/src/ext/fx.h"

sid::sequencer   music(out.rate(), song, 0U);
sid::chorus<>    wide(out.rate(), music);       // the defaults: 512 bytes
sid::delay<>     echo(out.rate(), wide);        // 2 KB
sid::reverb<>    room(out.rate(), echo);        // 1 KB
echo.set_time(125U);                            // [ms]
room.set_mix(255U, 96U);                        // the source as it is, the room quieter
out.play(room, 20U);                            // the last effect of the chain is played
```

| Effect | What it does | Settings |
| --- | --- | --- |
| `sid::chorus<Frames, Sample>` | two copies of the sound, delayed by a time that moves, one left and one right: a mono synthesizer becomes wide. With a short delay and feedback it is a **flanger** | `set_rate(0.1 Hz)`, `set_delay(base, depth)` [0.1 ms], `set_feedback(-127 .. 127)` |
| `sid::delay<Frames, Sample>` | echoes that fade, each one darker than the one before; **ping-pong** sends them from left to right and back | `set_time(ms)`, `set_feedback(0 .. 255)`, `set_damping(0 .. 255)`, `set_pingpong(bool)` |
| `sid::reverb<Frames, Sample>` | a room: four combs and two allpasses (Schroeder, Moorer), left and right two rooms of the same size | `set_size(0 .. 255)`, `set_damping(0 .. 255)` |
| all of them | the mix of the source and the effect | `set_mix(dry, wet)`, 0 .. 255 each; `clear()` silences the lines |

**The RAM** of an effect is inside the object, so it is where the object is: static, on the stack, a member. `Frames` is the length of its line, `Sample` what one value takes:

| | default `Frames` | RAM | at 22050 Hz |
| --- | --- | --- | --- |
| `chorus<>` | `SID_CHORUS_FRAMES` 256 | 512 bytes | a delay of up to 11 ms |
| `delay<>` | `SID_DELAY_FRAMES` 1024 | 2 KB | echoes of up to 92 ms, 46 ms with ping-pong |
| `reverb<>` | `SID_REVERB_FRAMES` 512 | 1 KB | a small room; more frames make a larger one |

- **Sizes**: give the template a size (`sid::delay<4096>`: 371 ms in 8 KB), or define the defaults for all objects of a program (`-DSID_DELAY_FRAMES=2048`). An effect object needs 64 (chorus, delay) to 160 bytes (reverb) more than its line.
- **8 bit lines**: `sid::delay<2048, std::int8_t>` keeps the upper byte of each value - half the RAM for the same time, with the grain and the hiss of the samplers of the 90s. A value that goes round in a feedback is cut towards zero, so the echoes and the room still fade to silence.
- **Half rate**: delay and reverb keep every second frame (the mean of the two), which doubles their time for the same RAM. Their sound reaches up to a quarter of the sample rate (5.5 kHz at 22050 Hz): dark, like tape echoes and the units of that time. The chorus keeps every frame.
- **Stereo**: the input of an effect is the mean of left and right, its output is stereo. The sum of the source and the effect is clipped, not wrapped: leave headroom (`set_mix(200U, 90U)`) when the source is loud.
- **The end**: when the source ends, the effect plays on until it has faded (at most `SID_FX_TAIL_MS`, 4 s), then it ends too. Around a source that never ends (the synthesizer, a song that loops) it never ends.
- An effect does not own its source, which must stay valid while the effect plays. Integer only, no heap; per frame a few multiplications, the delay and the reverb do half their work only every second frame.

[20_nineties.cpp](examples/20_nineties.cpp) plays a song with sampled drums and an organ of 64 bytes, first as it is, then through chorus, an 8 bit delay and a reverb. [21_board.cpp](examples/21_board.cpp) is the small one, written as the firmware of a board: trance pop of the late 90s where no voice is an oscillator - an FM electric piano on the hook, an FM bass on the off beats, supersaw pads and the drums of a drum machine as 13.3 KB of samples, eight voices, chorus and reverb - in 3.6 KB of RAM.

## Ring tones: RTTTL (extension)

[`src/ext/rtttl.h`](src/ext/rtttl.h) plays RTTTL, the ring tones of the mobile phones of the 90s. A tune is one line of text - a string constant, and thousands of them can be found. It is played from where it is; no table of notes is made.

```cpp
#include "sid/src/ext/rtttl.h"

sid::play_rtttl(out, "scale:d=4,o=5,b=120:c,d,e,f,g,a,b,2c6", sid::wave_square);     // on an open output

sid::rtttl::info tune;
if (sid::rtttl::parse(text, tune)) {                    // false: no RTTTL
  sid::rtttl::player music(out.rate(), tune);           // a source; (rate, tune, loops, wave, level)
  out.play(music);
}
```

- **The text**: `name:defaults:notes`. The defaults are `d` (duration: 1, 2, 4, 8, 16 or 32 for a whole note to a 32nd), `o` (octave, a4 is 440 Hz) and `b` (beats per minute, a beat is a quarter note); what is not given is 4, 6 and 63. A note is `[duration] note [#] [.] [octave]`: `8c#6` is an eighth of c sharp in octave 6, `p` is a pause, a dot makes a note half as long again. Upper and lower case are the same, blanks are skipped.
- An entry that is no note is left out; a text without the two colons or with a default that is none is refused by `parse()`. The standard has the octaves 4 to 7, the player takes 0 to 9.
- The notes are those of `sid::tone`: a tune sounds as a sine, square or triangle wave. `loops` plays it several times, 0 for ever (a ring until somebody answers).
- `rtttl::length(tune)` is its duration in ms, `tune.name` and `tune.name_length` its name for a display. The parts of a ms of the notes are carried on, so a tune is as long as its notes say.

[15_rtttl.cpp](examples/15_rtttl.cpp) plays three pieces written as RTTTL.

## Sound effects (extension)

[`src/ext/sfx.h`](src/ext/sfx.h) has the sounds a device and a game need, ready to play. An effect is a patch of the synthesizer and up to four notes of it: 50 bytes of constant data, no samples. Only the effects a program uses get into it.

| For              | Effects (`sid::sfx::`)                                                               |
| ---------------- | -------------------------------------------------------------------------------------- |
| a user interface | `click`, `blip`, `confirm`, `error`, `alarm`                                 |
| a game           | `coin`, `jump`, `laser`, `hit`, `explosion`, `power_up`, `win`, `lose` |

```cpp
#include "sid/src/ext/sfx.h"

sid::play_sfx(out, sid::sfx::confirm);          // one effect to its end, on an open output

sid::sfx::player fx(out.rate());                // a source: up to SID_VOICES (4) effects at the same time
fx.play(sid::sfx::coin);
fx.play(sid::sfx::laser, -5);                   // five semitones lower
out.play(fx, 20U);                              // in the loop of the app - or the player is an input of a mixer
```

- The player is a source that never ends, like the synthesizer it contains: it is silent when nothing plays, and `silent()` says so. `stop()` ends all effects.
- A new effect takes a voice without an effect; when all are busy, the oldest effect ends for it.
- Each effect reaches about half of full scale, so two of them, or one over music, fit without clipping.
- An effect of your own is one more constant - a patch and its notes `{ key, ms }`:
  `static const sid::sfx::effect chime = { bell, { { sid::key::e5, 350U }, { sid::key::c5, 900U } } };`

[16_sfx.cpp](examples/16_sfx.cpp) plays every effect, then several at once. How such patches are made is shown in [11_sound_effects.cpp](examples/11_sound_effects.cpp).

## Porting: the device

The only thing sid needs from a platform is a `sid::device`:

```cpp
class my_output : public sid::device
{
public:
  virtual bool start(std::uint32_t sample_rate);                        // output on; false: no output, or it cannot make the rate
  virtual bool write(const std::int16_t* stereo, std::size_t frames);   // take frames (L, R, L, R ...); wait while the output is full
  virtual void stop();                                                  // let the sound play out, then output off
  virtual bool set_volume(std::uint32_t volume);                        // optional: 0 .. 255
};
```

`write()` is where the pace comes from: it returns when the frames are taken, so a full output makes the caller wait. A mono output plays the mean of left and right.

| Ready device                                  | For                                                                            |
| --------------------------------------------- | ------------------------------------------------------------------------------ |
| [`port/wav_file.h`](src/port/wav_file.h)     | a WAV file - anywhere with a file system; the device of the examples and of CI |
| [`port/win32.h`](src/port/win32.h)           | the sound output of a Windows PC (waveOut), live                               |
| [`port/pcm_stream.h`](src/port/pcm_stream.h) | raw PCM on a C stream, e.g. stdout piped into `aplay`, `ffplay` or `sox` |

**On a microcontroller** the usual shape is a ring buffer between `write()` and the interrupt of the output. This is a sketch of it, not built or tested here - the names of the hardware functions are placeholders:

```cpp
class i2s_output : public sid::device
{
public:
  virtual bool start(std::uint32_t sample_rate)
  {
    return i2s_set_clock(sample_rate) && i2s_start_dma(dma_buffer_, dma_frames);    // circular DMA, two halves
  }

  virtual bool write(const std::int16_t* stereo, std::size_t frames)
  {
    while (frames != 0U) {
      const std::size_t n = ring_.push(stereo, frames);     // as much as fits
      stereo += n * 2U;
      frames -= n;
      if (frames != 0U) {
        wait_for_interrupt_or_delay();                      // an RTOS: block on a semaphore the interrupt gives
      }
    }
    return true;
  }

  virtual void stop()
  {
    while (!ring_.empty()) { wait_for_interrupt_or_delay(); }
    i2s_stop_dma();
  }

  // called by the DMA interrupt when a half of its buffer has been played: refill that half
  void on_half_played(std::int16_t* half)
  {
    const std::size_t n = ring_.pop(half, dma_frames / 2U);
    std::memset(&half[n * 2U], 0, ((dma_frames / 2U) - n) * 4U);      // silence when the ring is empty
  }
};
```

A 1 bit output (PDM, sigma-delta, PWM) is the same with another peripheral behind it.

## Options

Defined before the headers are included (compiler option or project configuration):

| Option               | Default |                                                                                                     |
| -------------------- | ------- | --------------------------------------------------------------------------------------------------- |
| `SID_CHUNK_FRAMES` | 64      | frames rendered and written in one step; `output::play()` needs four times that in bytes of stack |
| `SID_VOICES`       | 4       | voices of the synthesizer                                                                           |
| `SID_SONG_TAIL_MS` | 2000    | longest time the last notes of a song may take to fade                                              |
| `SID_CHORUS_FRAMES`, `SID_DELAY_FRAMES`, `SID_REVERB_FRAMES` | 256, 1024, 512 | default length of the lines of the [effects](#effects-extension) |
| `SID_FX_TAIL_MS`   | 4000    | longest time an effect plays on after its source has ended                                          |
| `SID_MIDI_TRACKS`  | 24      | tracks of a MIDI file that play, 16 bytes of the [MIDI player](#midi-player-extension) each         |
| `SID_MIDI_TAIL_MS` | 2000    | longest time the last notes of a MIDI file may take to fade                                         |

## Footprint

Measured with `arm-none-eabi-g++ -Os` 15.3, code and constant data of the library without the application's data ([`tools/embedded_size.sh`](tools/embedded_size.sh), also a job of CI, which prints the table for every commit):

| Part                       | Cortex-M0  | Cortex-M4  |
| -------------------------- | ---------- | ---------- |
| tones and melodies         | 848 bytes  | 830 bytes  |
| WAV clips                  | 804 bytes  | 698 bytes  |
| synthesizer                | 2762 bytes | 2426 bytes |
| synthesizer with sequencer | 3358 bytes | 2922 bytes |
| all of it                  | 4908 bytes | 4314 bytes |

A Cortex-M0 has no divider and no 64 bit multiplication; the routines of the compiler library for that come on top.

RAM, all of it in the objects you create (no heap, no static data): `sid::output` 8 bytes, `sid::tone` 36, `sid::melody` 60, `sid::pcm` 16, `sid::synth` 472, `sid::sequencer` 508 (it contains its synth); a patch is 40 bytes of constant data, a `sid::recording` 24 (plus its samples). `output::play()` needs 256 bytes of stack.

The extensions (mixer, level meter, spectrum, equalizer, effects, RTTTL player, sound effects, MOD player, MIDI player, MP3 decoder) are not in "all of it": `tools/embedded_size.sh` (and CI) prints the code size of each as its own line, and the RAM of their objects. The largest is the [MP3 decoder](#mp3-decoder-extension): 18659 bytes of code and tables on a Cortex-M0, 17889 on a Cortex-M4, and the 13372 bytes of RAM it gets as a buffer.

The CPU load on a microcontroller has not been measured yet. The work per frame is small - per voice a phase accumulator, a waveform and one multiplication, plus the filter - and the output of the examples is at 22050 Hz.

## Examples

Each example is one small program in [`examples/`](examples). It writes `<name>.wav`; from 01 on it plays live with `--play` (Windows) and writes raw samples with `--stdout`.

| Example                                                    | Shows                                                                                                    |
| ---------------------------------------------------------- | -------------------------------------------------------------------------------------------------------- |
| [00_hello](examples/00_hello.cpp)                           | the quick start of this readme as a program                                                              |
| [01_beep](examples/01_beep.cpp)                             | the smallest use: single tones in three waveforms                                                        |
| [02_melody](examples/02_melody.cpp)                         | melodies as arrays of notes                                                                              |
| [03_wav_clip](examples/03_wav_clip.cpp)                     | a recorded clip from a header made by `tools/wav2h.py`                                                 |
| [04_custom_source](examples/04_custom_source.cpp)           | sources of your own: a siren (a generator) and an echo (an effect around another source)                 |
| [05_patches](examples/05_patches.cpp)                       | the synthesizer played by hand: lead, bass, pluck, pad, drums                                            |
| [06_filter](examples/06_filter.cpp)                         | low, band, high pass and notch, sweeps, the "wow" of a bass                                              |
| [07_ring_and_sync](examples/07_ring_and_sync.cpp)           | bells and a screaming lead; modulation by the voice before                                               |
| [08_combined_waveforms](examples/08_combined_waveforms.cpp) | the combined waveforms, still and moving                                                                 |
| [09_arpeggio_chords](examples/09_arpeggio_chords.cpp)       | a chord progression on one voice                                                                         |
| [10_drum_pattern](examples/10_drum_pattern.cpp)             | the sequencer: patterns, the order, a transposed bass line                                               |
| [11_sound_effects](examples/11_sound_effects.cpp)           | laser, explosion, coin, jump, power up, alarm, engine                                                    |
| [12_song](examples/12_song.cpp)                             | a whole piece on four voices: Bach, Invention 13 in A minor                                              |
| [13_loop_and_notes](examples/13_loop_and_notes.cpp)         | music that loops for ever with sound effects of the app on top                                           |
| [14_mod_player](examples/14_mod_player.cpp)                 | a MOD file from the command line, or a tune made in memory; title, samples and position while it plays   |
| [15_rtttl](examples/15_rtttl.cpp)                           | ring tones as text: three pieces in three waveforms, name and length of a tune                           |
| [16_sfx](examples/16_sfx.cpp)                               | the ready sound effects, one by one and several at once; an effect of your own                           |
| [17_mixer](examples/17_mixer.cpp)                           | a mixer: a song, sound effects and a ring tone at the same time, levels that change                      |
| [18_meter](examples/18_meter.cpp)                           | a level meter: sound effects through a meter, the level as a bar in the logarithmic and the linear scale |
| [20_nineties](examples/20_nineties.cpp)                     | the 90s: sampled drums and a single cycle organ, then the song through chorus, delay and reverb (stereo) |
| [21_board](examples/21_board.cpp)                           | trance pop of the late 90s as firmware: FM piano, FM bass, supersaw and drums as samples, 8 voices       |
| [22_midi_player](examples/22_midi_player.cpp)               | a MIDI file from the command line, or a tune made in memory, on 16 voices with the sounds of General MIDI |
| [23_spectrum](examples/23_spectrum.cpp)                     | the spectrum: a bass that walks up through 24 bands, printed as a waterfall of text, with a level meter  |
| [24_mp3](examples/24_mp3.cpp)                               | the MP3 decoder: a jingle of 26 KB that is in the program, or a file from the command line in pieces     |
| [25_equalizer](examples/25_equalizer.cpp)                   | a chain of modules: MP3 player, equalizer, reverb and level meter; a profile per round (stereo)          |

## Tests

```sh
cmake -S . -B build && cmake --build build --config Release
ctest --test-dir build -C Release --output-on-failure
build/test/sid_test --filter sid_synth       # the cases whose name starts with that
```

124 test cases with about 28700 checks, in a harness of 100 lines without a framework ([`test/test.h`](test/test.h)).  
The sound is measured, not compared with stored samples: pitch by the distance of the zero crossings, loudness by the peak, colour by the power at single frequencies. Every example runs as a test too. CI builds and runs all of it on Linux (GCC, Clang), Windows (MSVC) and macOS with C++11 and C++20, and compiles the library for Cortex-M0 and Cortex-M4 without exceptions and run time type information.  
The MP3 decoder decodes the test streams of the standard and streams the tests make themselves, whole and in pieces of every size, and a thousand damaged ones. The streams of the standard are not in the repository: CMake fetches them into [`test/vectors`](test/vectors/readme.md) when the tests are configured and keeps a file only when its SHA-256 is the expected one (`-DSID_FETCH_VECTORS=OFF`: it does not, and these tests fail). The decoder has one arithmetic for every processor, so these tests on a PC test what a microcontroller computes, and CI runs all tests once more with the address and the undefined behavior sanitizer.

## Tools

| Tool                                                                      |                                                                                         |
| ------------------------------------------------------------------------- | --------------------------------------------------------------------------------------- |
| [`tools/wav2h.py`](tools/wav2h.py)                                       | a WAV file as a C++ header with a byte array: `python tools/wav2h.py clip.wav clip.h` |
| [`tools/embedded_size.sh`](tools/embedded_size.sh)                       | compiles the library for Cortex-M and prints the footprint table                        |
| [`tools/mp3_encode.py`](tools/mp3_encode.py)                             | a small MP3 encoder: a WAV file as an MP3 file, or as a C++ header with a byte array    |
| [`tools/mp3_conformance.py`](tools/mp3_conformance.py)                   | compares the MP3 decoder with the reference decoder of the standard, sample by sample   |
| [`tools/mp3_vectors.py`](tools/mp3_vectors.py)                           | gets the bit streams of the MP3 tests and their reference sound, checks their SHA-256   |
| [`tools/mp3_tables.py`](tools/mp3_tables.py)                             | computes the constant tables of the MP3 decoder                                         |
| [`examples/data/make_invention13.py`](examples/data/make_invention13.py) | written music (LilyPond notation) to a song for the sequencer                           |
| [`examples/data/make_clip.py`](examples/data/make_clip.py)               | computes the recorded clip of the examples (plucked strings)                            |
| [`examples/data/make_drums.py`](examples/data/make_drums.py)             | computes the samples of example 20: kick, snare, hat and a single cycle organ           |
| [`examples/data/make_trance.py`](examples/data/make_trance.py)           | computes the samples of example 21: FM piano and bass, a supersaw, drum machine sounds  |
| [`examples/data/make_jingle.py`](examples/data/make_jingle.py)           | computes the jingle of example 24 and encodes it as MP3                                 |

## Releases

Releases are made by [release-please](https://github.com/googleapis/release-please): it reads the commit messages on `main` and keeps a pull request open with the next version and its part of the [changelog](CHANGELOG.md). Merging that pull request tags the version and creates the GitHub release.

| Commit message                               |                                             | Next version            |
| -------------------------------------------- | ------------------------------------------- | ----------------------- |
| `fix: ...`                                   | a bug fix                                   | patch: 1.0.0 to 1.0.1   |
| `feat: ...`                                  | a new feature                               | minor: 1.0.0 to 1.1.0   |
| `feat!: ...`, or a footer `BREAKING CHANGE:` | a change that breaks code using the library | major: 1.0.0 to 2.0.0   |

Other types (`docs:`, `style:`, `refactor:`, `test:`, `ci:`, `chore:`) make no release.

## Credits

The song of the examples is J. S. Bach's Invention 13 in A minor (BWV 784), which is in the public domain. Its notes are those of the [Mutopia Project](https://www.mutopiaproject.org) edition (Mutopia-2008/06/15-59), typeset by Allen Garvin after the Bach-Gesellschaft edition and placed in the public domain by the typesetter. The arrangement for four voices is part of this project.

The ring tones of example 15 are Beethoven's Fuer Elise and Ode to Joy and the Minuet in G of the notebook for Anna Magdalena Bach (Christian Petzold), all in the public domain. They were written as RTTTL for this project.

The bit streams the MP3 tests decode are the conformance streams of the MPEG audio standards (ISO/IEC 11172-4 and 13818-4). They are not a part of this repository; where they are fetched from is written in [`test/vectors`](test/vectors/readme.md). The jingle of example 24 is computed and encoded by this project.

"SID", "Commodore" and "MOS" are named here to describe the kind of sound; this project is not affiliated with their owners.

## License

SID is written by Marco Paland (info@paland.design) and published under the [MIT license](LICENSE).
