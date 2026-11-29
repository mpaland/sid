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
// \brief sid example 21: trance pop of the late 90s on a small board
//        The 90s did not sound like oscillators: every instrument was a sample in the ROM of a synthesizer, and
//        all of it went through chorus and reverb. So here no voice plays an oscillator:
//          samples     an FM electric piano that plays the hook, an FM bass on the off beats, a supersaw for
//                      the pads and the drums of the drum machines (data/trance.h, made by data/make_trance.py):
//                      13.3 KB of flash
//          voices      eight instead of four (SID_VOICES): kick, clap, hat, bass, the piano and a chord of three
//          song        A minor, F, C, G at 136 beats per minute: a breakdown with held pads and the piano, a roll
//                      of claps, then the drop - four on the floor, open hats on the off beats, the bass between
//                      the kicks and the pads cut into eighths through a closing low pass
//          effects     a chorus and a reverb, both with lines of 16 bit
//        Written as the firmware of a microcontroller: constant data in the flash, the objects static, a loop
//        that plays slices of 20 ms. RAM: 3.6 KB for synthesizer, chorus and reverb, and 256 bytes of stack
//        while out.play() runs. On a board the device is the DAC / I2S of the board (see "Porting" in the
//        readme) and the song loops for ever; here it plays once into a stereo WAV file.
//
///////////////////////////////////////////////////////////////////////////////

// eight voices: kick, clap, hat, bass, piano and three notes of the pads. Defined before any sid header
#define SID_VOICES      8U

#include <cstdio>

#include "sid/src/sequencer.h"
#include "sid/src/ext/fx.h"
#include "data/trance.h"

#include "common.h"


// an instrument that plays a sample
static sid::patch sampled(const sid::recording& recording, std::uint8_t level, std::uint16_t attack, std::uint16_t decay,
                          std::uint8_t sustain, std::uint16_t release)
{
  sid::patch p = { };
  p.wave    = sid::osc_sample;
  p.pcm     = &recording;
  p.level   = level;
  p.attack  = attack;
  p.decay   = decay;
  p.sustain = sustain;
  p.release = release;
  return p;
}


// the pads of the drop: short chords, the low pass closes on each one (the synthesizer has one filter, only
// these use it)
static sid::patch gate()
{
  sid::patch p = sampled(trance::supersaw, 30U, 1U, 150U, 0U, 50U);
  p.filter     = sid::filter_low;
  p.resonance  = 90U;
  p.cutoff     = 6000U;
  p.cutoff_end = 900U;
  p.cutoff_ms  = 140U;
  return p;
}


static const sid::patch patches[] = {
  sampled(trance::kick,  120U, 0U, 0U, 255U, 20U),        // drums: the sample ends the note
  sampled(trance::clap,   80U, 0U, 0U, 255U, 20U),
  sampled(trance::hat,    34U, 0U, 40U, 0U, 20U),         // closed: the same sample, cut short
  sampled(trance::hat,    40U, 0U, 0U, 255U, 20U),        // open: until the closed hat after it chokes it
  sampled(trance::bass,   90U, 1U, 250U, 60U, 40U),
  sampled(trance::epiano, 60U, 1U, 1500U, 0U, 300U),      // the piano fades while the key is held
  sampled(trance::supersaw, 22U, 300U, 0U, 255U, 700U),   // the pads of the breakdown: slow in, slow out
  gate()
};
enum { KICK = 0, CLAP, CLOSED, OPEN, BASS, PIANO, PAD, GATE };

// one bar of 16 steps. Bass and pads are written for A minor, the order moves them to the other chords
#define __        { sid::key::hold, 0U }
#define OFF       { sid::key::off,  0U }
#define K         { sid::key::c4, KICK }
#define C(k)      { sid::key::k, CLAP }
#define HC        { sid::key::c4, CLOSED }
#define HO        { sid::key::c4, OPEN }
#define B         { sid::key::a2, BASS }
#define P(k)      { sid::key::k, PIANO }
#define G(k)      { sid::key::k, GATE }
static const sid::step kicks[16]    = { K, __, __, __, K, __, __, __, K, __, __, __, K, __, __, __ };
static const sid::step kick_end[16] = { K, __, __, __, __, __, __, __, __, __, __, __, __, __, __, __ };
static const sid::step claps[16]    = { __, __, __, __, C(c4), __, __, __, __, __, __, __, C(c4), __, __, __ };
static const sid::step roll[16]     = { C(c4), __, C(c4), __, C(c4), __, C(c4), __,           // the build up:
                                        C(c4), C(c4), C(d4), C(d4), C(e4), C(f4), C(g4), C(a4) };  // faster, higher
static const sid::step hats[16]     = { __, HC, HO, HC, __, HC, HO, HC, __, HC, HO, HC, __, HC, HO, HC };
static const sid::step line[16]     = { OFF, __, B, __, OFF, __, B, __, OFF, __, B, __, OFF, __, B, __ };
static const sid::step line_end[16] = { B, __, __, __, __, __, __, __, OFF, __, __, __, __, __, __, __ };

// the hook, one bar per chord
static const sid::step hook_a[16]   = { P(e5), __, __, P(e5), __, __, P(d5), __, P(c5), __, P(d5), __, P(e5), __, P(a4), __ };
static const sid::step hook_f[16]   = { P(c5), __, __, P(c5), __, __, P(a4), __, P(c5), __, P(d5), __, P(c5), __, P(a4), __ };
static const sid::step hook_c[16]   = { P(e5), __, __, P(e5), __, __, P(g5), __, P(e5), __, P(d5), __, P(c5), __, P(d5), __ };
static const sid::step hook_g[16]   = { P(d5), __, __, P(d5), __, __, P(b4), __, P(g4), __, P(b4), __, P(d5), __, P(e5), __ };
static const sid::step hook_end[16] = { P(a4), __, __, __, __, __, __, __, __, __, __, __, OFF, __, __, __ };

// the pads: A minor (A C E) as three tracks - held, cut into eighths, the last chord
static const sid::step low_hold[16] = { { sid::key::a3, PAD }, __, __, __, __, __, __, __, __, __, __, __, __, __, __, __ };
static const sid::step mid_hold[16] = { { sid::key::c4, PAD }, __, __, __, __, __, __, __, __, __, __, __, __, __, __, __ };
static const sid::step top_hold[16] = { { sid::key::e4, PAD }, __, __, __, __, __, __, __, __, __, __, __, __, __, __, __ };
static const sid::step low_gate[16] = { G(a3), __, G(a3), __, G(a3), __, G(a3), __, G(a3), __, G(a3), __, G(a3), __, G(a3), __ };
static const sid::step mid_gate[16] = { G(c4), __, G(c4), __, G(c4), __, G(c4), __, G(c4), __, G(c4), __, G(c4), __, G(c4), __ };
static const sid::step top_gate[16] = { G(e4), __, G(e4), __, G(e4), __, G(e4), __, G(e4), __, G(e4), __, G(e4), __, G(e4), __ };
static const sid::step low_end[16]  = { { sid::key::a3, PAD }, __, __, __, __, __, __, __, OFF, __, __, __, __, __, __, __ };
static const sid::step mid_end[16]  = { { sid::key::c4, PAD }, __, __, __, __, __, __, __, OFF, __, __, __, __, __, __, __ };
static const sid::step top_end[16]  = { { sid::key::e4, PAD }, __, __, __, __, __, __, __, OFF, __, __, __, __, __, __, __ };
#undef __
#undef OFF
#undef K
#undef C
#undef HC
#undef HO
#undef B
#undef P
#undef G

// the pads of each kind follow each other: low, mid, top
enum {
  P_KICK = 0, P_KICK_END, P_CLAP, P_ROLL, P_HAT, P_LINE, P_LINE_END,
  P_HOOK_A, P_HOOK_F, P_HOOK_C, P_HOOK_G, P_HOOK_END,
  P_HOLD, P_HOLD_MID, P_HOLD_TOP, P_GATE, P_GATE_MID, P_GATE_TOP, P_END, P_END_MID, P_END_TOP
};
static const sid::step* const patterns[] = {
  kicks, kick_end, claps, roll, hats, line, line_end,
  hook_a, hook_f, hook_c, hook_g, hook_end,
  low_hold, mid_hold, top_hold, low_gate, mid_gate, top_gate, low_end, mid_end, top_end
};

// the order: { pattern, transposition } per track - kick, clap, hat, bass, piano, pad low, mid, top.
// The transpositions make the chords: A minor (A C E), F (A C F), C (G C E), G (G B D)
#define NONE      { sid::no_pattern, 0 }
#define DRUMS     { P_KICK, 0 }, { P_CLAP, 0 }, { P_HAT, 0 }
#define AM(pads)  { P_HOOK_A, 0 }, { (pads), 0 }, { (pads) + 1, 0 }, { (pads) + 2, 0 }
#define F(pads)   { P_HOOK_F, 0 }, { (pads), 0 }, { (pads) + 1, 0 }, { (pads) + 2, 1 }
#define C(pads)   { P_HOOK_C, 0 }, { (pads), -2 }, { (pads) + 1, 0 }, { (pads) + 2, 0 }
#define G(pads)   { P_HOOK_G, 0 }, { (pads), -2 }, { (pads) + 1, -1 }, { (pads) + 2, -2 }
#define DROP      DRUMS, { P_LINE,  0 }, AM(P_GATE), \
                  DRUMS, { P_LINE, -4 }, F(P_GATE),  \
                  DRUMS, { P_LINE,  3 }, C(P_GATE),  \
                  DRUMS, { P_LINE, -2 }, G(P_GATE)
static const sid::slot order[] = {
  NONE, NONE,          NONE, NONE, AM(P_HOLD),      // the breakdown: pads and piano
  NONE, NONE,          NONE, NONE, F(P_HOLD),
  NONE, NONE,          NONE, NONE, C(P_HOLD),
  NONE, { P_ROLL, 0 }, NONE, NONE, G(P_HOLD),
  DROP,                                             // the drop, twice
  DROP,
  { P_KICK_END, 0 }, NONE, NONE, { P_LINE_END, 0 }, { P_HOOK_END, 0 }, { P_END, 0 }, { P_END_MID, 0 }, { P_END_TOP, 0 }
};
#undef NONE
#undef DRUMS
#undef AM
#undef F
#undef C
#undef G
#undef DROP

static const sid::song song = { patches, patterns, order, 13U, 8U, 16U, 110U };   // 13 bars, 136 beats per minute


// the firmware: everything static, nothing on the heap, little on the stack
static sid::sequencer    music(example::rate, song, 1U);    // once; 0 on a board: for ever
static sid::chorus<>     wide(example::rate, music);        // 256 frames: 512 bytes
static sid::reverb<1024> room(example::rate, wide);         // 1024 frames: 2 KB, a hall for the pads


static bool play(sid::output& out)
{
  std::fprintf(stderr, "21_board: RAM %u bytes (sequencer %u, chorus %u, reverb %u)\n",
               static_cast<unsigned>(sizeof(music) + sizeof(wide) + sizeof(room)), static_cast<unsigned>(sizeof(music)),
               static_cast<unsigned>(sizeof(wide)), static_cast<unsigned>(sizeof(room)));

  wide.set_delay(70U, 25U);       // 4.5 .. 9.5 ms [0.1 ms]: the chorus of the keyboards of the 90s
  wide.set_rate(6U);              // 0.6 Hz
  wide.set_mix(210U, 130U);
  room.set_size(215U);
  room.set_damping(90U);
  room.set_mix(210U, 110U);

  bool ok = out.open(example::rate);
  const std::uint64_t slice = (static_cast<std::uint64_t>(example::rate) * 20U) / 1000U;
  while (ok) {
    const std::uint64_t before = out.frames();
    ok = out.play(room, 20U);
    // here the loop of a board does its other work: buttons, a display, the beat on an LED (music.step())
    if ((out.frames() - before) < slice) {
      break;      // the song has ended and the room is silent - on a board, with loops = 0, never
    }
  }
  out.close();
  return ok;
}


int main(int argc, char** argv)
{
  return example::run(argc, argv, "21_board", &play, 2U);
}
