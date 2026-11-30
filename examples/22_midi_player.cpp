///////////////////////////////////////////////////////////////////////////////
// \author (c) Marco Paland (info@paland.design)
//             2026, PALANDesign, LLC
//
// \license The MIT License (MIT)
//
// This file is part of the sid library.
// Permission is hereby granted, free of charge, to any person obtaining a copy
// of this software and associated documentation files (the "Software"), to deal
// in the Software without restriction, including without limitation the rights
// to use, copy, modify, merge, publish, distribute, sublicense, and/or sell
// copies of the Software, and to permit persons to whom the Software is
// furnished to do so, subject to the following conditions:
//
// The above copyright notice and this permission notice shall be included in
// all copies or substantial portions of the Software.
//
// THE SOFTWARE IS PROVIDED "AS IS", WITHOUT WARRANTY OF ANY KIND, EXPRESS OR
// IMPLIED, INCLUDING BUT NOT LIMITED TO THE WARRANTIES OF MERCHANTABILITY,
// FITNESS FOR A PARTICULAR PURPOSE AND NONINFRINGEMENT. IN NO EVENT SHALL THE
// AUTHORS OR COPYRIGHT HOLDERS BE LIABLE FOR ANY CLAIM, DAMAGES OR OTHER
// LIABILITY, WHETHER IN AN ACTION OF CONTRACT, TORT OR OTHERWISE, ARISING FROM,
// OUT OF OR IN CONNECTION WITH THE SOFTWARE OR THE USE OR OTHER DEALINGS IN
// THE SOFTWARE.
//
// \brief sid example 22: a MIDI player (ext/midi.h)
//          sid_example_22_midi_player song.mid           the file into 22_midi_player.wav
//          sid_example_22_midi_player song.mid --play    live (Windows)
//          sid_example_22_midi_player                    a short tune made here, as a MIDI file in memory
//        A MIDI file has the notes, the sound is that of the synthesizer: the bank midi::general, a patch for
//        each family of instruments of General MIDI and a few drums. MIDI files play many notes at a time, so
//        the synthesizer has 16 voices here instead of 4 (SID_VOICES, set before the first include of sid).
//        The output plays the song in slices of 100 ms, the way an app keeps control while music plays.
//        The file is read into memory here; on a microcontroller it is a constant array in the flash
//        (tools/wav2h.py makes such a header of any file).
//
///////////////////////////////////////////////////////////////////////////////

#include <algorithm>
#include <cstdio>
#include <vector>

#define SID_VOICES      16U

#include "sid/src/ext/midi.h"

#include "common.h"


// the MIDI file that plays
static std::vector<std::uint8_t> file;


// an event of the tune: its track, its tick and its bytes
struct event_type {
  std::uint32_t   track;
  std::uint32_t   tick;
  std::uint8_t    bytes[6];
  std::uint8_t    count;
};

static bool earlier(const event_type& a, const event_type& b)
{
  return (a.track != b.track) ? (a.track < b.track) : (a.tick < b.tick);
}


// a small tune of its own as a MIDI file of format 1: eight bars in A minor and a last chord. A lead that is
// bent into its notes the second time, a bass, chords and drums, and a tempo that slows down at the end
static std::vector<std::uint8_t> demo()
{
  enum { TEMPO = 0, LEAD, BASS, CHORDS, DRUMS, TRACKS };
  enum { QUARTER = 480, BAR = 4 * QUARTER };
  std::vector<event_type> events;

  // an event of a channel at a tick: status, one or two data bytes
  struct writer {
    std::vector<event_type>& all;
    void operator()(std::uint32_t track, std::uint32_t tick, std::uint32_t status, std::uint32_t first, int second = -1) const
    {
      event_type e = { track, tick, { static_cast<std::uint8_t>(status), static_cast<std::uint8_t>(first),
                                      static_cast<std::uint8_t>((second < 0) ? 0 : second), 0U, 0U, 0U },
                       static_cast<std::uint8_t>((second < 0) ? 2U : 3U) };
      all.push_back(e);
    }
    // a note: its key goes down, and up after its length
    void note(std::uint32_t track, std::uint32_t channel, std::uint32_t tick, std::uint32_t length, std::uint32_t number,
              std::uint32_t velocity) const
    {
      (*this)(track, tick, 0x90U | channel, number, static_cast<int>(velocity));
      (*this)(track, tick + length - 1U, 0x80U | channel, number, 0);
    }
    // the tempo [quarter notes per minute]
    void tempo(std::uint32_t tick, std::uint32_t bpm) const
    {
      const std::uint32_t us = 60000000U / bpm;
      event_type e = { TEMPO, tick, { 0xFFU, 0x51U, 0x03U, static_cast<std::uint8_t>(us >> 16U),
                                      static_cast<std::uint8_t>(us >> 8U), static_cast<std::uint8_t>(us) }, 6U };
      all.push_back(e);
    }
  };
  const writer put = { events };

  // the instruments: a synth lead, a bass, a string ensemble (the drums are channel 10, they have no program)
  put.tempo(0U, 116U);
  put(LEAD,   0U, 0xC0U | 0U, 80U);
  put(BASS,   0U, 0xC0U | 1U, 33U);
  put(CHORDS, 0U, 0xC0U | 2U, 48U);
  put(CHORDS, 0U, 0xB0U | 2U, 7U, 84);        // the chords a little back

  // the bars: Am, F, C, G - the root of the bass, the chord, four notes of the lead
  static const std::uint8_t root[4]     = { 45U, 41U, 48U, 43U };
  static const std::uint8_t chord[4][3] = { { 57U, 60U, 64U }, { 57U, 60U, 65U }, { 55U, 60U, 64U }, { 55U, 59U, 62U } };
  static const std::uint8_t lead[4][4]  = { { 76U, 72U, 69U, 72U }, { 81U, 77U, 72U, 77U }, { 79U, 76U, 72U, 76U }, { 79U, 74U, 71U, 74U } };
  for (std::uint32_t bar = 0U; bar < 8U; ++bar) {
    const std::uint32_t at = bar * BAR;
    const std::uint32_t c  = bar % 4U;
    for (std::uint32_t i = 0U; i < 4U; ++i) {
      put.note(LEAD, 0U, at + (i * QUARTER), QUARTER - 40U, lead[c][i], (i == 0U) ? 110U : 92U);
    }
    if (bar >= 4U) {
      // the second time the first note of a bar is bent into its pitch, from a semitone below
      for (std::uint32_t i = 0U; i <= 4U; ++i) {
        const std::uint32_t wheel = 8192U - ((4U - i) * 1024U);
        put(LEAD, at + (i * 30U), 0xE0U | 0U, wheel & 0x7FU, static_cast<int>(wheel >> 7U));
      }
    }
    for (std::uint32_t i = 0U; i < 8U; ++i) {
      put.note(BASS, 1U, at + (i * (QUARTER / 2U)), 200U, root[c] + (((i % 4U) == 3U) ? 12U : 0U), ((i % 2U) == 0U) ? 105U : 85U);
    }
    for (std::uint32_t i = 0U; i < 3U; ++i) {
      put.note(CHORDS, 2U, at, BAR - 20U, chord[c][i], 80U);
    }
    // drums: bass drum and snare, hi-hats in eighth notes, the last one open; a cymbal where the tune starts over
    put.note(DRUMS, 9U, at, 60U, 36U, 115U);
    put.note(DRUMS, 9U, at + (2U * QUARTER), 60U, 36U, 110U);
    put.note(DRUMS, 9U, at + (2U * QUARTER) + (QUARTER / 2U), 60U, 36U, 80U);
    put.note(DRUMS, 9U, at + QUARTER, 60U, 38U, 105U);
    put.note(DRUMS, 9U, at + (3U * QUARTER), 60U, 38U, 110U);
    for (std::uint32_t i = 0U; i < 8U; ++i) {
      put.note(DRUMS, 9U, at + (i * (QUARTER / 2U)), 60U, (i == 7U) ? 46U : 42U, ((i % 2U) == 0U) ? 90U : 60U);
    }
    if ((bar % 4U) == 0U) {
      put.note(DRUMS, 9U, at, 60U, 49U, 100U);
    }
  }
  // it slows down in the last bar and ends on A minor: the last note of the lead with the modulation wheel
  const std::uint32_t last = 8U * BAR;
  put.tempo(last - (2U * QUARTER), 104U);
  put.tempo(last - QUARTER, 92U);
  put.tempo(last, 80U);
  put.note(LEAD, 0U, last, BAR, 81U, 105U);
  put(LEAD, last + QUARTER, 0xB0U | 0U, 1U, 100);
  put.note(BASS, 1U, last, BAR, 33U, 110U);
  for (std::uint32_t i = 0U; i < 3U; ++i) {
    put.note(CHORDS, 2U, last, BAR, chord[0][i], 85U);
  }
  put.note(DRUMS, 9U, last, 60U, 36U, 115U);
  put.note(DRUMS, 9U, last, 60U, 49U, 110U);

  // the file: the header, then every track with its events in time, each behind the ticks since the one before
  std::stable_sort(events.begin(), events.end(), &earlier);
  static const std::uint8_t header[14] = { 'M', 'T', 'h', 'd', 0U, 0U, 0U, 6U, 0U, 1U, 0U, TRACKS, QUARTER >> 8, QUARTER & 0xFF };
  std::vector<std::uint8_t> midi(header, header + 14);
  for (std::uint32_t track = 0U; track < TRACKS; ++track) {
    std::vector<std::uint8_t> data;
    std::uint32_t tick = 0U;
    for (std::size_t i = 0U; i < events.size(); ++i) {
      const event_type& e = events[i];
      if (e.track != track) {
        continue;
      }
      // the time: 7 bits a byte, all bytes but the last with bit 7
      const std::uint32_t delta = e.tick - tick;
      for (int shift = 21; shift > 0; shift -= 7) {
        if ((delta >> shift) != 0U) {
          data.push_back(static_cast<std::uint8_t>(0x80U | ((delta >> shift) & 0x7FU)));
        }
      }
      data.push_back(static_cast<std::uint8_t>(delta & 0x7FU));
      data.insert(data.end(), e.bytes, e.bytes + e.count);
      tick = e.tick;
    }
    static const std::uint8_t end[4] = { 0x00U, 0xFFU, 0x2FU, 0x00U };
    data.insert(data.end(), end, end + 4);
    const std::uint8_t chunk[8] = { 'M', 'T', 'r', 'k', static_cast<std::uint8_t>(data.size() >> 24U), static_cast<std::uint8_t>(data.size() >> 16U),
                                    static_cast<std::uint8_t>(data.size() >> 8U), static_cast<std::uint8_t>(data.size()) };
    midi.insert(midi.end(), chunk, chunk + 8);
    midi.insert(midi.end(), data.begin(), data.end());
  }
  return midi;
}


// a whole file into memory
static bool load(const char* path, std::vector<std::uint8_t>& data)
{
  std::FILE* f = nullptr;
#if defined(_MSC_VER)
  if (fopen_s(&f, path, "rb") != 0) {
    f = nullptr;
  }
#else
  f = std::fopen(path, "rb");
#endif
  if (f == nullptr) {
    return false;
  }
  unsigned char part[4096];
  std::size_t n;
  while ((n = std::fread(part, 1U, sizeof(part), f)) != 0U) {
    data.insert(data.end(), part, part + n);
  }
  const bool ok = (std::ferror(f) == 0);
  (void)std::fclose(f);
  return ok;
}


static bool play(sid::output& out)
{
  sid::midi::info song;
  if (file.empty() || !sid::midi::parse(&file[0], file.size(), song)) {
    std::fprintf(stderr, "22_midi_player: no MIDI file of format 0 or 1\n");
    return false;
  }
  std::fprintf(stderr, "format %u, %u tracks%s, %u ticks a quarter note, %u voices\n", static_cast<unsigned>(song.format),
               static_cast<unsigned>(song.tracks), (song.tracks > SID_MIDI_TRACKS) ? " (not all of them play)" : "",
               static_cast<unsigned>(song.division), static_cast<unsigned>(SID_VOICES));

  if (!out.open(example::rate)) {
    return false;
  }
  sid::midi::player music(out.rate(), song);
  bool ok = true;
  std::uint32_t seconds = 0U;
  for (std::uint32_t slices = 0U; ok && !music.ended(); ++slices) {
    ok = out.play(music, 100U);
    if ((slices % 10U) == 0U) {
      std::fprintf(stderr, "\r  %2u:%02u  quarter note %4u ", static_cast<unsigned>(seconds / 60U), static_cast<unsigned>(seconds % 60U),
                   static_cast<unsigned>((music.ticks() / song.division) + 1U));
      ++seconds;
    }
  }
  std::fprintf(stderr, "\n");
  out.close();
  return ok;
}


int main(int argc, char** argv)
{
  for (int i = 1; i < argc; ++i) {
    if ((argv[i][0] != '-') && file.empty()) {
      if (!load(argv[i], file)) {
        std::fprintf(stderr, "22_midi_player: cannot read %s\n", argv[i]);
        return 1;
      }
    }
  }
  if (file.empty()) {
    file = demo();
  }
  return example::run(argc, argv, "22_midi_player", &play);
}
