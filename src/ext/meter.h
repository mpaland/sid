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
// \brief sid extension: a level meter, for a VU meter or a bar of LEDs
//        One sample says nothing about the loudness: it swings around zero. The meter keeps the level of each
//        channel: the peak, which rises at once and falls slowly, the way the needle or the LEDs of a meter
//        do, the highest peak, which stays for a while, and the RMS level.
//        The sound gets to the meter in one of two ways:
//          meter(rate, source)     a meter around a source: it is played in place of the source and passes
//                                  the frames on as they are
//          meter(rate)             a meter without a source, for sound that is not played by a source (a
//                                  decoder, a microphone): add(stereo, frames) gives it the frames
//        The rest is the same for both:
//          left(), right()         the level of a channel: 0 .. 255 (full scale)
//          level()                 the higher of both, for a single bar
//          left_db10() ..          the same levels in tenths of dBFS: meter_floor (-96.0 dB) .. 0
//          left(meter_rms) ..      every level is read as meter_peak (if nothing is given), meter_rms or
//                                  meter_held
//          clipped()               a sample was at full scale: true as long as the held peak stays
//          set_scale(scale)        meter_log (decibels) or meter_linear (amplitude), also while it plays
//          set_range(dB)           what the logarithmic scale shows: 48 dB below full scale by default
//          set_fall(ms)            the time in which the level falls by 20 dB: 300 ms by default
//          set_hold(ms)            the time the held peak stays before it falls: 1500 ms by default
//          set_average(ms)         the time the RMS level is the mean of: 50 ms by default
//        The two scales of 0 .. 255:
//          meter_linear            the level is the amplitude: half the amplitude reads 128. Quiet sound is
//                                  hardly seen, a bar moves at its top only
//          meter_log               the level is in decibels, as the ear hears: 255 = full scale, 0 = the range
//                                  below it or less. Half the amplitude (-6 dB) reads 223 at a range of 48 dB
//        Both read 0 .. 255, so what shows the level is the same for both: (level * leds) / 255 are the LEDs
//        that are on, the last one at full scale.
//        The level is read when it is shown, at any pace: reading does not change it, and no peak between two
//        readings is lost. When the source has ended the level is 0. Time passes for the meter with the frames
//        it gets: a meter without a source keeps its level when no frames come, reset() sets it to 0.
//        The meter sees the frames when they are written: the level is ahead of the sound by what the device
//        buffers. It is the level of the source, before the volume of the device (output::set_volume).
//        The meter does not own its source: the source must stay valid while the meter plays.
//        Integer only, no heap, 72 bytes on a 32 bit MCU. One task: the functions are called from the task
//        that plays; a peak may be read from another one where reading 32 bit is atomic.
//
//          sid::sequencer music(out.rate(), song, 0U);       // loops for ever
//          sid::meter     vu(out.rate(), music);
//          for (;;) {
//            out.play(vu, 20U);
//            show_bar((vu.level() * 10U) / 255U);            // 10 LEDs, the last one is on at full scale
//          }
//
//          sid::meter vu(44100U);                            // no source: the frames of a decoder
//          for (;;) {
//            const std::size_t frames = decoder.next(block);
//            vu.add(block, frames);
//            dac.write(block, frames);
//            show_db(vu.level_db10(sid::meter_rms));
//          }
//
///////////////////////////////////////////////////////////////////////////////

#ifndef _SID_EXT_METER_H_
#define _SID_EXT_METER_H_

#include "../source.h"


namespace sid {

// scale of a meter
typedef enum tag_meter_type {
  meter_linear = 0,   // the level is the amplitude
  meter_log           // the level is in decibels
} meter_type;

// what is read of a meter
typedef enum tag_meter_value {
  meter_peak = 0,     // the peak, which rises at once and falls slowly
  meter_rms,          // the RMS level: the mean of the last milliseconds
  meter_held          // the highest peak, which stays for a while and falls then
} meter_value;

// the lowest level in tenths of dBFS: -96.0 dB, also for silence
const std::int32_t meter_floor = -960;


namespace detail {

/**
 * Logarithm to the base 2
 * \param value At least 1
 * \return log2(value) * 65536, rounded down, right to about 1 / 65536
 */
inline std::uint32_t log2_q16(std::uint64_t value)
{
  std::uint32_t top = 0U;
  while ((value >> (top + 1U)) != 0U) {
    ++top;
  }
  // the mantissa 1 .. 2 in Q31, then one bit of the result per squaring
  std::uint64_t mantissa = (top > 31U) ? (value >> (top - 31U)) : (value << (31U - top));
  std::uint32_t result   = top;
  for (std::uint32_t n = 0U; n < 16U; ++n) {
    mantissa = (mantissa * mantissa) >> 31U;
    result <<= 1U;
    if ((mantissa >> 32U) != 0U) {
      mantissa >>= 1U;
      result |= 1U;
    }
  }
  return result;
}


/**
 * Level of a power
 * \param power Square of an amplitude, or the mean of squares
 * \param full Full scale is 2^full: 30 for the square of a sample (32768 * 32768)
 * \return 10 * log10(power / 2^full) in tenths of dB: meter_floor .. 0
 */
inline std::int32_t power_db10(std::uint64_t power, std::uint32_t full = 30U)
{
  if (power == 0U) {
    return meter_floor;
  }
  // below full scale in octaves of power; one is 10 * log10(2) = 3.0103 dB
  const std::int32_t below = static_cast<std::int32_t>(full * 65536U) - static_cast<std::int32_t>(log2_q16(power));
  const std::int32_t db10  = -static_cast<std::int32_t>(((static_cast<std::int64_t>(below) * 301030) + (static_cast<std::int64_t>(32768) * 10000)) / (static_cast<std::int64_t>(65536) * 10000));
  return (db10 > 0) ? 0 : ((db10 < meter_floor) ? meter_floor : db10);
}


// the square root of a value, rounded down
inline std::uint32_t root(std::uint64_t value)
{
  std::uint64_t result = 0U;
  std::uint64_t bit    = 1ULL << 62U;
  while (bit > value) {
    bit >>= 2U;
  }
  while (bit != 0U) {
    if (value >= (result + bit)) {
      value -= result + bit;
      result = (result >> 1U) + bit;
    }
    else {
      result >>= 1U;
    }
    bit >>= 2U;
  }
  return static_cast<std::uint32_t>(result);
}

} // namespace detail


// measures the level of the source it plays, or of the frames it is given
class meter : public source
{
private:
  source*         src_;         // the source to play and to measure, nullptr: the frames come by add()
  std::uint32_t   rate_;        // [Hz]
  std::uint32_t   left_;        // peak that falls: 2^31 = full scale (a sample of 32768 << 16)
  std::uint32_t   right_;
  std::uint32_t   keep_;        // part of the level that is left after one frame: 2^32 = all of it
  std::uint32_t   range_;       // of the logarithmic scale [dB]
  meter_type      scale_;
  std::uint32_t   held_left_;   // highest peak, which stays and falls then: 2^31 = full scale
  std::uint32_t   held_right_;
  std::uint32_t   wait_left_;   // frames the held peak still stays
  std::uint32_t   wait_right_;
  std::uint32_t   hold_;        // frames a held peak stays
  std::uint32_t   mean_;        // part of the mean power that is left after one frame: 2^32 = all of it
  std::uint64_t   power_left_;  // mean of the squared samples: 2^46 = full scale (32768 * 32768 << 16)
  std::uint64_t   power_right_;

public:
  /**
   * A meter around a source: it is played in place of the source
   * \param sample_rate Sample rate of the output [Hz], for the times of the meter
   * \param src The source to play and to measure; it must stay valid while the meter plays
   * \param scale meter_log: the level is in decibels, meter_linear: the level is the amplitude
   */
  meter(std::uint32_t sample_rate, source& src, meter_type scale = meter_log)
    : src_(&src)
    , rate_(sample_rate)
    , left_(0U)
    , right_(0U)
    , keep_(0U)
    , range_(48U)
    , scale_(scale)
    , held_left_(0U)
    , held_right_(0U)
    , wait_left_(0U)
    , wait_right_(0U)
    , hold_(0U)
    , mean_(0U)
    , power_left_(0U)
    , power_right_(0U)
  {
    set_fall(300U);
    set_hold(1500U);
    set_average(50U);
  }


  /**
   * A meter without a source: add() gives it the frames
   * \param sample_rate Sample rate of the frames [Hz], for the times of the meter
   * \param scale meter_log: the level is in decibels, meter_linear: the level is the amplitude
   */
  explicit meter(std::uint32_t sample_rate, meter_type scale = meter_log)
    : src_(nullptr)
    , rate_(sample_rate)
    , left_(0U)
    , right_(0U)
    , keep_(0U)
    , range_(48U)
    , scale_(scale)
    , held_left_(0U)
    , held_right_(0U)
    , wait_left_(0U)
    , wait_right_(0U)
    , hold_(0U)
    , mean_(0U)
    , power_left_(0U)
    , power_right_(0U)
  {
    set_fall(300U);
    set_hold(1500U);
    set_average(50U);
  }


  /**
   * Switch the scale, also while the meter plays: the next reading is in the new scale
   * \param scale meter_log or meter_linear
   */
  void set_scale(meter_type scale)
  { scale_ = scale; }


  // the scale
  meter_type scale() const
  { return scale_; }


  /**
   * Set what the logarithmic scale shows
   * \param db Range [dB]: a level this far below full scale, or further, reads 0. 1 .. 96, 48 by default
   */
  void set_range(std::uint32_t db)
  { range_ = (db < 1U) ? 1U : ((db > 96U) ? 96U : db); }


  /**
   * Set how fast the level falls when the sound gets quieter. It always rises at once
   * \param ms Time in which the level falls by 20 dB, to a tenth of the amplitude [ms]; 300 by default.
   *           0: no fall, the level is the peak of the last frames (up to SID_CHUNK_FRAMES)
   */
  void set_fall(std::uint32_t ms)
  {
    // a fall to a tenth in n frames: per frame the part ln(10) / n goes, here as 2^32 * ln(10) / n
    keep_ = kept(9889527671ULL, ms);
  }


  /**
   * Set how long the held peak stays before it falls, as fast as the level does
   * \param ms Time [ms]; 1500 by default. 0: the held peak is the level
   */
  void set_hold(std::uint32_t ms)
  {
    const std::uint64_t frames = (static_cast<std::uint64_t>(rate_) * ms) / 1000U;
    hold_ = (frames > 0xFFFFFFFFULL) ? 0xFFFFFFFFU : static_cast<std::uint32_t>(frames);
  }


  /**
   * Set the time the RMS level is the mean of: the longer, the calmer it is
   * \param ms Time [ms]; 50 by default. 0: the mean of the last frames (up to SID_CHUNK_FRAMES)
   */
  void set_average(std::uint32_t ms)
  {
    // a mean over n frames: per frame the part 1 / n goes, here as 2^32 / n
    mean_ = kept(1ULL << 32U, ms);
  }


  // level of the left channel in the scale of the meter: 0 .. 255 (full scale)
  std::uint32_t left(meter_value what = meter_peak) const
  { return scaled(amplitude(what, left_, held_left_, power_left_)); }


  // level of the right channel: 0 .. 255 (full scale)
  std::uint32_t right(meter_value what = meter_peak) const
  { return scaled(amplitude(what, right_, held_right_, power_right_)); }


  // the higher level of both channels: 0 .. 255 (full scale)
  std::uint32_t level(meter_value what = meter_peak) const
  {
    const std::uint32_t l = amplitude(what, left_, held_left_, power_left_);
    const std::uint32_t r = amplitude(what, right_, held_right_, power_right_);
    return scaled((l > r) ? l : r);
  }


  // level of the left channel in tenths of dBFS: meter_floor .. 0 (full scale), whatever the scale of the meter is
  std::int32_t left_db10(meter_value what = meter_peak) const
  { return decibels(what, left_, held_left_, power_left_); }


  // level of the right channel in tenths of dBFS: meter_floor .. 0 (full scale)
  std::int32_t right_db10(meter_value what = meter_peak) const
  { return decibels(what, right_, held_right_, power_right_); }


  // the higher level of both channels in tenths of dBFS: meter_floor .. 0 (full scale)
  std::int32_t level_db10(meter_value what = meter_peak) const
  {
    const std::int32_t l = left_db10(what);
    const std::int32_t r = right_db10(what);
    return (l > r) ? l : r;
  }


  // a sample of the left channel was at full scale: true as long as the held peak stays
  bool left_clipped() const
  { return held_left_ >= 0x7FFF0000UL; }


  // a sample of the right channel was at full scale
  bool right_clipped() const
  { return held_right_ >= 0x7FFF0000UL; }


  // a sample of one of the channels was at full scale
  bool clipped() const
  { return left_clipped() || right_clipped(); }


  // set all levels to 0
  void reset()
  {
    left_        = 0U;
    right_       = 0U;
    held_left_   = 0U;
    held_right_  = 0U;
    wait_left_   = 0U;
    wait_right_  = 0U;
    power_left_  = 0U;
    power_right_ = 0U;
  }


  /**
   * Measure frames: the way of the sound into a meter without a source. render() does it for a meter around a
   * source
   * \param stereo frames * 2 samples: L, R, L, R ...
   * \param frames Frames to measure; the time of the meter goes on by them
   */
  void add(const std::int16_t* stereo, std::size_t frames)
  {
    std::size_t done = 0U;
    while (done < frames) {
      const std::size_t part = ((frames - done) < SID_CHUNK_FRAMES) ? (frames - done) : SID_CHUNK_FRAMES;
      std::uint32_t l  = 0U;
      std::uint32_t r  = 0U;
      std::uint64_t pl = 0U;
      std::uint64_t pr = 0U;
      for (std::size_t i = done; i < (done + part); ++i) {
        const std::int32_t  sl = stereo[i * 2U];
        const std::int32_t  sr = stereo[(i * 2U) + 1U];
        const std::uint32_t al = static_cast<std::uint32_t>((sl < 0) ? -sl : sl);
        const std::uint32_t ar = static_cast<std::uint32_t>((sr < 0) ? -sr : sr);
        l   = (al > l) ? al : l;
        r   = (ar > r) ? ar : r;
        pl += al * al;
        pr += ar * ar;
      }

      // the level falls by the time of these frames; a peak above it lifts it at once
      const std::uint64_t keep = keep_of(keep_, part);
      left_  = static_cast<std::uint32_t>((left_  * keep) >> 32U);
      right_ = static_cast<std::uint32_t>((right_ * keep) >> 32U);
      left_  = ((l << 16U) > left_)  ? (l << 16U) : left_;
      right_ = ((r << 16U) > right_) ? (r << 16U) : right_;
      hold(held_left_,  wait_left_,  left_,  part, keep);
      hold(held_right_, wait_right_, right_, part, keep);

      // the mean power: what is left of it after these frames, and their share
      const std::uint64_t stay = keep_of(mean_, part);
      power_left_  = part_of(power_left_,  stay) + part_of((pl << 16U) / part, (1ULL << 32U) - stay);
      power_right_ = part_of(power_right_, stay) + part_of((pr << 16U) / part, (1ULL << 32U) - stay);
      done += part;
    }
  }


  /**
   * Produce the next frames: the frames of the source, as they are
   * \return Frames written; fewer than 'frames': the source has ended, or the meter has none
   */
  virtual std::size_t render(std::int16_t* stereo, std::size_t frames)
  {
    if (src_ == nullptr) {
      return 0U;
    }
    const std::size_t got = src_->render(stereo, frames);
    add(stereo, got);
    if (got < frames) {
      reset();      // the source has ended: nothing lets the level fall any more
    }
    return got;
  }


private:
  // part of a value that is left after one frame, when 'gone' / 2^32 of it goes in the frames of 'ms': 2^32 = all
  std::uint32_t kept(std::uint64_t gone, std::uint32_t ms) const
  {
    const std::uint64_t frames = (static_cast<std::uint64_t>(rate_) * ms) / 1000U;
    const std::uint64_t part   = (frames != 0U) ? (gone / frames) : 0xFFFFFFFFFFFFFFFFULL;
    return (part > 0xFFFFFFFFULL) ? 0U : ((part == 0U) ? 0xFFFFFFFFU : static_cast<std::uint32_t>(0U - part));
  }


  // part of a value that is left after a number of frames, of what is left after one: 2^32 = all of it
  static std::uint64_t keep_of(std::uint32_t one, std::size_t frames)
  {
    std::uint64_t result = 1ULL << 32U;
    std::uint64_t factor = one;
    for (std::size_t n = frames; n != 0U; n >>= 1U) {
      if ((n & 1U) != 0U) {
        result = (result * factor) >> 32U;
      }
      factor = (factor * factor) >> 32U;
    }
    return result;
  }


  // a part of a value below 2^48: value * share / 2^32, share up to 2^32
  static std::uint64_t part_of(std::uint64_t value, std::uint64_t share)
  { return ((value >> 32U) * share) + (((value & 0xFFFFFFFFULL) * share) >> 32U); }


  // the held peak of a channel after 'frames' frames: a level above it lifts it and it stays, then it falls
  void hold(std::uint32_t& held, std::uint32_t& wait, std::uint32_t now, std::size_t frames, std::uint64_t keep) const
  {
    if (now >= held) {
      held = now;
      wait = hold_;
    }
    else if (wait > frames) {
      wait -= static_cast<std::uint32_t>(frames);
    }
    else {
      const std::uint32_t fallen = static_cast<std::uint32_t>((held * keep) >> 32U);
      held = (fallen > now) ? fallen : now;
      wait = 0U;
    }
  }


  // a value of a channel as an amplitude: 2^31 = full scale
  static std::uint32_t amplitude(meter_value what, std::uint32_t peak, std::uint32_t held, std::uint64_t power)
  { return (what == meter_peak) ? peak : ((what == meter_held) ? held : detail::root(power << 16U)); }


  // a value of a channel in tenths of dBFS
  static std::int32_t decibels(meter_value what, std::uint32_t peak, std::uint32_t held, std::uint64_t power)
  {
    if (what == meter_rms) {
      return detail::power_db10(power, 46U);
    }
    const std::uint64_t sample = ((what == meter_held) ? held : peak) >> 16U;     // 0 .. 32768
    return detail::power_db10(sample * sample);
  }


  // a peak (2^31 = full scale) as a level of 0 .. 255 in the scale of the meter
  std::uint32_t scaled(std::uint32_t peak) const
  {
    const std::uint32_t sample = peak >> 16U;     // 0 .. 32768
    if (scale_ == meter_linear) {
      return ((sample * 255U) + 16384U) >> 15U;
    }
    if (sample == 0U) {
      return 0U;
    }

    // log2 of the sample [1 / 4096 octave]: the place of its highest bit, and the bits below it by a table
    // of log2(1 + i / 16) with the values between two entries on a line
    static const std::uint16_t log2_table[17] = {
      0U, 358U, 696U, 1016U, 1319U, 1607U, 1882U, 2145U, 2396U, 2637U, 2869U, 3092U, 3307U, 3514U, 3715U, 3908U, 4096U
    };
    std::uint32_t bit = 15U;
    while ((sample >> bit) == 0U) {
      --bit;
    }
    const std::uint32_t below  = (sample << (15U - bit)) - 32768U;       // 0 .. 32767: the bits below the highest
    const std::uint32_t index  = below >> 11U;
    const std::uint32_t rise   = static_cast<std::uint32_t>(log2_table[index + 1U] - log2_table[index]);
    const std::uint32_t octave = (bit * 4096U) + log2_table[index] + ((rise * (below & 2047U)) >> 11U);

    // an octave is 6.0206 dB: how far the sample is below full scale [1 / 1000 dB], and that on the range
    const std::uint32_t down = (((15U * 4096U) - octave) * 6021U) / 4096U;
    const std::uint32_t full = range_ * 1000U;
    return (down >= full) ? 0U : (255U - (((down * 255U) + (full / 2U)) / full));
  }
};

} // namespace sid

#endif  // _SID_EXT_METER_H_
