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
// \brief sid tests: the level meter (ext/meter.h)
//        The sources are constant values of a known length, so every peak is known: the frames pass through
//        as they are, the linear and the logarithmic scale (against decibels in floating point), the switch
//        between them, the fall of the level and the end of the source. Then what a meter has besides the
//        peak: frames given by add() without a source, the levels in tenths of dBFS, the RMS level, the held
//        peak and the clip.
//
///////////////////////////////////////////////////////////////////////////////

#include <cmath>
#include <vector>

#include "sid/src/tone.h"
#include "sid/src/ext/meter.h"

#include "test.h"


namespace {

// a source of constant values, one after the other, which ends after the last
class levels : public sid::source
{
private:
  typedef struct tag_step {
    std::int16_t    left;
    std::int16_t    right;
    std::size_t     frames;
  } step;

  std::vector<step>   steps_;
  std::size_t         index_;

public:
  levels()
    : index_(0U)
  { }

  levels(int left, int right, std::size_t frames)
    : index_(0U)
  { (void)add(left, right, frames); }

  levels& add(int left, int right, std::size_t frames)
  {
    const step s = { static_cast<std::int16_t>(left), static_cast<std::int16_t>(right), frames };
    steps_.push_back(s);
    return *this;
  }

  virtual std::size_t render(std::int16_t* stereo, std::size_t frames)
  {
    std::size_t n = 0U;
    while ((n < frames) && (index_ < steps_.size())) {
      step& s = steps_[index_];
      if (s.frames == 0U) {
        ++index_;
        continue;
      }
      stereo[n * 2U]      = s.left;
      stereo[n * 2U + 1U] = s.right;
      --s.frames;
      ++n;
    }
    return n;
  }
};

// render frames of a source in chunks; returns the frames it gave
std::size_t run(sid::source& src, std::size_t frames, std::size_t chunk = SID_CHUNK_FRAMES)
{
  std::vector<std::int16_t> buffer(chunk * 2U);
  std::size_t done = 0U;
  while (done < frames) {
    const std::size_t want = ((frames - done) < chunk) ? (frames - done) : chunk;
    const std::size_t got  = src.render(&buffer[0], want);
    done += got;
    if (got < want) {
      break;
    }
  }
  return done;
}

// what a meter reads for one sample on the left channel
std::uint32_t reading(int sample, sid::meter_type scale, std::uint32_t range = 48U)
{
  levels src(sample, 0, 1U);
  sid::meter vu(48000U, src, scale);
  vu.set_range(range);
  std::int16_t frame[2] = { 0, 0 };
  (void)vu.render(frame, 1U);
  return vu.left();
}

// what the logarithmic scale is to read for an amplitude, in floating point
int log_level(double amplitude, double range)
{
  if (amplitude < 1.0) {
    return 0;
  }
  const double down  = -20.0 * std::log10(amplitude / 32768.0);
  const double level = 255.0 - ((255.0 * down) / range);
  return (level <= 0.0) ? 0 : static_cast<int>(level + 0.5);
}

bool close_to(std::uint32_t value, int expected, int tolerance)
{
  const int diff = static_cast<int>(value) - expected;
  return (diff >= -tolerance) && (diff <= tolerance);
}

} // namespace


TEST_CASE(sid_meter_through)
{
  // the frames of a tone through a meter are the frames of the tone, in chunks of any size
  static const std::size_t chunks[] = { 1U, 37U, 64U, 100U, 1000U };
  for (std::size_t c = 0U; c < (sizeof(chunks) / sizeof(chunks[0])); ++c) {
    sid::tone plain(22050U);
    sid::tone inside(22050U);
    plain.set(440U, 50U);
    inside.set(440U, 50U);
    sid::meter vu(22050U, inside);

    std::vector<std::int16_t> a(chunks[c] * 2U);
    std::vector<std::int16_t> b(chunks[c] * 2U);
    std::size_t frames = 0U;
    bool same = true;
    bool loud = false;
    for (;;) {
      const std::size_t na = plain.render(&a[0], chunks[c]);
      const std::size_t nb = vu.render(&b[0], chunks[c]);
      same = same && (na == nb);
      for (std::size_t i = 0U; same && (i < (na * 2U)); ++i) {
        same = (a[i] == b[i]);
      }
      frames += nb;
      if ((na < chunks[c]) || (nb < chunks[c])) {
        break;
      }
      loud = loud || (vu.level() > 200U);
    }
    CHECK(same);
    CHECK_EQ(frames, 1102U);          // 50 ms
    CHECK(loud);                      // level 128 of the tone: -6 dB
    CHECK_EQ(vu.level(), 0U);         // the tone has ended
  }

  // nothing asked, nothing changed
  levels src(1000, 1000, 10U);
  sid::meter vu(22050U, src);
  std::int16_t frame[2] = { 0, 0 };
  CHECK_EQ(vu.render(frame, 0U), 0U);
  CHECK_EQ(vu.render(frame, 1U), 1U);
  CHECK(vu.level() != 0U);
  CHECK_EQ(vu.render(frame, 0U), 0U);
  CHECK(vu.level() != 0U);            // no frame asked is not the end
}


TEST_CASE(sid_meter_linear)
{
  // the level is the amplitude, of both signs
  CHECK_EQ(reading(0, sid::meter_linear), 0U);
  CHECK_EQ(reading(64, sid::meter_linear), 0U);
  CHECK_EQ(reading(65, sid::meter_linear), 1U);
  CHECK_EQ(reading(8192, sid::meter_linear), 64U);
  CHECK_EQ(reading(16384, sid::meter_linear), 128U);
  CHECK_EQ(reading(-16384, sid::meter_linear), 128U);
  CHECK_EQ(reading(32767, sid::meter_linear), 255U);
  CHECK_EQ(reading(-32768, sid::meter_linear), 255U);

  // the range of the logarithmic scale is nothing to the linear one
  CHECK_EQ(reading(16384, sid::meter_linear, 6U), 128U);

  // the channels apart, the level is the higher one
  levels src(100, -20000, 10U);
  sid::meter vu(48000U, src, sid::meter_linear);
  CHECK_EQ(run(vu, 5U), 5U);
  CHECK_EQ(vu.left(), 1U);
  CHECK_EQ(vu.right(), 156U);
  CHECK_EQ(vu.level(), 156U);

  // the peak of the frames counts, wherever it is in them
  levels peak;
  peak.add(1000, 0, 10U).add(30000, 0, 1U).add(1000, 0, 10U).add(0, -30000, 1U).add(0, 0, 10U);
  sid::meter vu2(48000U, peak, sid::meter_linear);
  CHECK_EQ(run(vu2, 32U), 32U);
  CHECK(close_to(vu2.left(), 233, 1));
  CHECK(close_to(vu2.right(), 233, 1));
}


TEST_CASE(sid_meter_log)
{
  // 255 is full scale, 0 is the range below it: 48 dB
  CHECK_EQ(reading(-32768, sid::meter_log), 255U);
  CHECK_EQ(reading(32767, sid::meter_log), 255U);
  CHECK_EQ(reading(16384, sid::meter_log), 223U);       //  -6.02 dB
  CHECK_EQ(reading(-16384, sid::meter_log), 223U);
  CHECK_EQ(reading(2048, sid::meter_log), 127U);        // -24.08 dB
  CHECK_EQ(reading(256, sid::meter_log), 31U);          // -42.14 dB
  CHECK_EQ(reading(128, sid::meter_log), 0U);           // -48.16 dB
  CHECK_EQ(reading(1, sid::meter_log), 0U);
  CHECK_EQ(reading(0, sid::meter_log), 0U);

  // every amplitude against decibels in floating point; a higher amplitude never reads lower
  static const std::uint32_t ranges[] = { 1U, 6U, 24U, 48U, 60U, 96U };
  for (std::size_t r = 0U; r < (sizeof(ranges) / sizeof(ranges[0])); ++r) {
    std::size_t   wrong   = 0U;
    std::size_t   falling = 0U;
    std::uint32_t before  = 0U;
    for (int sample = 0; sample <= 32768; ++sample) {
      levels one(-sample, 0, 2U);
      sid::meter m(48000U, one);
      m.set_range(ranges[r]);
      std::int16_t frame[2] = { 0, 0 };
      (void)m.render(frame, 1U);
      const std::uint32_t level = m.left();
      wrong   += close_to(level, log_level(sample, ranges[r]), 1) ? 0U : 1U;
      falling += (level < before) ? 1U : 0U;
      before   = level;
    }
    CHECK_EQ(wrong, 0U);
    CHECK_EQ(falling, 0U);
    CHECK_EQ(before, 255U);
  }

  // other ranges
  CHECK_EQ(reading(16384, sid::meter_log, 24U), 191U);
  CHECK_EQ(reading(2048, sid::meter_log, 24U), 0U);
  CHECK_EQ(reading(1, sid::meter_log, 96U), 15U);       // -90.3 dB

  // the range is limited to 1 .. 96 dB
  CHECK_EQ(reading(1, sid::meter_log, 1000U), 15U);
  CHECK_EQ(reading(30000, sid::meter_log, 0U), reading(30000, sid::meter_log, 1U));
  CHECK(reading(30000, sid::meter_log, 1U) != 0U);      // -0.77 dB
  CHECK_EQ(reading(29000, sid::meter_log, 1U), 0U);     // -1.06 dB
}


TEST_CASE(sid_meter_switch)
{
  levels src(16384, 4096, 100U);
  sid::meter vu(48000U, src);
  CHECK(vu.scale() == sid::meter_log);                  // the scale a meter has if none is given
  CHECK_EQ(run(vu, 1U), 1U);
  CHECK_EQ(vu.left(), 223U);
  CHECK_EQ(vu.right(), 159U);                           // -18.06 dB

  // the same peak in the other scale, without a frame in between
  vu.set_scale(sid::meter_linear);
  CHECK(vu.scale() == sid::meter_linear);
  CHECK_EQ(vu.left(), 128U);
  CHECK_EQ(vu.right(), 32U);
  CHECK_EQ(vu.level(), 128U);

  // and back, also while it plays
  CHECK_EQ(run(vu, 10U), 10U);
  vu.set_scale(sid::meter_log);
  CHECK_EQ(vu.left(), 223U);
  CHECK_EQ(vu.level(), 223U);

  // a meter that is linear from the start
  levels src2(16384, 0, 100U);
  sid::meter linear(48000U, src2, sid::meter_linear);
  CHECK_EQ(run(linear, 1U), 1U);
  CHECK_EQ(linear.left(), 128U);
}


TEST_CASE(sid_meter_fall)
{
  const std::uint32_t rate = 48000U;

  // after a burst the level falls by 20 dB in 300 ms, and by 10 dB in half of it, in chunks of any size
  static const std::size_t chunks[] = { 1U, 7U, 64U, 100U, 4096U };
  for (std::size_t c = 0U; c < (sizeof(chunks) / sizeof(chunks[0])); ++c) {
    levels src;
    src.add(32000, 0, 64U).add(0, 0, 100000U);
    sid::meter vu(rate, src);
    vu.set_range(96U);
    CHECK_EQ(run(vu, 64U, chunks[c]), 64U);
    CHECK_EQ(vu.left(), static_cast<std::uint32_t>(log_level(32000.0, 96.0)));
    CHECK_EQ(run(vu, 7200U, chunks[c]), 7200U);
    CHECK(close_to(vu.left(), log_level(32000.0 / std::sqrt(10.0), 96.0), 1));
    CHECK_EQ(run(vu, 7200U, chunks[c]), 7200U);
    CHECK(close_to(vu.left(), log_level(3200.0, 96.0), 1));
    vu.set_scale(sid::meter_linear);
    CHECK(close_to(vu.left(), 25, 1));                  // a tenth of 249
    CHECK_EQ(vu.right(), 0U);
  }

  // it rises at once, and what is below the level does not lift it
  {
    levels src;
    src.add(32000, 0, 64U).add(0, 0, 14400U).add(100, 0, 1U).add(20000, 0, 1U).add(0, 0, 100U);
    sid::meter vu(rate, src);
    vu.set_range(96U);
    CHECK_EQ(run(vu, 64U + 14400U), 64U + 14400U);
    const std::uint32_t low = vu.left();
    CHECK(close_to(low, log_level(3200.0, 96.0), 1));
    CHECK_EQ(run(vu, 1U), 1U);
    CHECK_EQ(vu.left(), low);
    CHECK_EQ(run(vu, 1U), 1U);
    CHECK_EQ(vu.left(), static_cast<std::uint32_t>(log_level(20000.0, 96.0)));
  }

  // another time of the fall: 20 dB in 50 ms; the channels fall on their own
  {
    levels src;
    src.add(30000, 30000, 100U).add(0, 30000, 2400U).add(0, 0, 10U);
    sid::meter vu(rate, src);
    vu.set_range(96U);
    vu.set_fall(50U);
    CHECK_EQ(run(vu, 2500U), 2500U);
    CHECK(close_to(vu.left(), log_level(3000.0, 96.0), 1));
    CHECK_EQ(vu.right(), static_cast<std::uint32_t>(log_level(30000.0, 96.0)));
    CHECK_EQ(vu.level(), vu.right());
  }

  // a long fall: hardly anything in 300 ms (0.6 dB)
  {
    levels src;
    src.add(32000, 0, 64U).add(0, 0, 100000U);
    sid::meter vu(rate, src);
    vu.set_range(96U);
    vu.set_fall(10000U);
    CHECK_EQ(run(vu, 64U + 14400U), 64U + 14400U);
    CHECK(close_to(vu.left(), log_level(32000.0 / std::pow(10.0, 0.03), 96.0), 1));
  }

  // no fall: the level is the peak of the last frames
  {
    levels src;
    src.add(32000, 0, 64U).add(0, 0, 1U).add(500, 0, 100U);
    sid::meter vu(rate, src, sid::meter_linear);
    vu.set_fall(0U);
    CHECK_EQ(run(vu, 64U), 64U);
    CHECK_EQ(vu.left(), 249U);
    CHECK_EQ(run(vu, 1U), 1U);
    CHECK_EQ(vu.left(), 0U);
    CHECK_EQ(run(vu, 50U), 50U);
    CHECK_EQ(vu.left(), 4U);
  }

  // without a sample rate there is no time: no fall either
  {
    levels src;
    src.add(32000, 0, 64U).add(0, 0, 100U);
    sid::meter vu(0U, src, sid::meter_linear);
    CHECK_EQ(run(vu, 64U), 64U);
    CHECK_EQ(vu.left(), 249U);
    CHECK_EQ(run(vu, 1U), 1U);
    CHECK_EQ(vu.left(), 0U);
  }

  // reset, and the end of the source: the level is 0
  {
    levels src(20000, 20000, 164U);
    sid::meter vu(rate, src);
    CHECK_EQ(run(vu, 10U), 10U);
    CHECK(vu.level() > 200U);
    vu.reset();
    CHECK_EQ(vu.level(), 0U);
    CHECK_EQ(run(vu, 90U), 90U);
    CHECK(vu.level() > 200U);

    std::int16_t buffer[SID_CHUNK_FRAMES * 2U];
    CHECK_EQ(vu.render(buffer, SID_CHUNK_FRAMES), static_cast<std::size_t>(SID_CHUNK_FRAMES));
    CHECK(vu.level() > 200U);         // its last frames, but the source has not said that it has ended
    CHECK_EQ(vu.render(buffer, SID_CHUNK_FRAMES), 0U);
    CHECK_EQ(vu.left(), 0U);
    CHECK_EQ(vu.right(), 0U);
  }
}


namespace {

const double pi = 3.14159265358979323846;

// 'frames' frames of a sine, the same on both channels
std::vector<std::int16_t> sine(double amplitude, double hz, double rate, std::size_t frames)
{
  std::vector<std::int16_t> stereo(frames * 2U);
  for (std::size_t i = 0U; i < frames; ++i) {
    const double v = amplitude * std::sin((2.0 * pi * hz * static_cast<double>(i)) / rate);
    stereo[i * 2U]        = static_cast<std::int16_t>(std::floor(v + 0.5));
    stereo[(i * 2U) + 1U] = stereo[i * 2U];
  }
  return stereo;
}

// tenths of dBFS of an amplitude, in floating point
int db10_of(double amplitude)
{
  if (amplitude <= 0.0) {
    return sid::meter_floor;
  }
  const double db10 = 200.0 * std::log10(amplitude / 32768.0);
  return (db10 < sid::meter_floor) ? sid::meter_floor : static_cast<int>(std::floor(db10 + 0.5));
}

bool db_close_to(std::int32_t value, int expected, int tolerance)
{
  const int diff = static_cast<int>(value) - expected;
  return (diff >= -tolerance) && (diff <= tolerance);
}

} // namespace


TEST_CASE(sid_meter_maths)
{
  // the logarithm against the one of the PC
  for (std::uint64_t v = 1U; v < (static_cast<std::uint64_t>(1U) << 50U); v = (v * 3U) + 1U) {
    const double want = std::log2(static_cast<double>(v)) * 65536.0;
    CHECK(std::fabs(static_cast<double>(sid::detail::log2_q16(v)) - want) <= 2.0);
  }
  CHECK_EQ(sid::detail::log2_q16(1U), 0U);
  CHECK_EQ(sid::detail::log2_q16(65536U), 16U * 65536U);

  // the level of a power, whatever its full scale is
  CHECK_EQ(sid::detail::power_db10(0U), sid::meter_floor);
  CHECK_EQ(sid::detail::power_db10(1U), -903);
  CHECK_EQ(sid::detail::power_db10(static_cast<std::uint64_t>(1U) << 30U), 0);
  CHECK_EQ(sid::detail::power_db10(static_cast<std::uint64_t>(1U) << 40U), 0);           // above full scale
  CHECK_EQ(sid::detail::power_db10(static_cast<std::uint64_t>(1U) << 46U, 46U), 0);
  CHECK_EQ(sid::detail::power_db10(static_cast<std::uint64_t>(1U) << 36U, 46U), -301);
  CHECK_EQ(sid::detail::power_db10(1U, 46U), sid::meter_floor);
  for (std::uint32_t a = 1U; a <= 32768U; a += 7U) {
    CHECK(db_close_to(sid::detail::power_db10(static_cast<std::uint64_t>(a) * a), db10_of(a), 1));
  }

  // the square root, rounded down
  CHECK_EQ(sid::detail::root(0U), 0U);
  CHECK_EQ(sid::detail::root(1U), 1U);
  CHECK_EQ(sid::detail::root(3U), 1U);
  CHECK_EQ(sid::detail::root(4U), 2U);
  CHECK_EQ(sid::detail::root(static_cast<std::uint64_t>(1U) << 62U), 0x80000000UL);
  CHECK_EQ(sid::detail::root(0xFFFFFFFFFFFFFFFFULL), 0xFFFFFFFFUL);
  for (std::uint64_t v = 2U; v < (static_cast<std::uint64_t>(1U) << 62U); v = (v * 5U) + 3U) {
    const std::uint64_t r = sid::detail::root(v);
    CHECK(((r * r) <= v) && (((r + 1U) * (r + 1U)) > v));
  }
}


TEST_CASE(sid_meter_add)
{
  // a meter that is given the frames reads what a meter around the source reads, whatever is read
  sid::tone inside(22050U);
  sid::tone again(22050U);
  inside.set(440U, 400U, sid::wave_sine, 200U);
  again.set(440U, 400U, sid::wave_sine, 200U);
  sid::meter around(22050U, inside);
  sid::meter fed(22050U);
  static const sid::meter_value values[] = { sid::meter_peak, sid::meter_rms, sid::meter_held };
  std::int16_t a[100U * 2U];
  std::int16_t b[100U * 2U];
  bool same = true;
  for (std::size_t round = 0U; round < 40U; ++round) {
    CHECK_EQ(around.render(a, 100U), 100U);
    CHECK_EQ(again.render(b, 100U), 100U);
    fed.add(b, 100U);
    for (std::size_t v = 0U; v < 3U; ++v) {
      same = same && (around.left(values[v]) == fed.left(values[v])) && (around.right(values[v]) == fed.right(values[v])) &&
             (around.level(values[v]) == fed.level(values[v])) && (around.left_db10(values[v]) == fed.left_db10(values[v])) &&
             (around.right_db10(values[v]) == fed.right_db10(values[v])) && (around.level_db10(values[v]) == fed.level_db10(values[v]));
    }
  }
  CHECK(same);
  CHECK(fed.level() > 200U);
  CHECK(fed.level(sid::meter_rms) > 180U);
  CHECK(fed.level(sid::meter_rms) < fed.level());

  // it plays nothing: no frames, and its level stays
  const std::uint32_t before = fed.level();
  CHECK_EQ(fed.render(a, 100U), 0U);
  CHECK_EQ(fed.level(), before);

  // no frames given, nothing changed; reset sets all of it to 0
  fed.add(b, 0U);
  CHECK_EQ(fed.level(), before);
  fed.reset();
  CHECK_EQ(fed.level(), 0U);
  CHECK_EQ(fed.level(sid::meter_rms), 0U);
  CHECK_EQ(fed.level(sid::meter_held), 0U);
  CHECK_EQ(fed.level_db10(), sid::meter_floor);
  CHECK_EQ(fed.level_db10(sid::meter_rms), sid::meter_floor);
  CHECK_EQ(fed.level_db10(sid::meter_held), sid::meter_floor);

  // a linear one from the start
  sid::meter linear(48000U, sid::meter_linear);
  CHECK(linear.scale() == sid::meter_linear);
  const std::int16_t frame[2] = { 16384, -8192 };
  linear.add(frame, 1U);
  CHECK_EQ(linear.left(), 128U);
  CHECK_EQ(linear.right(), 64U);
  CHECK(sid::meter(48000U).scale() == sid::meter_log);
}


TEST_CASE(sid_meter_db10)
{
  // every amplitude against decibels in floating point, whatever the scale and the range of the meter are
  std::size_t wrong = 0U;
  for (int sample = 0; sample <= 32768; ++sample) {
    sid::meter m(48000U, ((sample & 1) != 0) ? sid::meter_linear : sid::meter_log);
    m.set_range(6U);
    const std::int16_t frame[2] = { static_cast<std::int16_t>(-sample), 0 };
    m.add(frame, 1U);
    wrong += db_close_to(m.left_db10(), db10_of(sample), 1) ? 0U : 1U;
    wrong += (m.right_db10() == sid::meter_floor) ? 0U : 1U;
    wrong += (m.level_db10() == m.left_db10()) ? 0U : 1U;
    wrong += (m.left_db10(sid::meter_held) == m.left_db10()) ? 0U : 1U;
  }
  CHECK_EQ(wrong, 0U);

  sid::meter vu(48000U);
  const std::int16_t frame[2] = { 16384, -32768 };
  vu.add(frame, 1U);
  CHECK_EQ(vu.left_db10(), -60);
  CHECK_EQ(vu.right_db10(), 0);
  CHECK_EQ(vu.level_db10(), 0);
}


TEST_CASE(sid_meter_rms)
{
  const std::uint32_t rate = 48000U;

  // a constant value is its own RMS, a sine is 3.01 dB below its peak
  {
    const std::vector<std::int16_t> flat(48000U * 2U, 8192);
    sid::meter vu(rate);
    vu.add(&flat[0], 48000U);
    CHECK(db_close_to(vu.left_db10(sid::meter_rms), -120, 1));
    CHECK(db_close_to(vu.left_db10(sid::meter_rms), vu.left_db10(), 1));
    CHECK(close_to(vu.left(sid::meter_rms), log_level(8192.0, 48.0), 1));
    vu.set_scale(sid::meter_linear);
    CHECK(close_to(vu.right(sid::meter_rms), 64, 1));
  }
  static const double amplitudes[] = { 32767.0, 10000.0, 1000.0, 100.0, 20.0 };
  for (std::size_t a = 0U; a < (sizeof(amplitudes) / sizeof(amplitudes[0])); ++a) {
    const std::vector<std::int16_t> wave = sine(amplitudes[a], 1000.0, rate, 48000U);
    static const std::size_t chunks[] = { 1U, 48U, 1000U, 48000U };
    for (std::size_t c = 0U; c < (sizeof(chunks) / sizeof(chunks[0])); ++c) {
      sid::meter vu(rate);
      vu.set_range(96U);
      for (std::size_t done = 0U; done < 48000U; done += chunks[c]) {
        vu.add(&wave[done * 2U], chunks[c]);
      }
      const double rms = amplitudes[a] / std::sqrt(2.0);
      CHECK(db_close_to(vu.left_db10(sid::meter_rms), db10_of(rms), 2));
      CHECK(db_close_to(vu.level_db10(sid::meter_rms), db10_of(rms), 2));
      CHECK(close_to(vu.right(sid::meter_rms), log_level(rms, 96.0), 2));
    }
  }

  // the mean of 50 ms: after that time 63 % of a new power is in it, 2.0 dB below; a longer mean is slower
  {
    const std::vector<std::int16_t> flat(4800U * 2U, 16384);
    sid::meter vu(rate);
    vu.add(&flat[0], 2400U);
    CHECK(db_close_to(vu.left_db10(sid::meter_rms), -60 - 20, 1));
    vu.add(&flat[0], 4800U);
    vu.add(&flat[0], 4800U);
    vu.add(&flat[0], 4800U);
    CHECK(db_close_to(vu.left_db10(sid::meter_rms), -60, 1));

    sid::meter slow(rate);
    slow.set_average(200U);
    slow.add(&flat[0], 2400U);
    CHECK(db_close_to(slow.left_db10(sid::meter_rms), -60 - 66, 2));      // 22 % of the power
    slow.add(&flat[0], 4800U);
    slow.add(&flat[0], 2400U);
    CHECK(db_close_to(slow.left_db10(sid::meter_rms), -60 - 20, 1));

    // and it goes as it came: 4.3 dB in the time of the mean
    const std::vector<std::int16_t> silence(2400U * 2U, 0);
    vu.add(&silence[0], 2400U);
    CHECK(db_close_to(vu.left_db10(sid::meter_rms), -60 - 43, 2));
  }

  // no mean: the RMS of the last frames
  {
    const std::vector<std::int16_t> flat(100U * 2U, 16384);
    const std::vector<std::int16_t> soft(SID_CHUNK_FRAMES * 2U, 1024);
    sid::meter vu(rate);
    vu.set_average(0U);
    vu.add(&flat[0], 100U);
    CHECK_EQ(vu.left_db10(sid::meter_rms), -60);
    vu.add(&soft[0], SID_CHUNK_FRAMES);
    CHECK_EQ(vu.left_db10(sid::meter_rms), -301);
  }

  // the channels apart; the end of the source takes the RMS level too
  {
    levels src(16384, 4096, 48000U);
    sid::meter vu(rate, src);
    CHECK_EQ(run(vu, 24000U), 24000U);
    CHECK(db_close_to(vu.left_db10(sid::meter_rms), -60, 1));
    CHECK(db_close_to(vu.right_db10(sid::meter_rms), -181, 1));
    CHECK_EQ(vu.level_db10(sid::meter_rms), vu.left_db10(sid::meter_rms));
    CHECK_EQ(run(vu, 48000U), 24000U);
    CHECK_EQ(vu.left_db10(sid::meter_rms), sid::meter_floor);
    CHECK_EQ(vu.level(sid::meter_rms), 0U);
  }
}


TEST_CASE(sid_meter_held)
{
  const std::uint32_t rate = 48000U;

  // the highest peak stays for 1.5 s, then it falls as the level does: 20 dB in 300 ms
  static const std::size_t chunks[] = { 1U, 7U, 64U, 100U, 4096U };
  for (std::size_t c = 0U; c < (sizeof(chunks) / sizeof(chunks[0])); ++c) {
    levels src;
    src.add(32000, 0, 64U).add(0, 0, 200000U);
    sid::meter vu(rate, src);
    vu.set_range(96U);
    CHECK_EQ(run(vu, 64U, chunks[c]), 64U);
    CHECK_EQ(vu.left(sid::meter_held), vu.left());
    CHECK_EQ(run(vu, 62400U, chunks[c]), 62400U);             // 1.3 s: the level is far down, the held peak is not
    CHECK(vu.left() < 20U);
    CHECK_EQ(vu.left(sid::meter_held), static_cast<std::uint32_t>(log_level(32000.0, 96.0)));
    CHECK_EQ(vu.left_db10(sid::meter_held), -2);
    CHECK_EQ(vu.right(sid::meter_held), 0U);
    CHECK_EQ(run(vu, 9600U + 7200U, chunks[c]), 9600U + 7200U);       // the rest of the time, and 150 ms of the fall
    CHECK(close_to(vu.left(sid::meter_held), log_level(32000.0 / std::sqrt(10.0), 96.0), 2));
    CHECK_EQ(run(vu, 7200U, chunks[c]), 7200U);
    CHECK(close_to(vu.left(sid::meter_held), log_level(3200.0, 96.0), 2));
    CHECK(vu.left(sid::meter_held) >= vu.left());
  }

  // a higher peak lifts it at once and its time starts again, a lower one does not
  {
    levels src;
    src.add(20000, 0, 10U).add(0, 0, 4790U).add(10000, 0, 10U).add(0, 0, 4790U).add(30000, 0, 10U).add(0, 0, 100000U);
    sid::meter vu(rate, src);
    vu.set_range(96U);
    vu.set_hold(1000U);
    CHECK_EQ(run(vu, 4800U + 10U), 4800U + 10U);
    CHECK_EQ(vu.left(sid::meter_held), static_cast<std::uint32_t>(log_level(20000.0, 96.0)));
    CHECK_EQ(run(vu, 4800U), 4800U + 0U);
    CHECK_EQ(vu.left(sid::meter_held), static_cast<std::uint32_t>(log_level(30000.0, 96.0)));
    CHECK_EQ(run(vu, 47000U), 47000U);                        // 1 s after the highest peak, not after the first
    CHECK_EQ(vu.left(sid::meter_held), static_cast<std::uint32_t>(log_level(30000.0, 96.0)));
    CHECK_EQ(run(vu, 14400U + 1200U), 14400U + 1200U);
    CHECK(close_to(vu.left(sid::meter_held), log_level(3000.0, 96.0), 2));
  }

  // it never falls below the level
  {
    levels src;
    src.add(32000, 0, 10U).add(8000, 0, 100000U);
    sid::meter vu(rate, src);
    vu.set_hold(100U);
    CHECK_EQ(run(vu, 48000U), 48000U);
    CHECK_EQ(vu.left(sid::meter_held), vu.left());
    CHECK_EQ(vu.left_db10(sid::meter_held), db10_of(8000.0));
  }

  // no time to stay: the held peak is the level
  {
    levels src;
    src.add(32000, 0, 64U).add(0, 0, 100000U);
    sid::meter vu(rate, src);
    vu.set_hold(0U);
    bool same = true;
    for (std::size_t n = 0U; n < 100U; ++n) {
      CHECK_EQ(run(vu, 100U), 100U);
      same = same && (vu.left(sid::meter_held) == vu.left());
    }
    CHECK(same);
  }
}


TEST_CASE(sid_meter_clipped)
{
  const std::uint32_t rate = 48000U;

  // a sample at full scale, of either sign and on either channel
  {
    sid::meter vu(rate);
    const std::int16_t loud[2] = { 32766, -32766 };
    vu.add(loud, 1U);
    CHECK(!vu.clipped());
    const std::int16_t left[2] = { 32767, 0 };
    vu.add(left, 1U);
    CHECK(vu.left_clipped());
    CHECK(!vu.right_clipped());
    CHECK(vu.clipped());
    const std::int16_t right[2] = { 0, -32768 };
    vu.add(right, 1U);
    CHECK(vu.left_clipped());
    CHECK(vu.right_clipped());
    vu.reset();
    CHECK(!vu.clipped());
  }

  // it is seen as long as the held peak stays
  {
    levels src;
    src.add(-32768, 0, 1U).add(1000, 1000, 100000U);
    sid::meter vu(rate, src);
    vu.set_hold(500U);
    CHECK_EQ(run(vu, 23000U), 23000U);
    CHECK(vu.clipped());
    CHECK_EQ(run(vu, 2000U), 2000U);
    CHECK(!vu.clipped());
  }
}
