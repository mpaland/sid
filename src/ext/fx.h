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
// \brief sid extension: effects - chorus, delay and reverb, the effect units of the 90s
//        Each effect is a source around another source, like the level meter: it plays the source and adds
//        its effect. Effects are chained by putting one around the other: synth -> chorus -> delay -> reverb.
//          chorus<Frames, Sample>(rate, source)    two moving copies of the sound, left and right: width and
//                                                  shimmer; with a short delay and feedback it is a flanger
//          delay<Frames, Sample>(rate, source)     echoes that fade, also from side to side (ping-pong)
//          reverb<Frames, Sample>(rate, source)    a room: four combs and two allpasses (Schroeder, Moorer)
//          set_mix(dry, wet)                       the source and the effect: 0 .. 255 each
//        The memory of an effect is inside the object, so it is where the object is (static, stack, a member).
//        Frames is the length of its delay line, Sample what one value of the line takes:
//          std::int16_t    clean, two bytes per frame (the default)
//          std::int8_t     half the RAM, with the grain and the noise of the samplers of that time
//        The defaults (SID_CHORUS_FRAMES, SID_DELAY_FRAMES, SID_REVERB_FRAMES) take 3.5 KB for all three:
//          chorus   256 frames   512 bytes   up to 11 ms at 22050 Hz
//          delay   1024 frames  2048 bytes   echoes up to 92 ms at 22050 Hz (184 ms with std::int8_t)
//          reverb   512 frames  1024 bytes   a small room; the room grows with the frames
//        Delay and reverb keep every second frame (the mean of the two), which doubles their time for the
//        same RAM: their sound reaches up to a quarter of the sample rate - dark, like tape and the units of
//        that time. The chorus keeps every frame.
//        The input of an effect is the mean of left and right, its output is stereo. The sum of the source and
//        the effect is clipped, not wrapped. When the source ends, the effect plays on until it has faded (at
//        most SID_FX_TAIL_MS), then it ends too; around a source that never ends it never ends.
//        The effect does not own its source: the source must stay valid while the effect plays.
//        Integer only, no heap. One task: the functions are called from the task that plays.
//
//          sid::sequencer   music(out.rate(), song, 0U);
//          sid::chorus<>    wide(out.rate(), music);
//          sid::reverb<>    room(out.rate(), wide);
//          room.set_mix(255U, 96U);
//          out.play(room, 20U);                              // the last effect of the chain is played
//
///////////////////////////////////////////////////////////////////////////////

#ifndef _SID_EXT_FX_H_
#define _SID_EXT_FX_H_

#include "../synth.h"

// length of the delay line of a chorus [frames]
#ifndef SID_CHORUS_FRAMES
#define SID_CHORUS_FRAMES       256U
#endif

// length of the delay line of a delay [frames at half the sample rate]
#ifndef SID_DELAY_FRAMES
#define SID_DELAY_FRAMES        1024U
#endif

// length of all lines of a reverb together [frames at half the sample rate]
#ifndef SID_REVERB_FRAMES
#define SID_REVERB_FRAMES       512U
#endif

// longest time an effect plays on after its source has ended [ms]
#ifndef SID_FX_TAIL_MS
#define SID_FX_TAIL_MS          4000U
#endif


namespace sid {

namespace detail {

// the types a delay line can keep
template<typename Sample> struct line_sample { static const bool ok = false; };
template<> struct line_sample<std::int16_t> { static const bool ok = true; };
template<> struct line_sample<std::int8_t>  { static const bool ok = true; };


// a value limited to 16 bit
inline std::int32_t clip16(std::int32_t value)
{
  return (value > 32767) ? 32767 : ((value < -32767) ? -32767 : value);
}


// store a value in a line: 16 bit as it is, 8 bit as its upper byte. Cut towards zero, so a value that goes
// round in a feedback only gets smaller and fades to silence
inline void put(std::int16_t& cell, std::int32_t value)
{ cell = static_cast<std::int16_t>(clip16(value)); }


inline void put(std::int8_t& cell, std::int32_t value)
{ cell = static_cast<std::int8_t>(clip16(value) / 256); }


inline std::int32_t get(std::int16_t cell)
{ return cell; }


inline std::int32_t get(std::int8_t cell)
{ return static_cast<std::int32_t>(cell) * 256; }


// level 0 .. 255 as a gain of 0 .. 256, so that full scale changes nothing
inline std::int32_t fx_gain(std::uint32_t level)
{
  const std::uint32_t limited = (level > 255U) ? 255U : level;
  return static_cast<std::int32_t>(limited + (limited >> 7U));
}


// a ring of values: the newest is at age 0
template<std::size_t Frames, typename Sample>
class line
{
private:
  Sample        data_[Frames];
  std::size_t   head_;          // index of the newest value

public:
  line()
  {
    static_assert(line_sample<Sample>::ok, "a line keeps std::int16_t or std::int8_t");
    static_assert(Frames >= 16U, "a line has at least 16 frames");
    clear();
  }


  // all values are silence
  void clear()
  {
    for (std::size_t i = 0U; i < Frames; ++i) {
      data_[i] = 0;
    }
    head_ = 0U;
  }


  // a new value, the oldest goes
  void push(std::int32_t value)
  {
    head_ = (head_ + 1U == Frames) ? 0U : (head_ + 1U);
    put(data_[head_], value);
  }


  // the value of an age: 0 = the newest .. Frames - 1
  std::int32_t at(std::size_t age) const
  {
    return get(data_[(head_ >= age) ? (head_ - age) : (head_ + Frames - age)]);
  }


  // the value of an age in 1 / 256 frames, between two values on a line; up to (Frames - 2) * 256
  std::int32_t read(std::uint32_t age) const
  {
    const std::size_t   whole = age >> 8U;
    const std::int32_t  part  = static_cast<std::int32_t>(age & 0xFFU);
    const std::int32_t  now   = at(whole);
    return now + (((at(whole + 1U) - now) * part) / 256);
  }
};


// what all effects share: the source, the mix and the tail. Effect has process(in, left, right) and tail()
template<typename Effect>
class fx_base : public source
{
private:
  source&         src_;
  std::int32_t    dry_;         // gain 0 .. 256
  std::int32_t    wet_;
  std::uint32_t   tail_max_;    // frames after the end of the source, at most
  std::uint32_t   tail_;        // frames played after the end
  std::uint32_t   quiet_;       // frames the effect has been silent after the end
  bool            ended_;       // the source has ended
  bool            done_;        // the effect has faded

  static const std::int32_t silence = 16;       // a wet sample below this is silence

protected:
  fx_base(std::uint32_t sample_rate, source& src, std::uint32_t dry, std::uint32_t wet)
    : src_(src)
    , dry_(fx_gain(dry))
    , wet_(fx_gain(wet))
    , tail_max_(static_cast<std::uint32_t>((static_cast<std::uint64_t>(sample_rate) * SID_FX_TAIL_MS) / 1000U))
    , tail_(0U)
    , quiet_(0U)
    , ended_(false)
    , done_(false)
  { }


  ~fx_base()
  { }

public:
  /**
   * Set the mix of the source and the effect, also while it plays
   * \param dry Loudness of the source: 0 .. 255 (as it is)
   * \param wet Loudness of the effect: 0 .. 255
   */
  void set_mix(std::uint32_t dry, std::uint32_t wet)
  {
    dry_ = fx_gain(dry);
    wet_ = fx_gain(wet);
  }


  /**
   * Produce the next frames: the source and its effect
   * \return Frames written; fewer than 'frames': the source has ended and the effect has faded
   */
  virtual std::size_t render(std::int16_t* stereo, std::size_t frames)
  {
    if (done_) {
      return 0U;
    }
    const std::size_t got = ended_ ? 0U : src_.render(stereo, frames);
    if (got < frames) {
      ended_ = true;
      for (std::size_t s = got * 2U; s < (frames * 2U); ++s) {
        stereo[s] = 0;
      }
    }

    Effect& effect = static_cast<Effect&>(*this);
    for (std::size_t n = 0U; n < frames; ++n) {
      const std::int32_t left  = stereo[n * 2U];
      const std::int32_t right = stereo[(n * 2U) + 1U];
      std::int32_t wet_left  = 0;
      std::int32_t wet_right = 0;
      effect.process((left + right) / 2, wet_left, wet_right);
      stereo[n * 2U]        = static_cast<std::int16_t>(clip16(((left  * dry_) / 256) + ((wet_left  * wet_) / 256)));
      stereo[(n * 2U) + 1U] = static_cast<std::int16_t>(clip16(((right * dry_) / 256) + ((wet_right * wet_) / 256)));

      if (n >= got) {
        // after the end of the source: the effect ends when it has been silent for a whole line, or at the latest
        const bool silent = (wet_left < silence) && (wet_left > -silence) && (wet_right < silence) && (wet_right > -silence);
        quiet_ = silent ? (quiet_ + 1U) : 0U;
        ++tail_;
        if ((quiet_ >= effect.tail()) || (tail_ >= tail_max_)) {
          done_ = true;
          return n + 1U;
        }
      }
    }
    return frames;
  }
};

} // namespace detail


// a chorus: two copies of the sound, delayed by a time that moves, one left and one right. With a short delay
// and feedback it is a flanger
template<std::size_t Frames = SID_CHORUS_FRAMES, typename Sample = std::int16_t>
class chorus : public detail::fx_base<chorus<Frames, Sample> >
{
private:
  friend class detail::fx_base<chorus>;

  detail::line<Frames, Sample>  line_;
  std::uint32_t   rate_;        // [Hz]
  std::uint32_t   lfo_;         // phase of the LFO
  std::uint32_t   lfo_step_;    // phase per frame
  std::uint32_t   base_;        // delay in the middle [1 / 256 frame]
  std::uint32_t   depth_;       // swing of the delay [1 / 256 frame]
  std::int32_t    feedback_;    // -127 .. 127 of 128
  std::int32_t    last_;        // left copy of the frame before, for the feedback

public:
  /**
   * A chorus with a delay of 6 ms that swings by 2 ms at 0.8 Hz
   * \param sample_rate Sample rate of the output [Hz]
   * \param src The source; it must stay valid while the chorus plays
   */
  chorus(std::uint32_t sample_rate, source& src)
    : detail::fx_base<chorus>(sample_rate, src, 255U, 192U)
    , rate_(sample_rate)
    , lfo_(0U)
    , lfo_step_(0U)
    , base_(0U)
    , depth_(0U)
    , feedback_(0)
    , last_(0)
  {
    set_rate(8U);
    set_delay(60U, 20U);
  }


  /**
   * Set the rate of the movement
   * \param rate [0.1 Hz]: 8 = 0.8 Hz
   */
  void set_rate(std::uint32_t rate)
  {
    lfo_step_ = static_cast<std::uint32_t>((static_cast<std::uint64_t>(rate) << 32U) / (static_cast<std::uint64_t>(rate_) * 10U));
  }


  /**
   * Set the delay: it moves from base - depth to base + depth. The longest delay is the line, Frames - 2 frames;
   * a longer one is shortened, depth first
   * \param base Delay in the middle [0.1 ms]: 15 .. 30 is a chorus, 10 .. 50 a flanger (with feedback)
   * \param depth Swing of the delay [0.1 ms], up to base
   */
  void set_delay(std::uint32_t base, std::uint32_t depth)
  {
    const std::uint32_t longest = static_cast<std::uint32_t>(Frames - 2U) * 256U;
    std::uint32_t b = frames_of(base);
    std::uint32_t d = frames_of((depth > base) ? base : depth);
    b = (b > longest) ? longest : b;
    d = ((b + d) > longest) ? (longest - b) : d;
    base_  = b;
    depth_ = d;
  }


  /**
   * Set the feedback: a part of the left copy goes back into the line. A flanger needs it
   * \param feedback -127 .. 127 (of 128); negative inverts it, which is hollower
   */
  void set_feedback(std::int32_t feedback)
  { feedback_ = (feedback > 127) ? 127 : ((feedback < -127) ? -127 : feedback); }


  // the line is silence
  void clear()
  {
    line_.clear();
    last_ = 0;
  }


private:
  // a time [0.1 ms] in 1 / 256 frames
  std::uint32_t frames_of(std::uint32_t time) const
  {
    const std::uint64_t f = (static_cast<std::uint64_t>(time) * rate_ * 256U) / 10000U;
    return (f > 0xFFFFFFFULL) ? 0xFFFFFFFUL : static_cast<std::uint32_t>(f);
  }


  // the delay of a phase of the LFO [1 / 256 frame]
  std::uint32_t delay_of(std::uint32_t phase) const
  {
    const std::int64_t swing = (static_cast<std::int64_t>(detail::triangle(phase)) * depth_) / 32768;
    const std::int64_t delay = static_cast<std::int64_t>(base_) + swing;
    return static_cast<std::uint32_t>((delay < 0) ? 0 : delay);
  }


  void process(std::int32_t in, std::int32_t& left, std::int32_t& right)
  {
    line_.push(in + ((last_ * feedback_) / 128));
    lfo_ += lfo_step_;
    left  = line_.read(delay_of(lfo_));
    right = line_.read(delay_of(lfo_ + 0x80000000UL));      // half a period behind: the two sides move apart
    last_ = left;
  }


  // frames of silence after which the chorus has faded
  std::uint32_t tail() const
  { return static_cast<std::uint32_t>(Frames); }
};


// a delay: the sound comes back after a time, quieter with every echo; a low pass in the loop makes each echo
// darker. Ping-pong: the echoes go from left to right and back
template<std::size_t Frames = SID_DELAY_FRAMES, typename Sample = std::int16_t>
class delay : public detail::fx_base<delay<Frames, Sample> >
{
private:
  friend class detail::fx_base<delay>;

  detail::line<Frames, Sample>  line_;      // every second frame
  std::uint32_t   rate_;        // [Hz]
  std::uint32_t   time_;        // the time of an echo [frames]
  std::uint32_t   ms_;          // as it was asked for, set again when ping-pong changes the longest time
  std::int32_t    feedback_;    // 0 .. 256
  std::int32_t    damping_;     // 0 .. 255 of 256: how much of the high goes in the loop
  std::int32_t    low_;         // state of the low pass
  std::int32_t    first_;       // the first frame of a pair
  bool            odd_;         // the next frame is the second of a pair
  bool            pingpong_;

public:
  /**
   * A delay of 250 ms (or the longest the line holds) with three audible echoes
   * \param sample_rate Sample rate of the output [Hz]
   * \param src The source; it must stay valid while the delay plays
   */
  delay(std::uint32_t sample_rate, source& src)
    : detail::fx_base<delay>(sample_rate, src, 255U, 128U)
    , rate_(sample_rate)
    , time_(0U)
    , ms_(0U)
    , feedback_(0)
    , damping_(0)
    , low_(0)
    , first_(0)
    , odd_(false)
    , pingpong_(false)
  {
    set_time(250U);
    set_feedback(128U);
    set_damping(64U);
  }


  /**
   * Set the time of an echo. The longest is (Frames - 2) * 2 frames, half of that with ping-pong; a longer
   * time is shortened
   * \param ms [ms]
   */
  void set_time(std::uint32_t ms)
  {
    ms_ = ms;
    const std::uint64_t frames  = (static_cast<std::uint64_t>(rate_) * ms) / 1000U;
    const std::uint32_t longest = static_cast<std::uint32_t>(Frames - 2U) * (pingpong_ ? 1U : 2U);
    time_ = (frames > longest) ? longest : ((frames < 2U) ? 2U : static_cast<std::uint32_t>(frames));
  }


  // the time of an echo [frames], as the line allows it
  std::uint32_t time() const
  { return time_; }


  /**
   * Set how much of an echo comes back as the next one
   * \param feedback 0 (one echo) .. 255 (almost all of it, the echoes go on for a long time)
   */
  void set_feedback(std::uint32_t feedback)
  { feedback_ = detail::fx_gain(feedback) - ((feedback >= 255U) ? 1 : 0); }


  /**
   * Set the darkening of the echoes
   * \param damping 0 (every echo as bright as the sound) .. 255 (dark at once)
   */
  void set_damping(std::uint32_t damping)
  { damping_ = static_cast<std::int32_t>((damping > 255U) ? 255U : damping); }


  /**
   * Switch ping-pong: the first echo is left after the time, the next one right after twice the time, and so on
   * \param on True: ping-pong, false: every echo on both sides
   */
  void set_pingpong(bool on)
  {
    pingpong_ = on;
    set_time(ms_);
  }


  // the line is silence
  void clear()
  {
    line_.clear();
    low_ = 0;
    odd_ = false;
  }


private:
  // the age in the line of a time [frames] since now [1 / 256 of a frame of the line]. A value of the line is the
  // mean of two frames, half a frame before the second of them; 'after' is one frame later (the second frame)
  static std::uint32_t age_of(std::uint32_t frames, bool second)
  {
    const std::uint32_t age  = frames * 128U;
    const std::uint32_t back = second ? 64U : 192U;
    return (age > back) ? (age - back) : 0U;
  }


  void process(std::int32_t in, std::int32_t& left, std::int32_t& right)
  {
    const std::uint32_t loop = pingpong_ ? (time_ * 2U) : time_;     // the tap that goes back into the line
    if (!odd_) {
      first_ = in;
    }
    else {
      // the second frame of a pair: the mean of both goes into the line, with the echo of the tap. The tap is
      // a whole value of the line (the nearest), so an echo stays as sharp as the one before
      const std::uint32_t age = age_of(loop, true);
      const std::int32_t  tap = line_.at(((age > 256U) ? (age - 128U) : 128U) >> 8U);
      low_ += ((tap - low_) * (256 - damping_)) / 256;
      line_.push(((first_ + in) / 2) + ((low_ * feedback_) / 256));
    }
    left  = line_.read(age_of(time_, odd_));
    right = pingpong_ ? line_.read(age_of(loop, odd_)) : left;
    odd_  = !odd_;
  }


  // frames of silence after which the delay has faded: the line
  std::uint32_t tail() const
  { return static_cast<std::uint32_t>(Frames) * 2U; }
};


// a reverb: two allpasses that spread the sound, then four combs with a low pass in each loop (Schroeder,
// Moorer; the lengths have the ratios of the first combs and allpasses of Freeverb). Left is the sum of the
// combs, right the sum with every second comb inverted: two different rooms of the same size
template<std::size_t Frames = SID_REVERB_FRAMES, typename Sample = std::int16_t>
class reverb : public detail::fx_base<reverb<Frames, Sample> >
{
private:
  friend class detail::fx_base<reverb>;

  typedef struct tag_part {
    std::size_t     start;      // first value in the memory
    std::size_t     length;     // values
    std::size_t     at;         // the next value, 0 .. length - 1
    std::int32_t    low;        // comb: state of the low pass
  } part;

  Sample          data_[Frames];  // the lines of all parts, every second frame
  part            part_[6];       // 0, 1: the allpasses, 2 .. 5: the combs
  std::int32_t    feedback_;      // of the combs: 0 .. 256
  std::int32_t    damping_;       // 0 .. 255 of 256
  std::int32_t    first_;         // the first frame of a pair
  std::int32_t    left_;          // output of the pair before and of this one
  std::int32_t    right_;
  std::int32_t    left_before_;
  std::int32_t    right_before_;
  bool            odd_;           // the next frame is the second of a pair

public:
  /**
   * A reverb of a medium size
   * \param sample_rate Sample rate of the output [Hz]
   * \param src The source; it must stay valid while the reverb plays
   */
  reverb(std::uint32_t sample_rate, source& src)
    : detail::fx_base<reverb>(sample_rate, src, 255U, 96U)
    , feedback_(0)
    , damping_(0)
    , first_(0)
    , left_(0)
    , right_(0)
    , left_before_(0)
    , right_before_(0)
    , odd_(false)
  {
    static_assert(detail::line_sample<Sample>::ok, "a reverb keeps std::int16_t or std::int8_t");
    static_assert(Frames >= 64U, "a reverb has at least 64 frames");

    // the lengths of Freeverb (44.1 kHz): allpasses 556, 441, combs 1116, 1188, 1277, 1356 - on the frames
    static const std::uint16_t ratio[6] = { 556U, 441U, 1116U, 1188U, 1277U, 1356U };
    std::size_t start = 0U;
    for (std::size_t i = 0U; i < 6U; ++i) {
      part_[i].start  = start;
      part_[i].length = (static_cast<std::size_t>(ratio[i]) * Frames) / 5934U;
      part_[i].at     = 0U;
      part_[i].low    = 0;
      start += part_[i].length;
    }
    clear();
    set_size(160U);
    set_damping(96U);
  }


  /**
   * Set the size of the room: how long the sound goes on
   * \param size 0 (short) .. 255 (very long)
   */
  void set_size(std::uint32_t size)
  {
    const std::int32_t s = static_cast<std::int32_t>((size > 255U) ? 255U : size);
    feedback_ = 180 + ((s * 72) / 255);     // 0.70 .. 0.98
  }


  /**
   * Set how much the walls take of the high
   * \param damping 0 (hard walls, bright) .. 255 (soft walls, dark)
   */
  void set_damping(std::uint32_t damping)
  { damping_ = static_cast<std::int32_t>(((damping > 255U) ? 255U : damping) * 7U / 8U); }


  // the room is silent
  void clear()
  {
    for (std::size_t i = 0U; i < Frames; ++i) {
      data_[i] = 0;
    }
    for (std::size_t i = 0U; i < 6U; ++i) {
      part_[i].at  = 0U;
      part_[i].low = 0;
    }
    left_         = 0;
    right_        = 0;
    left_before_  = 0;
    right_before_ = 0;
    odd_          = false;
  }


private:
  // an allpass: the sound with a delayed copy of itself, the color stays
  std::int32_t allpass(part& p, std::int32_t in)
  {
    Sample&            cell    = data_[p.start + p.at];
    const std::int32_t delayed = detail::get(cell);
    detail::put(cell, in + (delayed / 2));
    p.at = (p.at + 1U == p.length) ? 0U : (p.at + 1U);
    return delayed - in;
  }


  // a comb: the sound comes back after the length, quieter and darker every time
  std::int32_t comb(part& p, std::int32_t in)
  {
    Sample&            cell    = data_[p.start + p.at];
    const std::int32_t delayed = detail::get(cell);
    p.low += ((delayed - p.low) * (256 - damping_)) / 256;
    detail::put(cell, in + ((p.low * feedback_) / 256));
    p.at = (p.at + 1U == p.length) ? 0U : (p.at + 1U);
    return delayed;
  }


  void process(std::int32_t in, std::int32_t& left, std::int32_t& right)
  {
    if (!odd_) {
      first_ = in;
      // between the output of the pair before and the one of this pair
      left  = (left_before_  + left_)  / 2;
      right = (right_before_ + right_) / 2;
    }
    else {
      // the second frame of a pair: the room takes the mean of both
      std::int32_t spread = allpass(part_[0], ((first_ + in) / 2) / 4);
      spread = allpass(part_[1], spread);
      const std::int32_t comb0 = comb(part_[2], spread);
      const std::int32_t comb1 = comb(part_[3], spread);
      const std::int32_t comb2 = comb(part_[4], spread);
      const std::int32_t comb3 = comb(part_[5], spread);
      left_before_  = left_;
      right_before_ = right_;
      left_  = comb0 + comb1 + comb2 + comb3;
      right_ = comb0 - comb1 + comb2 - comb3;
      left   = left_before_;
      right  = right_before_;
    }
    odd_ = !odd_;
  }


  // frames of silence after which the room is silent: all its lines
  std::uint32_t tail() const
  { return static_cast<std::uint32_t>(Frames) * 2U; }
};

} // namespace sid

#endif  // _SID_EXT_FX_H_
