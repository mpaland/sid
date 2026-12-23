# Changelog

## [1.5.0](https://github.com/mpaland/sid/compare/v1.4.0...v1.5.0) (2026-12-23)


### Features

* **ext:** Added an eight band equalizer extension - from 63 Hz to 8 kHz with profiles, chained like the effects, with tests, an example and a site chapter on chains of modules ([271792e](https://github.com/mpaland/sid/commit/271792e2ba686b3ed39c81542c712fb3f51ab594))
* **ext:** Added the mp3mote extension - an extreme small integer MP3 decoder for streams and files in memory (layer III of MPEG-1, 2 and 2.5), with its tests, tools, an example and docs ([90a815e](https://github.com/mpaland/sid/commit/90a815edb8fb4e6d43cc4d78a9fd7f8feac59efd))

## [1.4.0](https://github.com/mpaland/sid/compare/v1.3.0...v1.4.0) (2026-12-20)


### Features

* **ext:** Added a spectrum extension - a FFT analysis with a selectable block size, RMS, held peak, clip flag and dB readings in the level meter ([44596d3](https://github.com/mpaland/sid/commit/44596d3de1fd0c9170ae7ec042411b5c303af377))

## [1.3.0](https://github.com/mpaland/sid/compare/v1.2.0...v1.3.0) (2026-12-12)


### Features

* **ext:** Added the midi extension, a player for MIDI files with the sounds of General MIDI on the synthesizer, and pitch bend (synth::bend), with tests and example ([64fa5a5](https://github.com/mpaland/sid/commit/64fa5a58174eec94a21f0fc25d7449c230958eeb))
* **sequencer:** Added sequencer::seek(row), a jump to the start of a row with the sounding notes released ([048d899](https://github.com/mpaland/sid/commit/048d89941cf3aca59d51888982a1659478d47c79))

## [1.2.0](https://github.com/mpaland/sid/compare/v1.1.0...v1.2.0) (2026-11-29)


### Features

* **ext:** Added the fx extension with chorus, delay and reverb, and sampled waveforms (osc_sample) in the synthesizer, with tests and examples ([7da3829](https://github.com/mpaland/sid/commit/7da382922568b8cbe7b471c85e83f539736db25f))
* **ext:** Added the jam extension, music made of a seed on the synthesizer, with tests and example ([a26836b](https://github.com/mpaland/sid/commit/a26836b161b9c3734b9aa0855f69101b0bfaff41))

## [1.1.0](https://github.com/mpaland/sid/compare/v1.0.0...v1.1.0) (2026-11-27)


### Features

* **sequencer:** Added row(), step() and ended() to the sequencer and frames() to the output, with test and docs ([106c7dd](https://github.com/mpaland/sid/commit/106c7dd8590c43e2bae477d8ee43167a1c4f1c3f))

## 1.0.0 (2026-11-26)

The first version as a project of its own. The library comes from the
[turnkeyboard](https://github.com/turnkeyboard/turnkeyboard) firmware framework, where it was written.

### Features

* **source:** `sid::source`, the interface of everything that makes sound; `sid::output` with `open`, `play`,
  `play` for a time, `pause`, `set_volume`, `close`
* **device:** `sid::device`, the sound output of the platform in three functions (`start`, `write`, `stop`)
* **tone:** tones and melodies in sine, square and triangle
* **wav, player:** WAV files (PCM, 8 or 16 bit, mono or stereo) from memory, `sid::pcm`, `sid::play_wav()`
* **synth:** four voices; sawtooth, pulse, triangle, noise and their combinations; envelope; LFO for vibrato and
  pulse width modulation; arpeggio, glide, pitch sweep; ring modulation and hard sync by a second oscillator or
  by the voice before; resonant low / band / high pass filter and their sums (notch); band limited sawtooth and
  pulse
* **sequencer:** songs as patterns with an order and a transposition per bar, loops
* **port:** WAV file, Windows sound output (waveOut), raw PCM stream, turnkeyboard audio drivers
* **ext:** `ext/mod.h`, a player for MOD files (ProTracker, 4 channels, 31 samples) from memory, `sid::play_mod()`
* **ext:** `ext/mixer.h`, `sid::mixer<N>`: several sources at the same time, each with its level
* **ext:** `ext/meter.h`, `sid::meter`: the level of a source for a VU meter or a bar of LEDs, in a logarithmic
  or a linear scale
* **ext:** `ext/rtttl.h`, a player for ring tones as text (RTTTL), `sid::play_rtttl()`
* **ext:** `ext/sfx.h`, 13 ready sound effects for user interfaces and games, `sid::sfx::player`, `sid::play_sfx()`
* **examples:** 19 programs, from a beep to a whole song, a MOD player, ring tones, sound effects, a mixer and a
  level meter
* **tools:** `wav2h.py`, `embedded_size.sh`
* **ci:** Linux (GCC, Clang), Windows (MSVC), macOS with C++11 and C++20; Cortex-M0 / M4 compile and size check;
  CodeQL; releases by release-please
