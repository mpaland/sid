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
// \brief sid extension: the spectrum of the sound, for a display of bars or a waterfall
//        A level meter says how loud the sound is, the spectrum says where it is: how much of it there is at
//        each frequency. A block of samples gets a Hann window and is transformed (radix 2 FFT in 32 bit
//        integers, halved in every stage, so nothing can overflow). A line of the result is rate / size wide;
//        a band is a range of frequencies and reads the strongest line in it. Bands are spread evenly over the
//        octaves, as the ear hears them: edge() gives their frequencies.
//        Two classes, the size of the block is 2^Stages samples (10 if nothing is given: 1024):
//          spectrum<Stages>          the transform of a block of samples the app holds, nothing else
//          spectrum_meter<Stages>    keeps the last samples by itself, like the level meter (ext/meter.h), and
//                                    gets the sound in one of the same two ways:
//            spectrum_meter(rate, source)    around a source: it is played in place of the source and passes
//                                            the frames on as they are
//            spectrum_meter(rate)            without a source, for sound that is not played by a source (a
//                                            decoder, a microphone): add(stereo, frames) gives it the frames
//        Functions of spectrum_meter:
//          update()                  transform the last samples: the work, done when the levels are shown
//          band(index, count)        the level of a band, when 'count' bands share the span: 0 .. 255
//          band_db10(index, count)   the same in tenths of dBFS: meter_floor (-96.0 dB) .. 0
//          set_span(low, high)       the frequencies the bands share [Hz]: 60 .. 12000 by default
//          set_range(dB)             what 0 .. 255 shows: 48 dB below full scale by default
//          analysis()                the spectrum<Stages> in it, for the single lines
//        Functions of spectrum:
//          run(samples)              transform 'size' samples of one channel
//          line(index), line_db10(index)                           the level of a line
//          band(low, high, rate), band_db10(low, high, rate)       the level of a range of frequencies [Hz]
//          edge(index, count, low, high)                           the frequency where band 'index' begins
//        A sine of full scale reads 0 dBFS and 255. As with the meter, (level * leds) / 255 are the LEDs that
//        are on. The levels do not fall by themselves: every update() is a new picture; bars that fall
//        slowly and peaks that stay are a matter of what shows them.
//        Integer only, no heap. RAM: spectrum 8 bytes per sample of the block (8 KB at 1024 samples, 2 KB for
//        spectrum<8> with 256), spectrum_meter 2 bytes per sample more. One task: add(), render() and
//        update() are called from the same task, or the app keeps them apart with its lock.
//
//          sid::sequencer        music(out.rate(), song, 0U);      // loops for ever
//          sid::spectrum_meter<> bars(out.rate(), music);
//          for (;;) {
//            out.play(bars, 40U);
//            bars.update();
//            for (std::size_t i = 0U; i < 16U; ++i) {
//              show_bar(i, (bars.band(i, 16U) * 8U) / 255U);       // 16 bars of 8 LEDs
//            }
//          }
//
///////////////////////////////////////////////////////////////////////////////

#ifndef _SID_EXT_SPECTRUM_H_
#define _SID_EXT_SPECTRUM_H_

#include "meter.h"        // the levels in dB
#include "../tone.h"      // the sine table


namespace sid {

// the spectrum of a block of 2^Stages samples
template <std::size_t Stages = 10U>
class spectrum
{
private:
  std::int32_t    re_[static_cast<std::size_t>(1U) << Stages];
  std::int32_t    im_[static_cast<std::size_t>(1U) << Stages];
  std::uint32_t   range_;       // of the levels 0 .. 255 [dB]

public:
  static const std::size_t stages = Stages;
  static const std::size_t size   = static_cast<std::size_t>(1U) << Stages;     // samples of a block
  static const std::size_t lines  = size / 2U;      // lines 0 .. half the sample rate, rate / size apart

  spectrum()
    : range_(48U)
  {
    static_assert((Stages >= 4U) && (Stages <= 12U), "a block has 16 .. 4096 samples");
    reset();
  }


  // set all lines to the lowest level
  void reset()
  {
    for (std::size_t i = 0U; i < size; ++i) {
      re_[i] = 0;
      im_[i] = 0;
    }
  }


  /**
   * Set what the levels 0 .. 255 show
   * \param db Range [dB]: a level this far below full scale, or further, reads 0. 1 .. 96, 48 by default
   */
  void set_range(std::uint32_t db)
  { range_ = (db < 1U) ? 1U : ((db > 96U) ? 96U : db); }


  /**
   * Transform a block
   * \param x 'size' samples of one channel
   * \param first The oldest sample, when x is a ring of 'size' samples: the block is x[first] .. x[size - 1],
   *              x[0] .. x[first - 1]. 0: the samples are in their order
   */
  void run(const std::int16_t* x, std::size_t first = 0U)
  {
    // Hann window 0.5 - 0.5 cos, in bit reversed order; 12 more bits keep the rounding of the stages below the noise
    for (std::size_t i = 0U; i < size; ++i) {
      const std::uint32_t phase = static_cast<std::uint32_t>(i) << (32U - Stages);
      const std::int32_t  w     = (32767 - cosine(phase)) / 2;
      const std::size_t   r     = reversed(i);
      re_[r] = static_cast<std::int32_t>((static_cast<std::int64_t>(x[(first + i) & (size - 1U)]) * w) >> 3U);
      im_[r] = 0;
    }
    for (std::size_t half = 1U; half < size; half *= 2U) {
      const std::uint32_t turn = static_cast<std::uint32_t>(0x80000000UL / half);      // phase between two twiddles
      for (std::size_t k = 0U; k < half; ++k) {
        const std::uint32_t phase = turn * static_cast<std::uint32_t>(k);
        const std::int64_t  c = cosine(phase);
        const std::int64_t  s = -static_cast<std::int64_t>(detail::sine(phase));
        for (std::size_t a = k; a < size; a += 2U * half) {
          const std::size_t  b  = a + half;
          const std::int32_t tr = static_cast<std::int32_t>(((re_[b] * c) - (im_[b] * s)) >> 15U);
          const std::int32_t ti = static_cast<std::int32_t>(((re_[b] * s) + (im_[b] * c)) >> 15U);
          re_[b] = (re_[a] - tr) / 2;
          im_[b] = (im_[a] - ti) / 2;
          re_[a] = (re_[a] + tr) / 2;
          im_[a] = (im_[a] + ti) / 2;
        }
      }
    }
  }


  /**
   * Level of a line
   * \param index 1 .. lines - 1
   * \return Tenths of dBFS, meter_floor .. 0
   */
  std::int32_t line_db10(std::size_t index) const
  { return to_db10(power(index)); }


  /**
   * Level of a band: its strongest line
   * \param low, high Edges [Hz]; a band narrower than a line takes the nearest one
   * \param sample_rate Sample rate of the block [Hz]
   * \return Tenths of dBFS, meter_floor .. 0
   */
  std::int32_t band_db10(std::uint32_t low, std::uint32_t high, std::uint32_t sample_rate) const
  {
    std::size_t first = ((low  * size) + (sample_rate / 2U)) / sample_rate;
    std::size_t last  = ((high * size) + (sample_rate / 2U)) / sample_rate;       // the first line of the next band
    first = (first < 1U) ? 1U : ((first >= lines) ? (lines - 1U) : first);
    last  = (last > lines) ? static_cast<std::size_t>(lines) : last;
    std::uint64_t top = power(first);
    for (std::size_t i = first + 1U; i < last; ++i) {
      const std::uint64_t p = power(i);
      top = (p > top) ? p : top;
    }
    return to_db10(top);
  }


  // level of a line: 0 .. 255 (full scale), 0 is the range below it or less
  std::uint32_t line(std::size_t index) const
  { return scaled(line_db10(index)); }


  // level of a band, its strongest line: 0 .. 255 (full scale)
  std::uint32_t band(std::uint32_t low, std::uint32_t high, std::uint32_t sample_rate) const
  { return scaled(band_db10(low, high, sample_rate)); }


  /**
   * Edge of a band when 'count' bands share the range low .. high evenly by octaves
   * \param index 0 .. count: the lower edge of band 'index', the upper one of the band before
   * \param count Number of bands, at least 1
   * \param low, high The range [Hz], low at least 1
   * \return Frequency [Hz]
   */
  static std::uint32_t edge(std::size_t index, std::size_t count, std::uint32_t low, std::uint32_t high)
  {
    const std::uint32_t octaves = detail::log2_q16(static_cast<std::uint64_t>(high) << 16U) - detail::log2_q16(static_cast<std::uint64_t>(low) << 16U);
    const std::uint32_t up      = static_cast<std::uint32_t>((static_cast<std::uint64_t>(octaves) * index) / ((count != 0U) ? count : 1U));
    return static_cast<std::uint32_t>(((static_cast<std::uint64_t>(low) << (up >> 16U)) * power_of_2(up & 0xFFFFU)) >> 16U);
  }


private:
  static std::int32_t cosine(std::uint32_t phase)
  { return detail::sine(phase + 0x40000000UL); }


  // the index with its bits in reverse order
  static std::size_t reversed(std::size_t i)
  {
    std::size_t r = 0U;
    for (std::size_t n = 0U; n < Stages; ++n) {
      r = (r << 1U) | (i & 1U);
      i >>= 1U;
    }
    return r;
  }


  // 2^(fraction / 65536) in Q16, 1 .. 2: square roots of 2 multiplied by the bits of the fraction
  static std::uint32_t power_of_2(std::uint32_t fraction)
  {
    static const std::uint32_t roots[8] = { 92682U, 77936U, 71468U, 68438U, 66971U, 66250U, 65892U, 65714U };
    std::uint64_t v = 65536U;
    for (std::uint32_t n = 0U; n < 8U; ++n) {
      if ((fraction & (0x8000U >> n)) != 0U) {
        v = (v * roots[n]) >> 16U;
      }
    }
    return static_cast<std::uint32_t>(v);
  }


  std::uint64_t power(std::size_t index) const
  {
    const std::int64_t r = re_[index];
    const std::int64_t i = im_[index];
    return static_cast<std::uint64_t>((r * r) + (i * i));
  }


  // a sine of full scale has a line of 2^15 * 2^12 / 4, whatever the size of the block is: half the energy is at
  // the negative frequency, the window takes half of the rest. Power 2^50, full scale of power_db10() is 2^30
  static std::int32_t to_db10(std::uint64_t value)
  { return detail::power_db10(value >> 20U); }


  // tenths of dBFS as a level of 0 .. 255 on the range
  std::uint32_t scaled(std::int32_t db10) const
  {
    const std::uint32_t down = static_cast<std::uint32_t>(-db10);     // 0 .. 960
    const std::uint32_t full = range_ * 10U;
    return (down >= full) ? 0U : (255U - (((down * 255U) + (full / 2U)) / full));
  }
};

template <std::size_t Stages> const std::size_t spectrum<Stages>::stages;
template <std::size_t Stages> const std::size_t spectrum<Stages>::size;
template <std::size_t Stages> const std::size_t spectrum<Stages>::lines;


// measures the spectrum of the source it plays, or of the frames it is given
template <std::size_t Stages = 10U>
class spectrum_meter : public source
{
private:
  source*             src_;         // the source to play and to measure, nullptr: the frames come by add()
  std::uint32_t       rate_;        // [Hz]
  std::uint32_t       low_;         // the span the bands share [Hz]
  std::uint32_t       high_;
  std::size_t         head_;        // the oldest sample of the ring
  std::int16_t        ring_[static_cast<std::size_t>(1U) << Stages];      // the last samples, left and right mixed
  spectrum<Stages>    analysis_;

public:
  static const std::size_t size = static_cast<std::size_t>(1U) << Stages;       // samples of a block

  /**
   * A meter around a source: it is played in place of the source
   * \param sample_rate Sample rate of the output [Hz], for the frequencies of the bands
   * \param src The source to play and to measure; it must stay valid while the meter plays
   */
  spectrum_meter(std::uint32_t sample_rate, source& src)
    : src_(&src)
    , rate_((sample_rate != 0U) ? sample_rate : 1U)
    , low_(60U)
    , high_(12000U)
    , head_(0U)
  { reset(); }


  /**
   * A meter without a source: add() gives it the frames
   * \param sample_rate Sample rate of the frames [Hz], for the frequencies of the bands
   */
  explicit spectrum_meter(std::uint32_t sample_rate)
    : src_(nullptr)
    , rate_((sample_rate != 0U) ? sample_rate : 1U)
    , low_(60U)
    , high_(12000U)
    , head_(0U)
  { reset(); }


  /**
   * Set what the levels 0 .. 255 show
   * \param db Range [dB]: a level this far below full scale, or further, reads 0. 1 .. 96, 48 by default
   */
  void set_range(std::uint32_t db)
  { analysis_.set_range(db); }


  /**
   * Set the frequencies the bands share, evenly by octaves
   * \param low_hz, high_hz The span [Hz]; 60 .. 12000 by default. Above half the sample rate there is no sound
   */
  void set_span(std::uint32_t low_hz, std::uint32_t high_hz)
  {
    low_  = (low_hz != 0U) ? low_hz : 1U;
    high_ = (high_hz > low_) ? high_hz : (low_ + 1U);
  }


  // forget the sound: all levels are the lowest
  void reset()
  {
    for (std::size_t i = 0U; i < size; ++i) {
      ring_[i] = 0;
    }
    analysis_.reset();
  }


  /**
   * Take frames: the way of the sound into a meter without a source. render() does it for a meter around a
   * source
   * \param stereo frames * 2 samples: L, R, L, R ...
   * \param frames Frames to take; the last 'size' of them are kept
   */
  void add(const std::int16_t* stereo, std::size_t frames)
  {
    for (std::size_t i = 0U; i < frames; ++i) {
      ring_[head_] = static_cast<std::int16_t>((static_cast<std::int32_t>(stereo[i * 2U]) + stereo[(i * 2U) + 1U]) / 2);
      head_ = (head_ + 1U) & (size - 1U);
    }
  }


  // transform the last samples: the levels are those of the sound up to now
  void update()
  { analysis_.run(ring_, head_); }


  /**
   * Level of a band, when 'count' bands share the span
   * \param index 0 .. count - 1, from the low frequencies to the high ones
   * \param count Number of bands, at least 1
   * \return 0 .. 255 (full scale), 0 is the range below it or less
   */
  std::uint32_t band(std::size_t index, std::size_t count) const
  {
    return analysis_.band(spectrum<Stages>::edge(index, count, low_, high_),
                          spectrum<Stages>::edge(index + 1U, count, low_, high_), rate_);
  }


  // level of a band in tenths of dBFS: meter_floor .. 0 (full scale)
  std::int32_t band_db10(std::size_t index, std::size_t count) const
  {
    return analysis_.band_db10(spectrum<Stages>::edge(index, count, low_, high_),
                               spectrum<Stages>::edge(index + 1U, count, low_, high_), rate_);
  }


  // the spectrum of the last update(), for its lines
  const spectrum<Stages>& analysis() const
  { return analysis_; }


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
      reset();      // the source has ended: no sound is left to show
    }
    return got;
  }
};

template <std::size_t Stages> const std::size_t spectrum_meter<Stages>::size;

} // namespace sid

#endif  // _SID_EXT_SPECTRUM_H_
