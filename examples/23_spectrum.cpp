///////////////////////////////////////////////////////////////////////////////
// \author (c) Marco Paland (info@paland.design)
//             2010-2026, PALANDesign, LLC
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
// \brief sid example 23: the spectrum
//        A level meter says how loud the sound is, ext/spectrum.h says where it is: how much of it there is at
//        each frequency. sid::spectrum_meter is a source around another source, like the level meter of
//        example 18 - here it is around that meter, so the sound passes through both.
//        A bass walks up three octaves and a bright note follows it two octaves above. Ten times a second the
//        24 bands between 60 Hz and 10 kHz are printed as a line of characters, the louder the darker: a
//        waterfall that runs down the screen. The bass is seen walking from the left to the right, the
//        overtones of both notes are the marks to the right of it, and the level of the meter is the bar
//        behind the line.
//
///////////////////////////////////////////////////////////////////////////////

#include "sid/src/synth.h"
#include "sid/src/ext/meter.h"
#include "sid/src/ext/spectrum.h"

#include "common.h"


static const std::size_t bands = 24U;

static sid::patch make_bass()
{
  sid::patch p = { };
  p.wave    = sid::osc_triangle;
  p.level   = 170U;
  p.attack  = 3U;
  p.decay   = 300U;
  p.sustain = 150U;
  p.release = 100U;
  return p;
}

static sid::patch make_lead()
{
  sid::patch p = { };
  p.wave    = sid::osc_saw;
  p.level   = 70U;
  p.attack  = 5U;
  p.decay   = 200U;
  p.sustain = 110U;
  p.release = 150U;
  return p;
}

static const sid::patch bass = make_bass();
static const sid::patch lead = make_lead();

// the notes of a minor chord, up three octaves
static const std::uint8_t keys[] = {
  sid::key::a1, sid::key::c2, sid::key::e2, sid::key::a2, sid::key::c3, sid::key::e3, sid::key::a3, sid::key::c4,
  sid::key::e4, sid::key::a4
};

// the bands as text: a character per band, the louder the darker
static void picture(const sid::spectrum_meter<>& bars, char text[bands + 1U])
{
  static const char shades[] = " .:-=+*#%@";
  for (std::size_t i = 0U; i < bands; ++i) {
    text[i] = shades[(bars.band(i, bands) * 9U) / 255U];
  }
  text[bands] = '\0';
}

// a bar of 10 LEDs as text: the last one is on at full scale
static void bar(std::uint32_t level, char text[11])
{
  const std::uint32_t on = (level * 10U) / 255U;
  for (std::uint32_t i = 0U; i < 10U; ++i) {
    text[i] = (i < on) ? '#' : '.';
  }
  text[10] = '\0';
}


static bool play(sid::output& out)
{
  if (!out.open(example::rate)) {
    return false;
  }

  sid::synth            synth(out.rate());
  sid::meter            vu(out.rate(), synth);        // plays the synthesizer and measures its level
  sid::spectrum_meter<> bars(out.rate(), vu);         // plays the meter and keeps the last 1024 samples
  bars.set_span(60U, 10000U);
  bars.set_range(60U);

  // a note every 500 ms, a picture every 100 ms; a real app would draw the bands on its display
  std::fprintf(stderr, "         60 Hz      ..      10 kHz    level\n");
  bool ok = true;
  for (std::uint32_t slice = 0U; ok && (slice < ((sizeof(keys) / sizeof(keys[0])) * 5U)); ++slice) {
    if ((slice % 5U) == 0U) {
      synth.note_on(0U, bass, keys[slice / 5U]);
      synth.note_on(1U, lead, keys[slice / 5U] + 24U);
    }
    ok = out.play(bars, 100U);

    // the transform is done here, when the picture is shown, not while the sound is played
    bars.update();
    char bands_text[bands + 1U];
    char level_text[11];
    picture(bars, bands_text);
    bar(vu.level(sid::meter_rms), level_text);
    std::fprintf(stderr, "  %u.%u s  |%s|  |%s|\n", static_cast<unsigned>((slice + 1U) / 10U),
                 static_cast<unsigned>((slice + 1U) % 10U), bands_text, level_text);
  }
  synth.all_off();
  ok = ok && out.play(bars, 400U);

  out.close();
  return ok;
}


int main(int argc, char** argv)
{
  return example::run(argc, argv, "23_spectrum", &play);
}
