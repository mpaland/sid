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
// \brief sid example 25: an equalizer in a chain of modules (ext/equalizer.h)
//        A chain of four: an MP3 player, an equalizer, a reverb and a level meter. Each one is a source that
//        plays the one before it, so the chain is four lines that name each other, and the last one is what the
//        output plays:
//          MP3 player  ->  equalizer  ->  reverb  ->  level meter  ->  output
//        The jingle of example 24 plays in a loop. With every round the equalizer gets another profile: flat,
//        rock, jazz, vocal, and the two for what a board drives, a small speaker and a piezo. The change is made
//        while the sound plays, in small steps, so nothing clicks. The level meter at the end of the chain shows
//        what each profile does to the level: one that lifts has a preamp that makes the room for it.
//        In the last round the sliders are moved by hand: one band after the other is lifted by 12 dB, from
//        63 Hz up to 8 kHz.
//
///////////////////////////////////////////////////////////////////////////////

#include <cstdio>

#include "sid/src/ext/equalizer.h"
#include "sid/src/ext/fx.h"
#include "sid/src/ext/meter.h"
#include "sid/src/ext/mp3mote.h"

#include "common.h"
#include "data/jingle.h"


// working memory of the MP3 decoder
static std::uint8_t ram[sid::mp3mote::ram_size];

// the profiles that are played, one per round
typedef struct tag_round {
  const char*               name;
  const sid::eq::profile*   preset;
} round_type;

static const round_type rounds[] = {
  { "flat",          &sid::eq::flat          },
  { "rock",          &sid::eq::rock          },
  { "jazz",          &sid::eq::jazz          },
  { "vocal",         &sid::eq::vocal         },
  { "small_speaker", &sid::eq::small_speaker },
  { "piezo",         &sid::eq::piezo         }
};


// the highest levels of a round [0.1 dBFS]
typedef struct tag_levels {
  std::int32_t  peak;
  std::int32_t  rms;
} levels;


/**
 * Play the chain for a time and keep the highest levels of its meter
 * \param out The output
 * \param vu The level meter, the last module of the chain: the one that is played
 * \param ms Duration [ms]
 * \param highest The highest peak and RMS level, also of the calls before
 */
static bool play_for(sid::output& out, sid::meter& vu, std::uint32_t ms, levels& highest)
{
  // in slices, as an application does that shows the level on its display
  for (std::uint32_t done = 0U; done < ms; done += 50U) {
    if (!out.play(vu, ((ms - done) < 50U) ? (ms - done) : 50U)) {
      return false;
    }
    const std::int32_t peak = vu.level_db10();
    const std::int32_t rms  = vu.level_db10(sid::meter_rms);
    highest.peak = (peak > highest.peak) ? peak : highest.peak;
    highest.rms  = (rms  > highest.rms)  ? rms  : highest.rms;
  }
  return true;
}


// a level [0.1 dB] as text with a sign
static void print_db(std::int32_t db10)
{
  std::fprintf(stderr, "%s%d.%d", (db10 < 0) ? "-" : " ", static_cast<int>(((db10 < 0) ? -db10 : db10) / 10),
               static_cast<int>(((db10 < 0) ? -db10 : db10) % 10));
}


static bool play(sid::output& out)
{
  // the jingle is in the program, as in the flash of a microcontroller; the output gets its sample rate
  sid::mp3mote::info clip;
  if (!sid::mp3mote::parse(jingle, sizeof(jingle), clip) || !out.open(clip.rate)) {
    return false;
  }
  const std::uint32_t round_ms = static_cast<std::uint32_t>((clip.frames * 1000ULL) / clip.rate);

  // the chain: every module is made with the one it plays
  sid::mp3mote::player music(ram, sizeof(ram), clip, 0U);     // the jingle, for ever
  sid::equalizer       tone(out.rate(), music);               // plays the player
  sid::reverb<>        room(out.rate(), tone);                // plays the equalizer
  sid::meter           vu(out.rate(), room);                  // plays the reverb: the end of the chain
  room.set_mix(255U, 48U);                                    // a little room

  // a round per profile
  std::fprintf(stderr, "profile          63  125  250  500   1k   2k   4k   8k Hz  preamp   peak     rms\n");
  bool ok = true;
  for (std::size_t r = 0U; ok && (r < (sizeof(rounds) / sizeof(rounds[0]))); ++r) {
    tone.set(*rounds[r].preset);                // while the sound plays: the gains move there in small steps
    levels highest = { sid::meter_floor, sid::meter_floor };
    ok = play_for(out, vu, round_ms, highest);

    std::fprintf(stderr, "%-14s", rounds[r].name);
    for (std::size_t b = 0U; b < sid::eq::bands; ++b) {
      std::fprintf(stderr, " %4d", static_cast<int>(tone.band(b) / 10));
    }
    std::fprintf(stderr, " dB  ");
    print_db(tone.preamp());
    std::fprintf(stderr, " dB  ");
    print_db(highest.peak);
    std::fprintf(stderr, "  ");
    print_db(highest.rms);
    std::fprintf(stderr, " dBFS%s\n", vu.clipped() ? "  clipped" : "");
  }

  // the sliders by hand: one band after the other is lifted by 12 dB, the preamp makes the room
  tone.set(sid::eq::flat);
  tone.set_preamp(-120);
  std::fprintf(stderr, "one band at +12 dB:");
  for (std::size_t b = 0U; ok && (b < sid::eq::bands); ++b) {
    if (b != 0U) {
      tone.set_band(b - 1U, 0);
    }
    tone.set_band(b, 120);
    levels highest = { sid::meter_floor, sid::meter_floor };
    ok = play_for(out, vu, round_ms / sid::eq::bands, highest);
    std::fprintf(stderr, " %u", static_cast<unsigned>(sid::equalizer::frequency(b)));
  }
  std::fprintf(stderr, " Hz\n");

  out.close();
  return ok;
}


int main(int argc, char** argv)
{
  return example::run(argc, argv, "25_equalizer", &play, 2U);
}
