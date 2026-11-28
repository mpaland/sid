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
// \brief sid example 19: music made of a number
//        ext/jam.h improvises a tune on the synthesizer - lead, bass, chords and drums - from a seed. The same
//        seed is the same tune, note for note; another seed is another tune. No song is stored.
//        First a tune of 16 bars, then another one that is slower and in 3/4, then the melody and the bass of
//        the first one alone, and a tune without an end, played for a time as the loop of an app does it.
//        A number on the command line is played instead, to listen to seeds:
//          sid_example_19_jam --play 1234
//
///////////////////////////////////////////////////////////////////////////////

#include <cstdlib>

#include "sid/src/ext/jam.h"

#include "common.h"


// the seed of the command line, if there is one
static bool          chosen = false;
static std::uint32_t seed   = 0U;


static bool play(sid::output& out)
{
  if (!out.open(example::rate)) {
    return false;
  }
  bool ok = true;

  if (chosen) {
    // 16 bars of the tune of that seed
    ok = sid::play_jam(out, seed);
  }
  else {
    // a tune is a number: 16 bars of it, to its last chord
    ok = ok && sid::play_jam(out, 1U) && out.pause(600U);

    // another number is another tune. Speed and bar are yours: 8 bars of 12 steps (3/4) of 150 ms
    ok = ok && sid::play_jam(out, 2U, 8U, 150U, 12U) && out.pause(600U);

    // the parts can be left out, the tune stays what it is: melody and bass of the first one
    ok = ok && sid::play_jam(out, 1U, 4U, 125U, 16U, sid::jam_lead | sid::jam_bass) && out.pause(600U);

    // a jam is a source, and without bars it never ends: it is played for a time, which is what the loop of an
    // app does between its events - or it is an input of a mixer, under the sound effects of a game
    sid::jam music(out.rate(), 3U);
    for (std::uint32_t i = 0U; ok && (i < 400U); ++i) {
      ok = out.play(music, 20U);
    }
  }

  out.close();
  return ok;
}


int main(int argc, char** argv)
{
  for (int i = 1; i < argc; ++i) {
    if ((argv[i][0] >= '0') && (argv[i][0] <= '9')) {
      chosen = true;
      seed   = static_cast<std::uint32_t>(std::strtoul(argv[i], nullptr, 0));
    }
  }
  return example::run(argc, argv, "19_jam", &play);
}
