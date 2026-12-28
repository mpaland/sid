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
// \brief sid extension: an equalizer - the row of sliders of a hi-fi, and its switch for pop, rock and jazz
//        Eight bands, an octave apart: 63, 125, 250, 500 Hz, 1, 2, 4 and 8 kHz. Each is lifted or lowered by up
//        to 12 dB; the lowest band also moves all that is below it and the highest all that is above it. A
//        preamp in front makes room for what is lifted.
//        The sound gets to the equalizer in one of two ways, as it does to the level meter:
//          equalizer(rate, source)     an equalizer around a source: it is played in place of the source.
//                                      Sources are chained by putting one around the other:
//                                      MP3 player -> equalizer -> reverb -> level meter
//          equalizer(rate)             an equalizer without a source, for sound that is not played by a source
//                                      (the blocks of a decoder): process(stereo, frames) changes them in place
//        The rest is the same for both:
//          set(sid::eq::jazz)          a profile: the eight gains and the preamp at once
//          set_band(index, gain)       the gain of one band [0.1 dB]: -120 .. 120, 0 = the band is off
//          set_preamp(gain)            the gain in front of the bands [0.1 dB]: -120 .. 120
//          band(index), preamp()       what is set
//          frequency(index)            the frequency of a band [Hz], for what shows the sliders
//          set_bypass(on)              the sound as it is; what is set stays
//          set_rate(rate)              another sample rate: the next stream of a radio
//          clear()                     the filters are silent
//        The profiles are constants in sid::eq, 9 bytes each; only those a program uses get into it:
//          tone        flat (nothing is changed), clean, bass, treble, loudness, vocal
//          genres      pop, rock, jazz, classic, dance
//          hardware    small_speaker, piezo, headphones - for what the board drives
//        The profiles are a list as well, in this order - for a menu, or a setting that is kept by number or name:
//          sid::eq::profiles           how many there are
//          sid::eq::get(index)         a profile of the list
//          sid::eq::name(index)        its name as it is written here: "small_speaker"
//          sid::eq::find(name)         its place in the list
//        The list is a copy of all profiles, 322 bytes with the names, and only in a program that uses it.
//        The preamp of a profile is as far below 0 dB as its highest lift is above: sound of full scale stays
//        below full scale, and a profile that lifts is quieter than flat. What goes over full scale is clipped,
//        not wrapped.
//        A change while the sound plays is made in small steps (0.2 dB per 64 frames), so nothing clicks. A
//        band at 0 dB is not computed: flat costs nothing and passes the frames on bit for bit. A band whose
//        filter is above 0.4 of the sample rate is off: at 8000 Hz the bands of 4 and 8 kHz, at 11025 Hz the
//        one of 8 kHz.
//        Inside: per band and channel a state variable filter (the trapezoidal form of A. Simper, which is exact
//        and quiet down to 63 Hz at 48 kHz) - bells of one octave, a low and a high shelf. Its factors are
//        computed from the sample rate when a gain changes; the sound takes three multiplications of
//        32 x 32 -> 64 bit per band and sample, of which only the upper half is used. What a band puts out is
//        limited only where the next band has no room for it.
//        The equalizer does not own its source: the source must stay valid while the equalizer plays.
//        Integer only, no heap, 384 bytes; process() and render() need 0.7 KB of stack. One task: the
//        functions are called from the task that plays.
//
//          sid::motemp3::player music(ram, sizeof(ram), clip);
//          sid::equalizer       tone(out.rate(), music);
//          tone.set(sid::eq::rock);
//          tone.set_band(0U, 60);                            // 63 Hz: +6 dB
//          out.play(tone);                                   // the equalizer is played, not the player
//
//          sid::equalizer tone(44100U);                      // no source: the frames of a decoder
//          tone.set(sid::eq::small_speaker);
//          for (;;) {
//            const std::size_t frames = decoder.read(block, 1152U);
//            tone.process(block, frames);
//            dac.write(block, frames);
//          }
//
///////////////////////////////////////////////////////////////////////////////

#ifndef _SID_EXT_EQUALIZER_H_
#define _SID_EXT_EQUALIZER_H_

#include "../source.h"


namespace sid {

namespace eq {

// number of bands
const std::size_t bands = 8U;

// what is set at once: a gain per band and the preamp
typedef struct tag_profile {
  std::int8_t   gain[bands];    // [0.1 dB] -120 .. 120 at 63, 125, 250, 500 Hz, 1, 2, 4, 8 kHz
  std::int8_t   preamp;         // [0.1 dB] -120 .. 120
} profile;

// The profiles are constexpr: the list below is made of them when the program is compiled.
//                                         63   125   250   500    1k    2k    4k    8k   preamp
// tone
constexpr profile flat          = { {    0,    0,    0,    0,    0,    0,    0,    0 },    0 };   // nothing is changed
constexpr profile clean         = { {    0,  -10,  -30,  -20,    0,   20,   30,   20 },  -40 };   // less mud, more presence
constexpr profile bass          = { {   60,   50,   20,    0,    0,    0,    0,    0 },  -75 };
constexpr profile treble        = { {    0,    0,    0,    0,    0,   20,   40,   60 },  -65 };
constexpr profile loudness      = { {   60,   40,   10,    0,  -10,    0,   20,   50 },  -65 };   // for quiet listening
constexpr profile vocal         = { {  -60,  -30,    0,   20,   40,   40,   20,  -10 },  -50 };   // speech and song in front

// genres
constexpr profile pop           = { {  -10,   10,   30,   40,   30,   10,  -10,  -10 },  -50 };
constexpr profile rock          = { {   50,   30,  -10,  -30,  -10,   20,   40,   50 },  -60 };
constexpr profile jazz          = { {   40,   30,   10,   20,  -20,  -10,   10,   30 },  -45 };
constexpr profile classic       = { {   40,   30,   20,    0,  -10,    0,   20,   30 },  -50 };
constexpr profile dance         = { {   70,   50,   20,    0,    0,  -20,   10,   40 },  -80 };

// hardware: what the board drives
constexpr profile small_speaker = { { -120,  -60,   30,   20,    0,   20,   30,   10 },  -40 };   // no bass it cannot play
constexpr profile piezo         = { { -120, -120,  -60,    0,   20,  -30,  -40,    0 },  -15 };   // a disc, a speaker of 15 mm
constexpr profile headphones    = { {   30,   20,    0,    0,    0,   10,   20,   30 },  -35 };

// The profiles as a list, in the order above. A profile above is a constant of every source file that names it,
// so a table of pointers to them in a function of a header is not the same in every file and may not link. The
// list is a copy and the same everywhere.
const std::size_t profiles = 14U;

/**
 * A profile of the list
 * \param index 0 .. profiles - 1
 * \return The profile, flat if the list has no such place
 */
inline const profile& get(std::size_t index)
{
  static const profile list[profiles] = {
    flat, clean, bass, treble, loudness, vocal, pop, rock, jazz, classic, dance, small_speaker, piezo, headphones
  };
  return list[(index < profiles) ? index : 0U];
}

/**
 * The name of a profile of the list
 * \param index 0 .. profiles - 1
 * \return The name as it is written above: "flat", "small_speaker". An empty text if the list has no such place
 */
inline const char* name(std::size_t index)
{
  static const char list[profiles][14] = {
    "flat", "clean", "bass", "treble", "loudness", "vocal", "pop", "rock", "jazz", "classic", "dance", "small_speaker",
    "piezo", "headphones"
  };
  return (index < profiles) ? list[index] : "";
}

/**
 * The place of a profile in the list
 * \param text The name of the profile, upper and lower case as it is written above
 * \return 0 .. profiles - 1, profiles if no profile has this name
 */
inline std::size_t find(const char* text)
{
  std::size_t index = profiles;
  if (text != nullptr) {
    for (index = 0U; index < profiles; ++index) {
      const char* a = name(index);
      const char* b = text;
      for (; (*a != '\0') && (*a == *b); ++a, ++b) {
      }
      if (*a == *b) {
        break;                  // both ended
      }
    }
  }
  return index;
}

} // namespace eq


namespace detail {

// frames that are computed in one step: the size of the buffer on the stack, and the pace of a change
const std::size_t   eq_block = 64U;

// the sound inside: a sample with 9 bits behind the point, limited to twice full scale between the bands. All
// values of a filter stay below 15 times its input (the sum of its impulse response), so 32 bit never overflow
const std::uint32_t eq_bits  = 9U;
const std::int32_t  eq_limit = 65536 * 512;
const std::uint32_t eq_limit_u = 65536U * 512U;

// 1.0 of the numbers the factors are computed with: 28 bits behind the point
const std::int64_t  eq_one   = 268435456;


/**
 * Power of 2
 * \param octaves Exponent with 16 bits behind the point: -4.0 .. 4.0
 * \return 2^octaves with 28 bits behind the point, right to 0.05 %
 */
inline std::int64_t eq_exp2(std::int32_t octaves)
{
  // 2^(i / 16) with 30 bits behind the point, the values between two entries on a line
  static const std::uint32_t table[17] = {
    1073741824U, 1121280436U, 1170923762U, 1222764986U, 1276901417U, 1333434672U, 1392470869U, 1454120821U, 1518500250U,
    1585730000U, 1655936265U, 1729250827U, 1805811301U, 1885761398U, 1969251188U, 2056437387U, 2147483648U
  };
  const std::int32_t  limited = (octaves > 262143) ? 262143 : ((octaves < -262144) ? -262144 : octaves);
  const std::uint32_t lifted  = static_cast<std::uint32_t>(limited + 524288);     // 8 octaves up: positive
  const std::uint32_t part    = lifted & 0xFFFFU;
  const std::uint32_t index   = part >> 12U;
  const std::int64_t  low     = table[index];
  const std::int64_t  value   = low + (((static_cast<std::int64_t>(table[index + 1U]) - low) * static_cast<std::int64_t>(part & 0xFFFU)) / 4096);
  return (value << (lifted >> 16U)) >> 10U;
}


/**
 * The factor of a filter for its frequency: tan(pi * hz / sample_rate)
 * \param hz Frequency [Hz], up to 0.4 * sample_rate
 * \param sample_rate [Hz]
 * \return The tangent with 28 bits behind the point
 */
inline std::int32_t eq_tan(std::uint32_t hz, std::uint32_t sample_rate)
{
  // the angle with 30 bits behind the point (pi = 3373259426), then the series of sine and cosine
  const std::int64_t one   = 1073741824;
  const std::int64_t angle = (static_cast<std::int64_t>(hz) * 3373259426LL) / static_cast<std::int64_t>(sample_rate);
  const std::int64_t sq    = (angle * angle) >> 30U;
  static const std::int64_t sine_terms[5]   = { 110, 72, 42, 20, 6 };
  static const std::int64_t cosine_terms[5] = { 90, 56, 30, 12, 2 };
  std::int64_t sine   = one;
  std::int64_t cosine = one;
  for (std::size_t i = 0U; i < 5U; ++i) {
    sine   = one - (((sq * sine)   >> 30U) / sine_terms[i]);
    cosine = one - (((sq * cosine) >> 30U) / cosine_terms[i]);
  }
  sine = (angle * sine) >> 30U;
  return static_cast<std::int32_t>((sine << 28U) / cosine);
}


// the high half of a multiplication 32 x 32 -> 64: value * mant / 2^32, rounded down
inline std::int32_t eq_high(std::int32_t value, std::int32_t mant)
{
  return static_cast<std::int32_t>((static_cast<std::int64_t>(value) * mant) >> 32U);
}


// what a band is
typedef enum tag_eq_kind {
  eq_bell = 0,    // lifts or lowers one octave
  eq_shelf_low,   // and all that is below
  eq_shelf_high   // and all that is above
} eq_kind;


// the factors of a band, each -0.5 .. 0.5 with 32 bits behind the point
typedef enum tag_eq_part {
  eq_loss = 0,    // what the band pass loses per frame
  eq_feed,        // what the low pass takes of the band pass
  eq_band,        // the band pass in the output
  eq_side,        // shelves: an eighth of the low pass in the output (low shelf), or of what is above it (high shelf)
  eq_parts
} eq_part;


// what is not a fraction
typedef enum tag_eq_scale {
  eq_down = 0,    // bits the input of the band pass is shifted down by: the band pass is kept that much smaller
  eq_turn,        // whole part of what the band pass keeps: 1, 0 or -1
  eq_feed_up,     // the product of 'feed' is taken this many times: 1, 2 or 4
  eq_band_up,     // and the one of 'band': 1, 2, 4 or 8
  eq_scales
} eq_scale;


// one frame of a band; see eq_filter(). 'OP' and the sign of the three factors turn the rounding of the products
// round: + and the factors round down, - and the negative factors round up
#define SID_EQ_FRAME(slot, OP, feed_x, band_x, side_x)                                                    \
  {                                                                                                       \
    const std::int32_t in   = (slot);                                                                     \
    const std::int32_t gap  = in - second;                                                                \
    const std::int32_t t    = gap >> down;                                                                \
    const std::int32_t w    = t + first;                                                                  \
    const std::int32_t part = (Kind == eq_shelf_low) ? (second * 8) : ((Kind == eq_shelf_high) ? (gap * 8) : 0);   \
    std::int32_t out = in OP (Wide ? (eq_high(w, (band_x)) * band_up) : eq_high(w, (band_x)));            \
    out    = (Kind == eq_bell) ? out : (out OP eq_high(part, (side_x)));                                  \
    first  = (Wide ? (t + (w * turn)) : (t + w)) - eq_high(w, loss);                                      \
    second = second OP (Wide ? (eq_high(w, (feed_x)) * feed_up) : eq_high(w, (feed_x)));                  \
    const bool over = Limit ? ((static_cast<std::uint32_t>(out) + eq_limit_u) > (2U * eq_limit_u)) : false;       \
    if (over) {                                                                                           \
      out = (out < 0) ? -eq_limit : eq_limit;                                                             \
    }                                                                                                     \
    (slot) = out;                                                                                         \
  }


/**
 * A band on both channels of a block, in place: a state variable filter in the trapezoidal form. Its band pass
 * is kept divided by the factor of the frequency (and by 2^down), so that one value does all the work and a
 * frame takes three multiplications:
 *   w      = first + ((in - second) >> down)                 what goes round
 *   first  = w + ((in - second) >> down) - loss * w          the band pass
 *   second = second + feed * w                               the low pass
 *   out    = in + band * w                                   (+ side * second, or side * (in - second), for a shelf)
 * The product of 'loss' is rounded so that it makes up for the bits the shift drops. The other products are
 * rounded down in one frame and up in the next: a low pass that loses half a step with every frame would stand
 * beside the sound.
 * \param work The sound of the block: eq_block values of the left channel, then of the right one
 * \param frames Frames of the block, an even number: the pairs
 * \param state The band pass and the low pass of the band, of the left channel and of the right one
 * \param mant The factors of the band, see eq_part
 * \param scale What is not a fraction, see eq_scale
 * Kind: what the band is (eq_kind). Wide: a factor is 0.5 or more, so 'turn', 'feed_up' and 'band_up' are in
 * use. Limit: what the band puts out is limited to eq_limit. Parameters of the template, so that a frame does
 * not ask for them and a band that needs none of it - any band well below the sample rate, whose output the next
 * band has room for - does not pay for it
 */
template<int Kind, bool Wide, bool Limit>
void eq_filter(std::int32_t* work, std::size_t frames, std::int32_t* state, const std::int32_t* mant, const std::int8_t* scale)
{
  const std::int32_t loss    = mant[eq_loss];
  const std::int32_t feed    = mant[eq_feed];
  const std::int32_t band    = mant[eq_band];
  const std::int32_t side    = mant[eq_side];
  const std::int32_t feed_n  = -feed;
  const std::int32_t band_n  = -band;
  const std::int32_t side_n  = -side;
  const std::int32_t down    = scale[eq_down];
  const std::int32_t turn    = scale[eq_turn];
  const std::int32_t feed_up = scale[eq_feed_up];
  const std::int32_t band_up = scale[eq_band_up];

  for (std::size_t channel = 0U; channel < 2U; ++channel) {
    std::int32_t first  = state[channel * 2U];
    std::int32_t second = state[(channel * 2U) + 1U];
    std::int32_t*       at  = &work[channel * eq_block];
    std::int32_t* const end = &at[frames];
    for (; at != end; at += 2) {
      SID_EQ_FRAME(at[0], +, feed,   band,   side)
      SID_EQ_FRAME(at[1], -, feed_n, band_n, side_n)
    }
    state[channel * 2U]        = first;
    state[(channel * 2U) + 1U] = second;
  }
}


#undef SID_EQ_FRAME


/**
 * A frame of a band on both channels: the one that is alone at the begin or the end of a block, when the frames
 * that are given are not the pairs. It is rare, so one function does it for every band: small, not fast, and
 * to the bit what the loop of the band computes
 * \param kind What the band is (eq_kind)
 * \param up True: the frame is the second one of its pair
 * \param limit True: what the band puts out is limited
 * \param work The frame of the left channel; the one of the right channel is eq_block values behind it
 * \param state, mant, scale As for eq_filter()
 */
inline void eq_lone(std::int32_t kind, bool up, bool limit, std::int32_t* work, std::int32_t* state, const std::int32_t* mant, const std::int8_t* scale)
{
  const std::int32_t sign = up ? -1 : 1;
  for (std::size_t channel = 0U; channel < 2U; ++channel) {
    std::int32_t* const slot   = &work[channel * eq_block];
    std::int32_t* const filter = &state[channel * 2U];
    const std::int32_t  in     = *slot;
    const std::int32_t  gap    = in - filter[1];
    const std::int32_t  t      = gap >> scale[eq_down];
    const std::int32_t  w      = t + filter[0];
    const std::int32_t  part   = (kind == eq_shelf_low) ? (filter[1] * 8) : ((kind == eq_shelf_high) ? (gap * 8) : 0);
    std::int32_t out = in + (sign * ((eq_high(w, sign * mant[eq_band]) * scale[eq_band_up]) + eq_high(part, sign * mant[eq_side])));
    filter[0]  = (t + (w * scale[eq_turn])) - eq_high(w, mant[eq_loss]);
    filter[1] += sign * eq_high(w, sign * mant[eq_feed]) * scale[eq_feed_up];
    if (limit) {
      out = (out > eq_limit) ? eq_limit : ((out < -eq_limit) ? -eq_limit : out);
    }
    *slot = out;
  }
}


// the loop of a kind of band
typedef void (*eq_loop)(std::int32_t* work, std::size_t frames, std::int32_t* state, const std::int32_t* mant, const std::int8_t* scale);

} // namespace detail


// lifts and lowers eight bands of the source it plays, or of the frames it is given
class equalizer : public source
{
private:
  source*         src_;         // the source to play, nullptr: the frames come by process()
  std::uint32_t   rate_;        // [Hz]
  std::int32_t    tan_[eq::bands];                              // tangent of the frequency of a band, 0: the band is off at this rate
  std::int32_t    mant_[eq::bands][detail::eq_parts];           // the factors of the bands
  std::int8_t     scale_[eq::bands][detail::eq_scales];         // and what is not a fraction
  std::int32_t    state_[eq::bands][4];                         // band pass and low pass of the left channel, then of the right one
  std::int16_t    now_[eq::bands + 1U];                         // gains that play [0.1 dB]; the last one is the preamp
  std::int16_t    set_[eq::bands + 1U];                         // gains that are set
  std::int32_t    pre_;         // gain of the preamp with 25 bits behind the point
  std::int32_t    round_;       // what is added to the sound before its bits behind the point are dropped
  std::uint8_t    active_;      // bit per band that is computed
  std::uint8_t    wide_;        // bit per band with a factor of 0.5 or more
  std::uint8_t    limit_;       // bit per band that limits what it puts out
  bool            moving_;      // a gain that plays is not yet the one that is set
  bool            fresh_;       // nothing has played yet: what is set plays at once, the filters are silent
  bool            odd_;         // the next frame is the second one of its pair
  bool            bypass_;

  static const std::int32_t gain_max  = 120;                    // [0.1 dB]
  static const std::int32_t gain_step = 2;                      // per block [0.1 dB]
  static const std::int32_t pre_unity = 33554432;
  static const std::int32_t settled   = 2 << detail::eq_bits;   // integrators below this are silent: two steps of a sample

public:
  /**
   * An equalizer around a source: it is played in place of the source. All bands are at 0 dB
   * \param sample_rate Sample rate of the output [Hz]
   * \param src The source to play; it must stay valid while the equalizer plays
   */
  equalizer(std::uint32_t sample_rate, source& src)
    : src_(&src)
    , rate_(0U)
    , pre_(pre_unity)
    , round_(1 << (detail::eq_bits - 1U))
    , active_(0U)
    , wide_(0U)
    , limit_(0U)
    , moving_(false)
    , fresh_(true)
    , odd_(false)
    , bypass_(false)
  {
    init();
    set_rate(sample_rate);
  }


  /**
   * An equalizer without a source: process() gives it the frames
   * \param sample_rate Sample rate of the frames [Hz]
   */
  explicit equalizer(std::uint32_t sample_rate)
    : src_(nullptr)
    , rate_(0U)
    , pre_(pre_unity)
    , round_(1 << (detail::eq_bits - 1U))
    , active_(0U)
    , wide_(0U)
    , limit_(0U)
    , moving_(false)
    , fresh_(true)
    , odd_(false)
    , bypass_(false)
  {
    init();
    set_rate(sample_rate);
  }


  /**
   * Set another sample rate: the next stream of a radio. The filters are silent, what is set stays
   * \param sample_rate [Hz]
   */
  void set_rate(std::uint32_t sample_rate)
  {
    // the filters: a low shelf, six bells, a high shelf. The shelves begin between their band and the next one
    static const std::uint16_t corner[eq::bands] = { 105U, 125U, 250U, 500U, 1000U, 2000U, 4000U, 4800U };
    rate_ = sample_rate;
    for (std::size_t i = 0U; i < eq::bands; ++i) {
      const bool on = (static_cast<std::uint32_t>(corner[i]) * 10U) <= (static_cast<std::uint64_t>(sample_rate) * 4U);
      tan_[i] = on ? detail::eq_tan(corner[i], sample_rate) : 0;

      // the band pass is kept as small as the factors allow: they stay below 0.5 while the tangent times 2^down
      // is below 0.5 (a bell) or 0.25 (a shelf, which moves its frequency with the gain and has more of the band
      // pass in its output)
      const std::int64_t room = shelf(i) ? (detail::eq_one / 4) : (detail::eq_one / 2);
      std::int8_t down = 0;
      while ((tan_[i] != 0) && (down < 20) && ((static_cast<std::int64_t>(tan_[i]) << (down + 1)) <= room)) {
        ++down;
      }
      scale_[i][detail::eq_down] = down;
    }
    fresh_ = true;
  }


  // the sample rate [Hz]
  std::uint32_t rate() const
  { return rate_; }


  /**
   * Set a profile: all gains and the preamp, also while the sound plays
   * \param preset A profile of sid::eq, or one of the application
   */
  void set(const eq::profile& preset)
  {
    for (std::size_t i = 0U; i < eq::bands; ++i) {
      set_band(i, preset.gain[i]);
    }
    set_preamp(preset.preamp);
  }


  /**
   * Set the gain of a band, also while the sound plays
   * \param index Band: 0 (63 Hz) .. 7 (8 kHz)
   * \param db10 Gain [0.1 dB]: -120 .. 120 (a value beyond is limited), 0 = the band is off
   */
  void set_band(std::size_t index, std::int32_t db10)
  {
    if (index < eq::bands) {
      set_[index] = limited(db10);
      moving_     = true;
    }
  }


  /**
   * Set the gain in front of the bands, also while the sound plays
   * \param db10 Gain [0.1 dB]: -120 .. 120 (a value beyond is limited)
   */
  void set_preamp(std::int32_t db10)
  {
    set_[eq::bands] = limited(db10);
    moving_         = true;
  }


  // the gain that is set for a band [0.1 dB]; 0 for a band there is not
  std::int32_t band(std::size_t index) const
  { return (index < eq::bands) ? set_[index] : 0; }


  // the gain that is set for the preamp [0.1 dB]
  std::int32_t preamp() const
  { return set_[eq::bands]; }


  // the frequency of a band [Hz]: 63 .. 8000; 0 for a band there is not
  static std::uint32_t frequency(std::size_t index)
  {
    static const std::uint16_t named[eq::bands] = { 63U, 125U, 250U, 500U, 1000U, 2000U, 4000U, 8000U };
    return (index < eq::bands) ? named[index] : 0U;
  }


  // true if a band is computed at this sample rate: its filter is below 0.4 of the rate
  bool available(std::size_t index) const
  { return (index < eq::bands) && (tan_[index] != 0); }


  /**
   * Switch the equalizer off and on: for the comparison with the sound as it is
   * \param on True: the frames pass as they are; what is set stays
   */
  void set_bypass(bool on)
  {
    bypass_ = on;
    fresh_  = fresh_ || on;
  }


  // true while the frames pass as they are
  bool bypass() const
  { return bypass_; }


  // the filters are silent, and what is set plays at once
  void clear()
  { fresh_ = true; }


  /**
   * Change frames in place: the way of the sound through an equalizer without a source. render() does it for an
   * equalizer around a source
   * \param stereo frames * 2 samples: L, R, L, R ...
   * \param frames Frames to change
   */
  void process(std::int16_t* stereo, std::size_t frames)
  {
    if (bypass_) {
      return;
    }
    std::size_t done = 0U;
    while (done < frames) {
      const std::size_t part = ((frames - done) < detail::eq_block) ? (frames - done) : detail::eq_block;
      move();
      if ((active_ != 0U) || (pre_ != pre_unity)) {
        filter(&stereo[done * 2U], part);
      }
      done += part;
    }
  }


  /**
   * Produce the next frames: the frames of the source through the bands
   * \return Frames written; fewer than 'frames': the source has ended, or the equalizer has none
   */
  virtual std::size_t render(std::int16_t* stereo, std::size_t frames)
  {
    if (src_ == nullptr) {
      return 0U;
    }
    const std::size_t got = src_->render(stereo, frames);
    process(stereo, got);
    return got;
  }


private:
  // all gains are 0 dB
  void init()
  {
    for (std::size_t i = 0U; i <= eq::bands; ++i) {
      now_[i] = 0;
      set_[i] = 0;
    }
    for (std::size_t i = 0U; i < eq::bands; ++i) {
      tan_[i] = 0;
      for (std::size_t p = 0U; p < detail::eq_parts; ++p) {
        mant_[i][p] = 0;
      }
      for (std::size_t p = 0U; p < detail::eq_scales; ++p) {
        scale_[i][p] = 0;
      }
      silence(i);
    }
  }


  // a gain within what a band can do
  static std::int16_t limited(std::int32_t db10)
  { return static_cast<std::int16_t>((db10 > gain_max) ? gain_max : ((db10 < -gain_max) ? -gain_max : db10)); }


  // true for the lowest and the highest band
  static bool shelf(std::size_t index)
  { return (index == 0U) || (index == (eq::bands - 1U)); }


  // the filters of a band are silent
  void silence(std::size_t index)
  {
    state_[index][0] = 0;
    state_[index][1] = 0;
    state_[index][2] = 0;
    state_[index][3] = 0;
  }


  // the gains that play go a step towards the ones that are set; at the begin they are there at once
  void move()
  {
    if (!fresh_ && !moving_) {
      return;
    }
    moving_ = false;
    odd_    = odd_ && !fresh_;
    for (std::size_t i = 0U; i <= eq::bands; ++i) {
      const std::int32_t was = now_[i];
      const std::int32_t way = static_cast<std::int32_t>(set_[i]) - was;
      if (fresh_) {
        now_[i] = set_[i];
      }
      else if (way != 0) {
        now_[i] = static_cast<std::int16_t>(now_[i] + ((way > gain_step) ? gain_step : ((way < -gain_step) ? -gain_step : way)));
        moving_ = moving_ || (now_[i] != set_[i]);
      }
      else {
        continue;
      }
      if (i < eq::bands) {
        if (fresh_) {
          silence(i);
        }
        tune(i, was);
      }
      else {
        // 20 * log10(gain) = db10 / 10: log2(gain) = db10 * log2(10) / 200
        pre_ = static_cast<std::int32_t>(detail::eq_exp2(octaves(now_[i], 108853)) >> 3U);
      }
    }
    fresh_ = false;
    plan();
  }


  /**
   * Find the bands that must limit what they put out. Sound can leave a band larger than it came, by up to the
   * sum of what the band answers to a single step - sound that fits it, like a square wave at its frequency, gets
   * there. A band has room for an input of more than twice the limit (a high shelf for less), so most bands pass
   * their sound on as it is and save the work of the limit. The last one never limits: the output does
   */
  void plan()
  {
    // sound in parts of eq_limit, 256 = the limit. Full scale is half of it
    std::int32_t bound = (pre_ >> 18U) + 1;
    std::size_t  last  = eq::bands;       // the band before
    bound  = (bound > 256) ? 256 : bound;
    limit_ = 0U;
    round_ = 1 << (detail::eq_bits - 1U);
    for (std::size_t i = 0U; i < eq::bands; ++i) {
      if ((active_ & (1U << i)) == 0U) {
        continue;
      }
      // room for the input of this band: the largest value in it is 22 times its input (a high shelf: 46 times),
      // and 64 times the limit is what 32 bit hold
      if ((last < eq::bands) && (bound > ((i == (eq::bands - 1U)) ? 300 : 600))) {
        limit_ = static_cast<std::uint8_t>(limit_ | (1U << last));
        bound  = 256;
      }
      // what the band makes of it at most: 1 + 1.34 * |a * a - 1|, a high shelf 1 + 2.15 * |a * a - 1|. A bit more
      // is taken, for the gain that moves
      const std::int32_t lift = static_cast<std::int32_t>((detail::eq_exp2(octaves(now_[i], 54426) * 2) - detail::eq_one) / 1048576);
      bound += ((bound * (((lift < 0) ? -lift : lift) + 1) * ((i == (eq::bands - 1U)) ? 589 : 358)) / 65536) + 1;
      last   = i;
      if (i == 0U) {
        // the output is rounded with half a step - and with what the low shelf is off by: the shift of its band
        // pass rounds down, which leaves its low pass 2^(down - 2) - 0.5 steps too low in the mean, and that
        // is in its output
        const std::int32_t down = (scale_[0][detail::eq_down] > 8) ? 8 : scale_[0][detail::eq_down];
        round_ += (lift * ((1 << down) - 2)) / 1024;
      }
    }
  }


  // log2 of a gain with 16 bits behind the point; 'scale' is 65536 * 100 * log2(10) / (what divides the tenths of dB)
  static std::int32_t octaves(std::int32_t db10, std::int32_t scale)
  {
    const std::int32_t size = (((db10 < 0) ? -db10 : db10) * scale) / 100;
    return (db10 < 0) ? -size : size;
  }


  /**
   * Compute the factors of a band for the gain that plays
   * \param index Band
   * \param was The gain the band had [0.1 dB]
   */
  void tune(std::size_t index, std::int32_t was)
  {
    const std::uint8_t bit = static_cast<std::uint8_t>(1U << index);
    if ((now_[index] == 0) || (tan_[index] == 0)) {
      active_ = static_cast<std::uint8_t>(active_ & ~bit);
      silence(index);
      return;
    }
    active_ = static_cast<std::uint8_t>(active_ | bit);

    // a = 10^(dB / 40): log2(a) = db10 * log2(10) / 400. A band changes the level by a * a
    const std::int64_t one     = detail::eq_one;
    const std::int64_t bell_k  = 167772160;       // 1 / 1.6: a bell is one octave wide
    const std::int64_t shelf_k = 335544320;       // 1 / 0.8
    const std::int32_t oct     = octaves(now_[index], 54426);
    const std::int64_t a       = detail::eq_exp2(oct);
    const std::int64_t aa      = detail::eq_exp2(oct * 2);
    std::int64_t g   = tan_[index];
    std::int64_t k   = shelf_k;
    std::int64_t mix = 0;                         // the band pass in the output
    std::int64_t m2  = 0;                         // shelves: the low pass, or what is above it
    if (shelf(index)) {
      // low shelf:  out = in + k * (a - 1) * band + (a * a - 1) * low, at a frequency that falls with the gain
      // high shelf: out = in + k * (1 - a) * a * band + (a * a - 1) * (in - low), at one that rises
      // where low = second + g * band: that part of it comes from the band pass
      const std::int32_t way = (index == 0U) ? -1 : 1;
      const std::int64_t old = (g * detail::eq_exp2((way * octaves(was, 54426)) / 2)) >> 28U;
      g   = (g * detail::eq_exp2((way * oct) / 2)) >> 28U;
      m2  = aa - one;
      mix = (index == 0U) ? ((k * (a - one)) >> 28U) : ((((k * (one - a)) >> 28U) * a) >> 28U);
      mix = mix - ((way * m2 * g) >> 28U);
      // the band pass is kept divided by g: with another g its value is another
      const std::int64_t ratio = (old << 28U) / g;
      state_[index][0] = static_cast<std::int32_t>((state_[index][0] * ratio) >> 28U);
      state_[index][2] = static_cast<std::int32_t>((state_[index][2] * ratio) >> 28U);
    }
    else {
      // bell: out = in + k * (a * a - 1) * band; the lift and the cut of the same gain are mirrors
      k   = (bell_k * detail::eq_exp2(-oct)) >> 28U;
      mix = (k * (aa - one)) >> 28U;
    }

    // the band pass is band = g * 2^down / (1 + g * (g + k)) * w. All with 32 bits behind the point
    const std::int32_t down  = scale_[index][detail::eq_down];
    const std::int64_t half  = 2147483648LL;
    const std::int64_t gk    = (g * (g + k)) >> 28U;
    const std::int64_t share = (one << 30U) / (one + gk);                         // 1 / (1 + g * (g + k)), 30 bits
    const std::int64_t pass  = (g * share) >> 28U;                                // g / (1 + g * (g + k)), 30 bits
    std::int64_t loss = (gk * share) >> 25U;                                      // 2 * g * (g + k) / (1 + ...): 0 .. 2
    std::int64_t feed = (pass * g) >> (25 - down);                                // 2 * g * g * 2^down / (1 + ...)
    std::int64_t band = (pass * mix) >> (26 - down);                              // mix * g * 2^down / (1 + ...)
    const std::int64_t whole = (loss + half) >> 32U;
    loss -= whole * (half * 2);
    std::int8_t feed_up = 1;
    std::int8_t band_up = 1;
    for (; feed >= half; feed >>= 1U) {
      feed_up = static_cast<std::int8_t>(feed_up * 2);
    }
    for (; (band >= half) || (band < -half); band >>= 1U) {
      band_up = static_cast<std::int8_t>(band_up * 2);
    }
    mant_[index][detail::eq_loss] = static_cast<std::int32_t>(loss);
    mant_[index][detail::eq_feed] = static_cast<std::int32_t>(feed);
    mant_[index][detail::eq_band] = static_cast<std::int32_t>(band);
    mant_[index][detail::eq_side] = static_cast<std::int32_t>(m2 * 2);            // an eighth
    scale_[index][detail::eq_turn]    = static_cast<std::int8_t>(1 - whole);
    scale_[index][detail::eq_feed_up] = feed_up;
    scale_[index][detail::eq_band_up] = band_up;
    const bool wide = (whole != 0) || (feed_up != 1) || (band_up != 1);
    wide_ = static_cast<std::uint8_t>(wide ? (wide_ | bit) : (wide_ & ~bit));
  }


  // the preamp and the bands on a block of up to eq_block frames
  void filter(std::int16_t* stereo, std::size_t frames)
  {
    // every kind of band has its loop, a function of its own: the loop has all registers for itself. Their
    // order: narrow or wide, then free or limited. What is wide is limited too, but for the high shelf, which is
    // wide at all but very high sample rates. A low shelf is wide only at sample rates no sound has: no loop
    static const detail::eq_loop loops[12] = {
      &detail::eq_filter<detail::eq_bell, false, false>,       &detail::eq_filter<detail::eq_bell, false, true>,
      &detail::eq_filter<detail::eq_bell, true, true>,         &detail::eq_filter<detail::eq_bell, true, true>,
      &detail::eq_filter<detail::eq_shelf_low, false, false>,  &detail::eq_filter<detail::eq_shelf_low, false, true>,
      nullptr,                                                 nullptr,
      &detail::eq_filter<detail::eq_shelf_high, true, false>,  &detail::eq_filter<detail::eq_shelf_high, true, true>,
      &detail::eq_filter<detail::eq_shelf_high, true, false>,  &detail::eq_filter<detail::eq_shelf_high, true, true>
    };

    // the sound of the left channel, then of the right one
    std::int32_t        work[detail::eq_block * 2U];
    std::int32_t* const left  = work;
    std::int32_t* const right = &work[detail::eq_block];
    const std::int32_t  pre   = pre_;
    if (pre <= (2 * pre_unity)) {
      // twice full scale at most: within the limit
      for (std::size_t n = 0U; n < frames; ++n) {
        left[n]  = detail::eq_high(stereo[n * 2U] * 65536, pre);
        right[n] = detail::eq_high(stereo[(n * 2U) + 1U] * 65536, pre);
      }
    }
    else {
      for (std::size_t n = 0U; n < frames; ++n) {
        const std::int32_t l = detail::eq_high(stereo[n * 2U] * 65536, pre);
        const std::int32_t r = detail::eq_high(stereo[(n * 2U) + 1U] * 65536, pre);
        left[n]  = (l > detail::eq_limit) ? detail::eq_limit : ((l < -detail::eq_limit) ? -detail::eq_limit : l);
        right[n] = (r > detail::eq_limit) ? detail::eq_limit : ((r < -detail::eq_limit) ? -detail::eq_limit : r);
      }
    }

    // no sound at all: sound has it almost never, so the frames are looked through only as far as they are silent
    std::size_t silent = 0U;
    while ((silent < (frames * 2U)) && (stereo[silent] == 0)) {
      ++silent;
    }
    const bool none = silent == (frames * 2U);

    // the frames are computed in pairs. One that is left of the pair before is alone at the begin, one whose
    // pair is not complete at the end
    const std::size_t lead  = (odd_ && (frames != 0U)) ? 1U : 0U;
    const std::size_t pairs = (frames - lead) & ~static_cast<std::size_t>(1U);
    const bool        tail  = (lead + pairs) != frames;
    odd_ = tail;
    for (std::size_t i = 0U; i < eq::bands; ++i) {
      const std::uint32_t bit = 1U << i;
      if ((active_ & bit) == 0U) {
        continue;
      }
      if (none) {
        // no sound comes in: what is left in the filters below a step of a sample would stay there for ever
        settle(i);
      }
      const std::size_t kind  = (i == 0U) ? detail::eq_shelf_low : ((i == (eq::bands - 1U)) ? detail::eq_shelf_high : detail::eq_bell);
      const bool        wide  = (wide_ & bit) != 0U;
      const bool        limit = ((limit_ & bit) != 0U) || (wide && (kind != detail::eq_shelf_high));
      if (lead != 0U) {
        detail::eq_lone(static_cast<std::int32_t>(kind), true, limit, left, state_[i], mant_[i], scale_[i]);
      }
      const detail::eq_loop loop = loops[(kind * 4U) + (wide ? 2U : 0U) + (limit ? 1U : 0U)];
      if (loop != nullptr) {
        loop(&left[lead], pairs, state_[i], mant_[i], scale_[i]);
      }
      else {
        for (std::size_t n = 0U; n < pairs; ++n) {
          detail::eq_lone(static_cast<std::int32_t>(kind), (n & 1U) != 0U, limit, &left[lead + n], state_[i], mant_[i], scale_[i]);
        }
      }
      if (tail) {
        detail::eq_lone(static_cast<std::int32_t>(kind), false, limit, &left[frames - 1U], state_[i], mant_[i], scale_[i]);
      }
    }

    const std::int32_t round = round_;
    for (std::size_t n = 0U; n < frames; ++n) {
      const std::int32_t l = (left[n]  + round) >> detail::eq_bits;
      const std::int32_t r = (right[n] + round) >> detail::eq_bits;
      stereo[n * 2U]        = static_cast<std::int16_t>((l > 32767) ? 32767 : ((l < -32768) ? -32768 : l));
      stereo[(n * 2U) + 1U] = static_cast<std::int16_t>((r > 32767) ? 32767 : ((r < -32768) ? -32768 : r));
    }
  }


  // filters that are as good as silent are silent. The band pass is kept larger than it is, by up to 16 times
  void settle(std::size_t index)
  {
    std::int32_t* state = state_[index];
    for (std::size_t channel = 0U; channel < 4U; channel += 2U) {
      const std::int32_t first  = state[channel] / 16;
      const std::int32_t second = state[channel + 1U];
      if ((first < settled) && (first > -settled) && (second < settled) && (second > -settled)) {
        state[channel]      = 0;
        state[channel + 1U] = 0;
      }
    }
  }
};

} // namespace sid

#endif  // _SID_EXT_EQUALIZER_H_
