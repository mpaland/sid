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
// \brief sid example 20: the 90s - samples and effects
//        The instruments of the 90s were recordings, and their sound came out of effect units. Here both:
//          samples     the drums and an organ are recordings (data/drums.h, made by data/make_drums.py, 4.7 KB),
//                      played by the synthesizer with osc_sample: the key sets the pitch, envelope and
//                      arpeggio work as on an oscillator. The organ is one period of 64 bytes in a loop
//          effects     the song goes through a chorus, a delay and a reverb (ext/fx.h), 4.6 KB of RAM
//                      together; the delay keeps 8 bit values, half the RAM for the same time
//        The song plays twice: as it is, then through the effects. The WAV file is stereo: the chorus and the
//        reverb make the song wide.
//
///////////////////////////////////////////////////////////////////////////////

#include "sid/src/sequencer.h"
#include "sid/src/ext/fx.h"
#include "data/drums.h"

#include "common.h"


// the instruments of the song: patches are made by functions, so the samples and the fields are named
enum { KICK = 0, SNARE, HAT, BASS, ORGAN, LEAD };

static sid::patch sampled(const sid::recording& recording, std::uint8_t level)
{
  sid::patch p = { };
  p.wave    = sid::osc_sample;
  p.pcm     = &recording;
  p.level   = level;
  p.sustain = 255U;         // the note ends with the sample
  p.release = 30U;
  return p;
}


static sid::patch bass()
{
  sid::patch p = { };
  p.wave       = sid::osc_saw;
  p.level      = 72U;
  p.attack     = 2U;
  p.decay      = 160U;
  p.sustain    = 110U;
  p.release    = 60U;
  p.filter     = sid::filter_low;
  p.resonance  = 170U;
  p.cutoff     = 2000U;
  p.cutoff_end = 350U;
  p.cutoff_ms  = 140U;
  return p;
}


static sid::patch organ()
{
  sid::patch p = sampled(drums::organ, 40U);
  p.attack   = 8U;
  p.decay    = 400U;
  p.sustain  = 170U;
  p.release  = 300U;
  p.arp[0]   = 7U;          // fifth and octave, which fit every chord
  p.arp[1]   = 12U;
  p.arp_ms   = 40U;
  return p;
}


static sid::patch lead()
{
  sid::patch p = { };
  p.wave      = sid::osc_pulse;
  p.level     = 46U;
  p.attack    = 5U;
  p.decay     = 200U;
  p.sustain   = 150U;
  p.release   = 150U;
  p.pulse     = 96U;
  p.pwm       = 40U;
  p.lfo_rate  = 55U;
  p.lfo_delay = 20U;
  p.vibrato   = 25U;
  p.glide     = 30U;
  return p;
}


static const sid::patch patches[] = {
  sampled(drums::kick, 135U), sampled(drums::snare, 100U), sampled(drums::hat, 56U), bass(), organ(), lead()
};

#define REST  { sid::key::hold, 0U }
#define OFF   { sid::key::off,  0U }
#define K     { sid::key::c4, KICK }
#define S     { sid::key::c4, SNARE }
#define H     { sid::key::c4, HAT }

// 16 steps = one bar in sixteenth notes; a sample at c4 plays as it was recorded
static const sid::step beat[16] = { K, REST, H, REST, S, REST, H, H, K, REST, K, REST, S, REST, H, REST };
static const sid::step fill[16] = { K, REST, H, REST, S, REST, H, H, K, REST, K, S, S, { sid::key::e4, SNARE }, { sid::key::g4, SNARE }, { sid::key::c5, SNARE } };
static const sid::step stop[16] = { K, REST, REST, REST, REST, REST, REST, REST, REST, REST, REST, REST, REST, REST, REST, REST };

// bass and organ, written for A and transposed by the order
static const sid::step bass_line[16] = {
  { sid::key::a2, BASS }, REST, { sid::key::a3, BASS }, { sid::key::a2, BASS },
  REST, { sid::key::a3, BASS }, { sid::key::a2, BASS }, { sid::key::a2, BASS },
  REST, { sid::key::a3, BASS }, { sid::key::a2, BASS }, REST,
  { sid::key::a3, BASS }, REST, { sid::key::e3, BASS }, { sid::key::a3, BASS }
};
static const sid::step bass_end[16]  = { { sid::key::a2, BASS }, REST, REST, REST, REST, REST, REST, REST, OFF, REST, REST, REST, REST, REST, REST, REST };
static const sid::step chord[16]     = { { sid::key::a3, ORGAN }, REST, REST, REST, REST, REST, REST, REST, REST, REST, REST, REST, REST, REST, REST, REST };
static const sid::step chord_end[16] = { { sid::key::a3, ORGAN }, REST, REST, REST, REST, REST, REST, REST, REST, REST, REST, REST, OFF, REST, REST, REST };

// the melody, one bar per chord: A minor, F, C, G
#define L(k)  { sid::key::k, LEAD }
static const sid::step lead_a[16] = { L(e5), REST, REST, REST, L(a5), REST, L(g5), REST, L(e5), REST, REST, REST, L(d5), REST, L(c5), REST };
static const sid::step lead_f[16] = { L(c5), REST, REST, REST, L(a4), REST, L(c5), REST, L(f5), REST, REST, REST, L(e5), REST, L(c5), REST };
static const sid::step lead_c[16] = { L(e5), REST, L(g5), REST, L(c6), REST, REST, REST, L(b5), REST, L(g5), REST, L(e5), REST, REST, REST };
static const sid::step lead_g[16] = { L(d5), REST, REST, REST, L(g5), REST, REST, REST, L(b5), REST, L(a5), REST, L(g5), REST, L(d5), REST };
static const sid::step lead_end[16] = { L(a5), REST, REST, REST, REST, REST, REST, REST, OFF, REST, REST, REST, REST, REST, REST, REST };
#undef L

#undef REST
#undef OFF
#undef K
#undef S
#undef H

enum { P_BEAT = 0, P_FILL, P_STOP, P_BASS, P_BASS_END, P_CHORD, P_CHORD_END, P_A, P_F, P_C, P_G, P_LEAD_END };
static const sid::step* const patterns[] = {
  beat, fill, stop, bass_line, bass_end, chord, chord_end, lead_a, lead_f, lead_c, lead_g, lead_end
};

// the song: one row per bar, { pattern, transposition } for the tracks drums, bass, organ, lead
static const sid::slot order[] = {
  { P_BEAT, 0 }, { P_BASS,  0 }, { P_CHORD,  0 }, { sid::no_pattern, 0 },     // A minor
  { P_BEAT, 0 }, { P_BASS, -4 }, { P_CHORD, -4 }, { sid::no_pattern, 0 },     // F
  { P_BEAT, 0 }, { P_BASS,  3 }, { P_CHORD,  3 }, { sid::no_pattern, 0 },     // C
  { P_FILL, 0 }, { P_BASS, -2 }, { P_CHORD, -2 }, { sid::no_pattern, 0 },     // G
  { P_BEAT, 0 }, { P_BASS,  0 }, { P_CHORD,  0 }, { P_A, 0 },
  { P_BEAT, 0 }, { P_BASS, -4 }, { P_CHORD, -4 }, { P_F, 0 },
  { P_BEAT, 0 }, { P_BASS,  3 }, { P_CHORD,  3 }, { P_C, 0 },
  { P_FILL, 0 }, { P_BASS, -2 }, { P_CHORD, -2 }, { P_G, 0 },
  { P_STOP, 0 }, { P_BASS_END, 0 }, { P_CHORD_END, 0 }, { P_LEAD_END, 0 }
};

static const sid::song song = {
  patches, patterns, order,
  9U,       // rows
  4U,       // tracks
  16U,      // steps per pattern
  125U      // [ms] per step: sixteenth notes at 120 beats per minute
};


static bool play(sid::output& out)
{
  bool ok = out.open(example::rate);

  // as it is
  ok = ok && sid::play(out, song);
  ok = ok && out.pause(500U);

  // through the effect units: sequencer -> chorus -> delay -> reverb, the last one is played
  sid::sequencer music(out.rate(), song);
  sid::chorus<> wide(out.rate(), music);                    // 256 frames: 512 bytes
  wide.set_mix(220U, 110U);

  sid::delay<2048, std::int8_t> echo(out.rate(), wide);     // 8 bit, 2 KB: up to 185 ms
  echo.set_time(125U);                                      // one step
  echo.set_feedback(100U);
  echo.set_damping(120U);
  echo.set_mix(255U, 60U);

  sid::reverb<1024> room(out.rate(), echo);                 // 2 KB: a room larger than the default
  room.set_size(170U);
  room.set_mix(200U, 90U);

  ok = ok && out.play(room);
  out.close();
  return ok;
}


int main(int argc, char** argv)
{
  return example::run(argc, argv, "20_nineties", &play, 2U);
}
