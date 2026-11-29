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
// \brief sid extension: music made of a number
//        A jam improvises a tune on the synthesizer (synth.h): a lead, a bass, chords and drums on its four
//        voices. All of it comes from a seed - the same seed is the same tune, note for note, at every sample
//        rate; another seed is another tune. No song is stored: music for a game, a device or a queue in 2 KB.
//          jam(rate, seed, bars, step_ms, steps, parts)    the tune as a source
//          sid::play_jam(out, seed, bars, ...)             plays a tune on an open output, to its end
//        seed      the tune: its key and mode, its chords, its sounds and every note
//        bars      its length; 0 (the default of jam): it never ends, and goes on with new ideas
//        step_ms   its speed, the duration of a step: 125 = sixteenth notes at 120 beats per minute
//        steps     steps of a bar: 16 = 4/4, 12 = 3/4, 4 .. 32
//        parts     what sounds: jam_lead | jam_bass | jam_chords | jam_drums. The tune is the same whatever
//                  sounds: jam_lead alone is the melody of the whole
//        How a tune is made - nothing of it is new, it is what makes random notes sound composed:
//          the numbers     xorshift (G. Marsaglia, 2003), the generator of the noise of the synthesizer
//          the harmony     a mode and one of its proven progressions of four chords, a chord per bar
//          the rhythms     Euclidean rhythms (G. Toussaint, 2005): the notes of a bar spread as evenly as possible
//          the melody      a walk on the pentatonic scale of the mode, in steps more than in leaps, which lands
//                          on a note of the chord on the strong beats
//          the form        sections of eight bars, two phrases of four: a motif, the motif again on the next
//                          chord with another end, something else, the motif and a long last note
//        A tune with bars ends with its tonic and fades; without bars the jam is a source that never ends.
//        Integer only, no heap. One task: render() is called from the task that plays.
//
//          sid::play_jam(out, 1234U);                // 16 bars of tune 1234
//
//          sid::jam music(out.rate(), 1234U);        // the same tune, for as long as it is played
//          out.play(music, 20U);                     // in the loop of the app - or the jam is an input of a mixer
//
///////////////////////////////////////////////////////////////////////////////

#ifndef _SID_EXT_JAM_H_
#define _SID_EXT_JAM_H_

#include "../synth.h"

// longest time the last notes of a tune may take to fade [ms]: the tune ends then
#ifndef SID_JAM_TAIL_MS
#define SID_JAM_TAIL_MS         2000U
#endif


namespace sid {

// parts of the music. Several can be combined with |
typedef enum tag_jam_type {
  jam_lead   = 1,     // the melody
  jam_bass   = 2,     // the bass
  jam_chords = 4,     // the chords
  jam_drums  = 8,     // kick, snare and hi-hat
  jam_all    = 15     // all of them
} jam_type;


namespace detail {

const std::uint32_t jam_steps_min = 4U;       // steps of a bar
const std::uint32_t jam_steps_max = 32U;
const std::uint32_t jam_ms_min    = 20U;      // duration of a step [ms]
const std::uint32_t jam_ms_max    = 2000U;

const std::size_t   jam_voice_lead   = 0U;    // voices of the parts
const std::size_t   jam_voice_bass   = 1U;
const std::size_t   jam_voice_chords = 2U;
const std::size_t   jam_voice_drums  = 3U;

const std::uint32_t jam_low_lead   = 55U;     // lowest key of the tonic of the lead (g3), of the chords (a3) and
const std::uint32_t jam_low_chords = 57U;     // of the bass (a1): the octave above it has the roots
const std::uint32_t jam_low_bass   = 33U;
const std::uint32_t jam_rung_max   = 10U;     // range of the lead: two octaves of its scale, five steps each
const std::int32_t  jam_reach      = 4;       // steps of that scale a motif goes up and down from its first note

const std::uint32_t jam_key_kick  = 57U;      // keys of the drums: the pitch of the kick, the color of the noise
const std::uint32_t jam_key_snare = 78U;
const std::uint32_t jam_key_hat   = 102U;

// modes: semitones of the seven degrees above the tonic
const std::uint8_t jam_modes[4][7] = {
  { 0U, 2U, 4U, 5U, 7U, 9U, 11U },      // major
  { 0U, 2U, 3U, 5U, 7U, 8U, 10U },      // minor
  { 0U, 2U, 3U, 5U, 7U, 9U, 10U },      // dorian
  { 0U, 2U, 4U, 5U, 7U, 9U, 10U }       // mixolydian
};

// degrees of a mode the lead plays, its pentatonic scale: no two of its notes are a semitone apart
const std::uint8_t jam_scales[4][5] = {
  { 0U, 1U, 2U, 4U, 5U },
  { 0U, 2U, 3U, 4U, 6U },
  { 0U, 2U, 3U, 4U, 6U },
  { 0U, 1U, 2U, 4U, 5U }
};

// progressions of a mode: the degree of the chord of each bar of a phrase
const std::uint8_t jam_progressions[4][4][4] = {
  { { 0U, 4U, 5U, 3U }, { 5U, 3U, 0U, 4U }, { 0U, 5U, 3U, 4U }, { 0U, 3U, 5U, 4U } },     // I V vi IV    vi IV I V     I vi IV V      I IV vi V
  { { 0U, 5U, 2U, 6U }, { 0U, 6U, 5U, 6U }, { 0U, 3U, 5U, 6U }, { 0U, 2U, 6U, 5U } },     // i VI III VII i VII VI VII  i iv VI VII    i III VII VI
  { { 0U, 3U, 0U, 3U }, { 0U, 6U, 3U, 0U }, { 0U, 2U, 6U, 3U }, { 0U, 3U, 6U, 0U } },     // i IV i IV    i VII IV i    i III VII IV   i IV VII i
  { { 0U, 6U, 3U, 0U }, { 0U, 3U, 6U, 3U }, { 0U, 6U, 0U, 3U }, { 0U, 4U, 6U, 3U } }      // I VII IV I   I IV VII IV   I VII I IV     I v VII IV
};

// moves of the lead on its scale from one note to the next: a step as a rule, the same note or a leap at times
const std::int8_t jam_moves[16] = { -1, -1, -1, -1, -1, 1, 1, 1, 1, 1, 0, 0, -2, -2, 2, 2 };

// The sounds. Their levels are made for each other: the loudest moments of the four parts together stay below
// full scale (a narrow pulse swings further than its level says)

//                               wave          level attack decay sustain release pulse pwm lfo: rate delay vibrato sweep glide  arpeggio     ms  mod     pitch  filter    reson. cutoff end ms

// lead: a square with a vibrato that sets in, a pulse of changing width, a flute, a soft sawtooth
const patch jam_leads[4] = {
  {                              osc_pulse,     66U,   3U,  300U,  150U,  120U,  128U,  0U,      55U,  20U,    30U,     0,   0U, { 0U,  0U },  0U, mod_none,  0, filter_off,  0U,    0U, 0U, 0U, nullptr },
  {                              osc_pulse,     48U,   3U,  300U,  160U,  120U,  112U, 32U,      35U,   0U,     0U,     0,   0U, { 0U,  0U },  0U, mod_none,  0, filter_off,  0U,    0U, 0U, 0U, nullptr },
  {                              osc_triangle,  68U,  12U,  300U,  190U,  150U,    0U,  0U,      50U,  25U,    25U,     0,   0U, { 0U,  0U },  0U, mod_none,  0, filter_off,  0U,    0U, 0U, 0U, nullptr },
  {                              osc_saw,       60U,   8U,  250U,  150U,  110U,    0U,  0U,      55U,  25U,    20U,     0,   0U, { 0U,  0U },  0U, mod_none,  0, filter_off,  0U,    0U, 0U, 0U, nullptr }
};

// bass: a triangle, a narrow pulse, a sawtooth
const patch jam_basses[3] = {
  {                              osc_triangle,  66U,   2U,  300U,  150U,   60U,    0U,  0U,       0U,   0U,     0U,     0,   0U, { 0U,  0U },  0U, mod_none,  0, filter_off,  0U,    0U, 0U, 0U, nullptr },
  {                              osc_pulse,     44U,   2U,  200U,  120U,   50U,   64U,  0U,       0U,   0U,     0U,     0,   0U, { 0U,  0U },  0U, mod_none,  0, filter_off,  0U,    0U, 0U, 0U, nullptr },
  {                              osc_saw,       58U,   2U,  200U,  120U,   50U,    0U,  0U,       0U,   0U,     0U,     0,   0U, { 0U,  0U },  0U, mod_none,  0, filter_off,  0U,    0U, 0U, 0U, nullptr }
};

// chords: all notes of a chord on one voice as a fast arpeggio (the jam sets the notes), and one note at a time
const patch jam_chords_fast  = { osc_pulse,     26U,   2U,  500U,  110U,  150U,   96U, 32U,       8U,   0U,     0U,     0,   0U, { 4U,  7U }, 22U, mod_none,  0, filter_off,  0U,    0U, 0U, 0U, nullptr };
const patch jam_chords_plain = { osc_pulse,     32U,   1U,  220U,    0U,   90U,   96U,  0U,       0U,   0U,     0U,     0,   0U, { 0U,  0U },  0U, mod_none,  0, filter_off,  0U,    0U, 0U, 0U, nullptr };

// drums: a triangle that falls, noise that gets darker, a tick of bright noise
const patch jam_kick         = { osc_triangle,  66U,   0U,  140U,    0U,   40U,    0U,  0U,       0U,   0U,     0U,  -300,   0U, { 0U,  0U },  0U, mod_none,  0, filter_off,  0U,    0U, 0U, 0U, nullptr };
const patch jam_snare        = { osc_noise,     50U,   0U,  110U,    0U,   40U,    0U,  0U,       0U,   0U,     0U,   -60,   0U, { 0U,  0U },  0U, mod_none,  0, filter_off,  0U,    0U, 0U, 0U, nullptr };
const patch jam_hat          = { osc_noise,     22U,   0U,   35U,    0U,   20U,    0U,  0U,       0U,   0U,     0U,     0,   0U, { 0U,  0U },  0U, mod_none,  0, filter_off,  0U,    0U, 0U, 0U, nullptr };

} // namespace detail


// makes music of a seed: a source that ends after its bars, or never without them
class jam : public source
{
private:
  synth           synth_;
  patch           chords_;                          // sound of the chords: its arpeggio is the chord of the bar
  std::uint32_t   random_;                          // state of the generator, never 0
  std::uint32_t   bars_;                            // bars of the tune, 0 = it never ends
  std::uint32_t   steps_;                           // steps of a bar
  std::uint32_t   step_ms_;                         // duration of a step [ms]
  std::uint32_t   parts_;                           // jam_type bits: the parts that sound
  std::uint32_t   bar_;                             // position of the next step
  std::uint32_t   step_;
  std::uint32_t   left_;                            // frames left of the current step
  std::uint32_t   fraction_;                        // [1 / 1000 frame] carried to the next step
  std::uint32_t   tail_;                            // [ms] of the fading end so far
  std::uint32_t   rhythm_;                          // motif: the steps at which a note starts, bit n = step n
  std::uint32_t   starts_;                          // lead in this bar: the steps at which a note starts
  std::uint32_t   rests_;                           // lead in this bar: the steps at which the note ends
  std::int8_t     motif_[detail::jam_steps_max];    // motif: its notes, in steps of the scale from the first one
  std::uint8_t    line_[detail::jam_steps_max];     // lead in this bar: the keys of its notes
  std::uint8_t    tonic_;                           // 0 (C) .. 11 (B)
  std::uint8_t    mode_;                            // index of the mode
  std::uint8_t    progression_;                     // index of the progression of the mode
  std::uint8_t    lead_;                            // index of the sound of the lead
  std::uint8_t    bass_;                            // index of the sound of the bass
  std::uint8_t    degree_;                          // chord of this bar: its degree in the mode
  std::uint8_t    home_;                            // section: step of the scale the lead plays around
  std::uint8_t    bass_style_;                      // section: 0 .. 3, see play()
  std::uint8_t    hat_style_;                       // section: 0 .. 2, see play()
  bool            fast_;                            // section: the chords are arpeggios
  bool            drums_;                           // section: it has drums
  bool            ended_;                           // all bars are played

public:
  /**
   * \param sample_rate Sample rate of the output [Hz]
   * \param seed The tune: the same seed is the same tune
   * \param bars Bars of the tune, 0 = it never ends
   * \param step_ms Duration of a step [ms]: 125 = sixteenth notes at 120 beats per minute, 20 .. 2000
   * \param steps Steps of a bar: 16 = 4/4, 12 = 3/4, 4 .. 32
   * \param parts The parts that sound: jam_type, or several combined with |
   */
  jam(std::uint32_t sample_rate, std::uint32_t seed, std::uint32_t bars = 0U,
      std::uint32_t step_ms = 125U, std::uint32_t steps = 16U, std::uint32_t parts = jam_all)
    : synth_(sample_rate)
    , chords_(detail::jam_chords_fast)
    , random_(seed)
    , bars_(bars)
    , steps_((steps < detail::jam_steps_min) ? detail::jam_steps_min : ((steps > detail::jam_steps_max) ? detail::jam_steps_max : steps))
    , step_ms_((step_ms < detail::jam_ms_min) ? detail::jam_ms_min : ((step_ms > detail::jam_ms_max) ? detail::jam_ms_max : step_ms))
    , parts_(parts)
    , bar_(0U)
    , step_(0U)
    , left_(0U)
    , fraction_(0U)
    , tail_(0U)
    , rhythm_(1U)
    , starts_(0U)
    , rests_(0U)
    , tonic_(0U)
    , mode_(0U)
    , progression_(0U)
    , lead_(0U)
    , bass_(0U)
    , degree_(0U)
    , home_(0U)
    , bass_style_(0U)
    , hat_style_(0U)
    , fast_(true)
    , drums_(false)
    , ended_(false)
  {
    for (std::uint32_t i = 0U; i < detail::jam_steps_max; ++i) {
      motif_[i] = 0;
      line_[i]  = 0U;
    }

    // seeds that are close to each other shall be tunes that are not: all bits of the seed get into the state
    // (the last step of MurmurHash3, A. Appleby)
    random_ ^= random_ >> 16U;
    random_ *= 0x85EBCA6BUL;
    random_ ^= random_ >> 13U;
    random_ *= 0xC2B2AE35UL;
    random_ ^= random_ >> 16U;
    if (random_ == 0U) {
      random_ = 0x2545F491UL;
    }

    // what the whole tune keeps
    tonic_       = static_cast<std::uint8_t>(random(12U));
    mode_        = static_cast<std::uint8_t>(random(4U));
    progression_ = static_cast<std::uint8_t>(random(4U));
    lead_        = static_cast<std::uint8_t>(random(4U));
    bass_        = static_cast<std::uint8_t>(random(3U));
  }


  /**
   * Produce the next frames
   * \return Frames produced: less than 'frames' when the tune has ended
   */
  virtual std::size_t render(std::int16_t* stereo, std::size_t frames)
  {
    std::size_t n = 0U;
    while (n < frames) {
      if ((left_ == 0U) && !next()) {
        break;
      }
      const std::size_t part = ((frames - n) < left_) ? (frames - n) : left_;
      (void)synth_.render(&stereo[n * 2U], part);
      n     += part;
      left_ -= static_cast<std::uint32_t>(part);
    }
    return n;
  }


private:
  // the next random number: xorshift
  std::uint32_t random()
  {
    random_ ^= random_ << 13U;
    random_ ^= random_ >> 17U;
    random_ ^= random_ << 5U;
    return random_;
  }


  // a random number below 'range' (up to 65536)
  std::uint32_t random(std::uint32_t range)
  {
    return ((random() >> 16U) * range) >> 16U;
  }


  static std::uint32_t bit(std::uint32_t number)
  {
    return static_cast<std::uint32_t>(1U) << number;
  }


  // semitones from a degree of the mode up to the degree 'above' degrees higher
  std::uint32_t interval(std::uint32_t degree, std::uint32_t above) const
  {
    const std::uint32_t upper = degree + above;
    return (((upper / 7U) * 12U) + detail::jam_modes[mode_][upper % 7U]) - detail::jam_modes[mode_][degree];
  }


  // key of a degree of the mode in the octave that starts at the key 'lowest'
  std::uint32_t key_of(std::uint32_t degree, std::uint32_t lowest) const
  {
    const std::uint32_t pitch = static_cast<std::uint32_t>(tonic_) + detail::jam_modes[mode_][degree];
    return lowest + ((pitch + 12U - (lowest % 12U)) % 12U);
  }


  // key of a step of the scale of the lead: five steps are an octave
  std::uint32_t lead_key(std::uint32_t rung) const
  {
    return key_of(0U, detail::jam_low_lead) + ((rung / 5U) * 12U) + detail::jam_modes[mode_][detail::jam_scales[mode_][rung % 5U]];
  }


  // true if a step of the scale of the lead is a note of the chord of this bar
  bool in_chord(std::uint32_t rung) const
  {
    const std::uint32_t degree = detail::jam_scales[mode_][rung % 5U];
    return (degree == degree_) || (degree == ((degree_ + 2U) % 7U)) || (degree == ((degree_ + 4U) % 7U));
  }


  // the step of the scale of the lead next to 'rung' that is a note of the chord. Every chord has a note in the
  // scale, so there is one within an octave: two steps away at most, more only at the ends of the range
  std::uint32_t to_chord(std::uint32_t rung) const
  {
    for (std::uint32_t distance = 0U; distance <= 4U; ++distance) {
      if (((rung + distance) <= detail::jam_rung_max) && in_chord(rung + distance)) {
        return rung + distance;
      }
      if ((rung >= distance) && in_chord(rung - distance)) {
        return rung - distance;
      }
    }
    return rung;
  }


  /**
   * Euclidean rhythm: notes spread over the steps of a bar as evenly as steps allow
   * \param notes Number of notes
   * \param turn Steps the rhythm is turned by
   * \return The steps at which a note starts, bit n = step n
   */
  std::uint32_t euclid(std::uint32_t notes, std::uint32_t turn) const
  {
    std::uint32_t rhythm = 0U;
    for (std::uint32_t i = 0U; i < steps_; ++i) {
      if ((((i + turn) * notes) % steps_) < notes) {
        rhythm |= bit(i);
      }
    }
    return rhythm;
  }


  /**
   * Invent a line of one bar: a rhythm, and a walk on the scale
   * \param notes Out: for every step the steps of the scale from the first note
   * \param count Number of notes
   * \return The rhythm; its first note is at step 0
   */
  std::uint32_t invent(std::int8_t* notes, std::uint32_t count)
  {
    const std::uint32_t rhythm = euclid(count, random(steps_)) | 1U;
    std::int32_t at   = 0;
    std::int32_t last = 0;
    for (std::uint32_t i = 0U; i < steps_; ++i) {
      if ((i != 0U) && ((rhythm & bit(i)) != 0U)) {
        std::int32_t move = detail::jam_moves[random(16U)];
        if ((last > 1) || (last < -1)) {
          move = (last > 0) ? -1 : 1;       // a leap is followed by a step back
        }
        if (((at + move) > detail::jam_reach) || ((at + move) < -detail::jam_reach)) {
          move = -move;
        }
        at  += move;
        last = move;
      }
      notes[i] = static_cast<std::int8_t>(at);
    }
    return rhythm;
  }


  /**
   * Write a line into this bar. Its notes on the first beat and on the one in the middle become notes of the chord
   * \param rhythm The steps at which a note starts
   * \param notes For every step the steps of the scale from the first note
   * \param around Step of the scale of the first note
   * \param until The steps before this one are written
   */
  void place(std::uint32_t rhythm, const std::int8_t* notes, std::uint32_t around, std::uint32_t until)
  {
    const std::uint32_t middle = (steps_ / 8U) * 4U;
    const std::int32_t  first  = static_cast<std::int32_t>(to_chord(around));
    for (std::uint32_t i = 0U; i < until; ++i) {
      if ((rhythm & bit(i)) != 0U) {
        std::int32_t rung = first + notes[i];
        rung = (rung < 0) ? 0 : ((rung > static_cast<std::int32_t>(detail::jam_rung_max)) ? static_cast<std::int32_t>(detail::jam_rung_max) : rung);
        if ((i == 0U) || (i == middle)) {
          rung = static_cast<std::int32_t>(to_chord(static_cast<std::uint32_t>(rung)));
        }
        line_[i] = static_cast<std::uint8_t>(lead_key(static_cast<std::uint32_t>(rung)));
        starts_ |= bit(i);
      }
    }
  }


  // a new section: its motif, and how the parts play in it
  void section()
  {
    rhythm_     = invent(motif_, (steps_ / 4U) + 1U + random((steps_ / 4U) + 1U));     // 5 .. 9 notes in 16 steps
    home_       = static_cast<std::uint8_t>(3U + random(3U));
    bass_style_ = static_cast<std::uint8_t>(random(4U));
    hat_style_  = static_cast<std::uint8_t>(random(3U));
    fast_       = (random(2U) != 0U);
    drums_      = (random(4U) != 0U);
    chords_     = fast_ ? detail::jam_chords_fast : detail::jam_chords_plain;
  }


  // the chord of a bar: the notes of the arpeggio are its third and its fifth
  void harmony(std::uint32_t degree)
  {
    degree_        = static_cast<std::uint8_t>(degree);
    chords_.arp[0] = static_cast<std::uint8_t>(interval(degree, 2U));
    chords_.arp[1] = static_cast<std::uint8_t>(interval(degree, 4U));
  }


  // the bar that starts: its chord, and the line of the lead by the place of the bar in its phrase
  void compose()
  {
    const std::uint32_t phrase = bar_ % 4U;
    if ((bar_ % 8U) == 0U) {
      section();
    }
    harmony(detail::jam_progressions[mode_][progression_][phrase]);

    starts_ = 0U;
    rests_  = 0U;
    if (phrase == 1U) {
      // the motif on the next chord, its last note is another one
      std::int8_t   varied[detail::jam_steps_max];
      std::uint32_t last = 0U;
      for (std::uint32_t i = 0U; i < detail::jam_steps_max; ++i) {
        varied[i] = motif_[i];
        last      = ((i < steps_) && ((rhythm_ & bit(i)) != 0U)) ? i : last;
      }
      varied[last] = static_cast<std::int8_t>(varied[last] + ((random(2U) != 0U) ? 1 : -1));
      place(rhythm_, varied, home_, steps_);
    }
    else if (phrase == 2U) {
      // something else, higher
      std::int8_t         other[detail::jam_steps_max];
      const std::uint32_t rhythm = invent(other, (steps_ / 4U) + 1U + random((steps_ / 4U) + 1U));
      place(rhythm, other, home_ + 2U, steps_);
    }
    else {
      const std::uint32_t middle = (steps_ / 8U) * 4U;
      place(rhythm_, motif_, home_, (phrase == 3U) ? middle : steps_);
      if (phrase == 3U) {
        // the phrase ends with a long note of the chord; a section with the tonic, where the chord has it
        std::uint32_t rung = to_chord(home_);
        if (((bar_ % 8U) == 7U) && in_chord(5U)) {
          rung = 5U;
        }
        line_[middle] = static_cast<std::uint8_t>(lead_key(rung));
        starts_ |= bit(middle);
      }
    }

    // a note of three steps and more ends a step before the next one, a long one two: the line breathes
    std::uint32_t next_start = steps_;
    for (std::uint32_t i = steps_; i > 0U; --i) {
      if ((starts_ & bit(i - 1U)) != 0U) {
        const std::uint32_t length = next_start - (i - 1U);
        if (length >= 3U) {
          rests_ |= bit(next_start - ((length >= 6U) ? 2U : 1U));
        }
        next_start = i - 1U;
      }
    }
  }


  // start a note of a part, if the part sounds
  void start(std::uint32_t part, std::size_t voice, const patch& sound, std::uint32_t number)
  {
    if ((parts_ & part) != 0U) {
      synth_.note_on(voice, sound, number);
    }
  }


  // the notes of the step that starts
  void play()
  {
    const std::uint32_t here = bit(step_);
    const std::uint32_t beat = step_ / 4U;      // a beat has four steps
    const std::uint32_t tick = step_ % 4U;

    // lead: its line
    if ((starts_ & here) != 0U) {
      start(jam_lead, detail::jam_voice_lead, detail::jam_leads[lead_], line_[step_]);
    }
    else if ((rests_ & here) != 0U) {
      synth_.note_off(detail::jam_voice_lead);
    }

    // bass: the root of the chord
    const std::uint32_t root  = key_of(degree_, detail::jam_low_bass);
    const patch&        deep  = detail::jam_basses[bass_];
    const std::uint32_t fifth = root + interval(degree_, 4U);
    if (bass_style_ == 0U) {
      // eighth notes, short
      if ((tick % 2U) == 0U) {
        start(jam_bass, detail::jam_voice_bass, deep, root);
      }
      else {
        synth_.note_off(detail::jam_voice_bass);
      }
    }
    else if (bass_style_ == 1U) {
      // eighth notes: the root on the beat, its octave between the beats
      if ((tick % 2U) == 0U) {
        start(jam_bass, detail::jam_voice_bass, deep, root + ((tick == 2U) ? 12U : 0U));
      }
      else {
        synth_.note_off(detail::jam_voice_bass);
      }
    }
    else if (bass_style_ == 2U) {
      // three notes in two beats, 3 + 3 + 2 steps: root, root, fifth
      const std::uint32_t at = step_ % 8U;
      if ((at == 0U) || (at == 3U)) {
        start(jam_bass, detail::jam_voice_bass, deep, root);
      }
      else if (at == 6U) {
        start(jam_bass, detail::jam_voice_bass, deep, fifth);
      }
      else if ((at == 2U) || (at == 5U)) {
        synth_.note_off(detail::jam_voice_bass);
      }
    }
    else {
      // long notes: the root for two beats, the fifth below it leads to the next bar
      if ((tick == 0U) && ((beat % 2U) == 0U)) {
        start(jam_bass, detail::jam_voice_bass, deep, root);
      }
      else if ((step_ + 2U) == steps_) {
        start(jam_bass, detail::jam_voice_bass, deep, fifth - 12U);
      }
    }

    // chords: an arpeggio that is held for two beats, or the notes of the chord one after the other
    const std::uint32_t chord = key_of(degree_, detail::jam_low_chords);
    if (fast_) {
      if ((tick == 0U) && ((beat % 2U) == 0U)) {
        start(jam_chords, detail::jam_voice_chords, chords_, chord);
      }
    }
    else if ((tick % 2U) == 0U) {
      const std::uint32_t turn = (step_ / 2U) % 4U;     // root, third, fifth, third
      start(jam_chords, detail::jam_voice_chords, chords_, chord + ((turn == 0U) ? 0U : chords_.arp[(turn == 2U) ? 1U : 0U]));
    }

    // drums: kick and snare take turns on the beats, the hi-hat is between them; a roll ends a section
    if (drums_) {
      const std::uint32_t to_end = steps_ - step_;
      if (tick == 0U) {
        const bool kick = ((beat % 2U) == 0U);
        start(jam_drums, detail::jam_voice_drums, kick ? detail::jam_kick : detail::jam_snare, kick ? detail::jam_key_kick : detail::jam_key_snare);
      }
      else if (((bar_ % 8U) == 7U) && (to_end <= 2U)) {
        start(jam_drums, detail::jam_voice_drums, detail::jam_snare, detail::jam_key_snare);
      }
      else if ((hat_style_ == 2U) || ((hat_style_ == 1U) && (tick == 2U)) || ((hat_style_ == 0U) && (tick == 2U) && ((beat % 2U) == 1U))) {
        start(jam_drums, detail::jam_voice_drums, detail::jam_hat, detail::jam_key_hat);
      }
    }
  }


  // the end of a tune: its tonic on all parts
  void close()
  {
    chords_ = detail::jam_chords_fast;
    harmony(0U);
    start(jam_lead,   detail::jam_voice_lead,   detail::jam_leads[lead_],  lead_key(5U));
    start(jam_bass,   detail::jam_voice_bass,   detail::jam_basses[bass_], key_of(0U, detail::jam_low_bass));
    start(jam_chords, detail::jam_voice_chords, chords_,                   key_of(0U, detail::jam_low_chords));
    start(jam_drums,  detail::jam_voice_drums,  detail::jam_kick,          detail::jam_key_kick);
  }


  // the next piece of the tune: a step, its last chord, or 10 ms of the fading end; \return false when it has ended
  bool next()
  {
    if (ended_) {
      // the last notes end and fade
      if (tail_ == 0U) {
        synth_.all_off();
      }
      if (synth_.silent() || (tail_ >= SID_JAM_TAIL_MS)) {
        return false;
      }
      tail_ += 10U;
      left_  = synth_.rate() / 100U;
      return true;
    }

    std::uint32_t ms = step_ms_;
    if ((bars_ != 0U) && (bar_ >= bars_)) {
      close();
      ms    *= (steps_ + 1U) / 2U;      // the last chord sounds for half a bar
      ended_ = true;
    }
    else {
      if (step_ == 0U) {
        compose();
      }
      play();
      if (++step_ >= steps_) {
        step_ = 0U;
        ++bar_;
      }
    }

    // its duration in frames; the fractions add up, so a tune is as long as its steps say
    fraction_ += ms * (synth_.rate() % 1000U);
    left_      = (ms * (synth_.rate() / 1000U)) + (fraction_ / 1000U);
    fraction_ %= 1000U;
    return true;
  }
};


/**
 * Play a tune on an open output, to its end; returns when it is queued
 * \param out The output
 * \param seed The tune: the same seed is the same tune
 * \param bars Bars of the tune (0 = for ever: never returns)
 * \param step_ms Duration of a step [ms]: 125 = sixteenth notes at 120 beats per minute
 * \param steps Steps of a bar: 16 = 4/4
 * \param parts The parts that sound: jam_type, or several combined with |
 * \return False if the output is not open or the device failed
 */
inline bool play_jam(output& out, std::uint32_t seed, std::uint32_t bars = 16U,
                     std::uint32_t step_ms = 125U, std::uint32_t steps = 16U, std::uint32_t parts = jam_all)
{
  if (out.rate() == 0U) {
    return false;
  }
  jam music(out.rate(), seed, bars, step_ms, steps, parts);
  return out.play(music);
}

} // namespace sid

#endif  // _SID_EXT_JAM_H_
