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
// \brief sid tests: the spectrum (ext/spectrum.h)
//        Sines of a known frequency and level, so every line is known: the level of a line and of its
//        neighbours (the window), the bands and their edges against the floating point maths of the PC, blocks
//        of other sizes, a block that is a ring, the levels of 0 .. 255. Then the meter: the frames pass
//        through as they are, the band of a tone, frames given by add() and the end of the source.
//
///////////////////////////////////////////////////////////////////////////////

#include <cmath>
#include <vector>

#include "sid/src/tone.h"
#include "sid/src/ext/spectrum.h"

#include "test.h"


namespace {

const double        pi   = 3.14159265358979323846;
const std::uint32_t hz_rate = 22050U;

std::int16_t      sound[4096];
sid::spectrum<>   fft;

// a sine in 'sound': 'turns' periods in 'size' samples
void make_line(double amplitude, double turns, std::size_t size)
{
  for (std::size_t i = 0U; i < size; ++i) {
    sound[i] = static_cast<std::int16_t>(std::floor((amplitude * std::sin((2.0 * pi * turns * static_cast<double>(i)) / static_cast<double>(size))) + 0.5));
  }
}

// a sine in 'sound' by its frequency
void make_tone(double amplitude, double hz, std::size_t size)
{
  make_line(amplitude, (hz * static_cast<double>(size)) / hz_rate, size);
}

bool near(double value, double expected, double tolerance)
{
  return std::fabs(value - expected) <= tolerance;
}

// what 0 .. 255 is to read for tenths of dBFS, in floating point
std::uint32_t level_of(std::int32_t db10, double range)
{
  const double down = std::floor(((255.0 * -db10) / (range * 10.0)) + 0.5);
  return (down >= 255.0) ? 0U : (255U - static_cast<std::uint32_t>(down));
}

// a sine of one frequency for ever, or for a number of frames
class whistle : public sid::source
{
private:
  double        hz_;
  double        amplitude_;
  std::size_t   frames_;
  std::size_t   at_;

public:
  whistle(double hz, double amplitude, std::size_t frames)
    : hz_(hz)
    , amplitude_(amplitude)
    , frames_(frames)
    , at_(0U)
  { }

  virtual std::size_t render(std::int16_t* stereo, std::size_t frames)
  {
    std::size_t n = 0U;
    for (; (n < frames) && (at_ < frames_); ++n, ++at_) {
      const std::int16_t v = static_cast<std::int16_t>(std::floor((amplitude_ * std::sin((2.0 * pi * hz_ * static_cast<double>(at_)) / hz_rate)) + 0.5));
      stereo[n * 2U]        = v;
      stereo[(n * 2U) + 1U] = v;
    }
    return n;
  }
};

// play frames of a source in chunks; returns the frames it gave
std::size_t play(sid::source& src, std::size_t frames, std::size_t chunk = SID_CHUNK_FRAMES)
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

// the band of 'count' with the highest level
template <typename Meter>
std::size_t loudest(const Meter& m, std::size_t count)
{
  std::size_t best = 0U;
  for (std::size_t i = 1U; i < count; ++i) {
    best = (m.band_db10(i, count) > m.band_db10(best, count)) ? i : best;
  }
  return best;
}

} // namespace


TEST_CASE(sid_spectrum_line)
{
  CHECK_EQ(sid::spectrum<>::stages, 10U);
  CHECK_EQ(sid::spectrum<>::size, 1024U);
  CHECK_EQ(sid::spectrum<>::lines, 512U);

  // nothing transformed yet: all lines are the lowest level
  CHECK_EQ(fft.line_db10(1U), sid::meter_floor);
  CHECK_EQ(fft.line(1U), 0U);

  // a sine on line 100: 0 dBFS there, the window reaches its neighbours only
  make_line(32767.0, 100.0, 1024U);
  fft.run(sound);
  CHECK(near(fft.line_db10(100U), 0.0, 1.0));
  CHECK(near(fft.line_db10(99U), -60.0, 2.0));
  CHECK(near(fft.line_db10(101U), -60.0, 2.0));
  for (std::size_t i = 1U; i < sid::spectrum<>::lines; ++i) {
    if ((i < 98U) || (i > 102U)) {
      CHECK(fft.line_db10(i) < -700);
    }
  }

  // a softer one, 40 dB down
  make_line(327.67, 37.0, 1024U);
  fft.run(sound);
  CHECK(near(fft.line_db10(37U), -400.0, 2.0));

  // full scale everywhere does not overflow
  for (std::size_t i = 0U; i < 1024U; ++i) {
    sound[i] = ((i & 1U) != 0U) ? -32768 : 32767;
  }
  fft.run(sound);
  CHECK(fft.line_db10(1U) < -700);
  for (std::size_t i = 0U; i < 1024U; ++i) {
    sound[i] = -32768;
  }
  fft.run(sound);
  CHECK(fft.line_db10(100U) < -700);

  // reset: the lowest level again
  make_line(32767.0, 100.0, 1024U);
  fft.run(sound);
  fft.reset();
  CHECK_EQ(fft.line_db10(100U), sid::meter_floor);
}


TEST_CASE(sid_spectrum_bands)
{
  // the edges share the octaves evenly
  const std::size_t bands = 40U;
  CHECK(near(sid::spectrum<>::edge(0U, bands, 50U, 10000U), 50.0, 1.0));
  CHECK(near(sid::spectrum<>::edge(bands, bands, 50U, 10000U), 10000.0, 60.0));
  for (std::size_t i = 0U; i < bands; ++i) {
    const double want = 50.0 * std::pow(200.0, static_cast<double>(i) / static_cast<double>(bands));
    CHECK(near(static_cast<double>(sid::spectrum<>::edge(i, bands, 50U, 10000U)) / want, 1.0, 0.02));
  }
  CHECK_EQ(sid::spectrum<8>::edge(3U, 7U, 100U, 5000U), sid::spectrum<>::edge(3U, 7U, 100U, 5000U));
  CHECK_EQ(sid::spectrum<>::edge(1U, 0U, 100U, 5000U), sid::spectrum<>::edge(1U, 1U, 100U, 5000U));      // no bands: no crash

  // a tone shows up in its band, the far bands stay low
  make_tone(16384.0, 1000.0, 1024U);
  fft.run(sound);
  std::size_t  best = 0U;
  std::int32_t top  = sid::meter_floor;
  for (std::size_t i = 0U; i < bands; ++i) {
    const std::int32_t db = fft.band_db10(sid::spectrum<>::edge(i, bands, 50U, 10000U), sid::spectrum<>::edge(i + 1U, bands, 50U, 10000U), hz_rate);
    if (db > top) {
      top  = db;
      best = i;
    }
  }
  CHECK((sid::spectrum<>::edge(best, bands, 50U, 10000U) <= 1030U) && (sid::spectrum<>::edge(best + 1U, bands, 50U, 10000U) >= 970U));
  CHECK((top <= -55) && (top >= -80));              // half of full scale, up to 1.5 dB less between two lines
  CHECK(fft.band_db10(50U, 60U, hz_rate) < -600);

  // a band is its strongest line; one that is narrower than a line takes the nearest, one beyond the lines the last
  make_line(32767.0, 100.0, 1024U);
  fft.run(sound);
  const std::uint32_t hz = (100U * hz_rate) / 1024U;         // 2153 Hz
  CHECK_EQ(fft.band_db10(hz - 200U, hz + 200U, hz_rate), fft.line_db10(100U));
  CHECK_EQ(fft.band_db10(hz, hz + 1U, hz_rate), fft.line_db10(100U));
  CHECK_EQ(fft.band_db10(1U, 2U, hz_rate), fft.line_db10(1U));
  CHECK_EQ(fft.band_db10(20000U, 30000U, hz_rate), fft.line_db10(511U));
}


TEST_CASE(sid_spectrum_sizes)
{
  // a block of 256 samples reads the same levels
  static sid::spectrum<8> small;
  CHECK_EQ(sid::spectrum<8>::stages, 8U);
  CHECK_EQ(sid::spectrum<8>::size, 256U);
  CHECK_EQ(sid::spectrum<8>::lines, 128U);
  make_line(32767.0, 25.0, 256U);
  small.run(sound);
  CHECK(near(small.line_db10(25U), 0.0, 1.0));
  CHECK(near(small.line_db10(24U), -60.0, 2.0));
  CHECK(near(small.line_db10(26U), -60.0, 2.0));
  for (std::size_t i = 1U; i < 128U; ++i) {
    if ((i < 23U) || (i > 27U)) {
      CHECK(small.line_db10(i) < -700);
    }
  }
  make_line(327.67, 9.0, 256U);
  small.run(sound);
  CHECK(near(small.line_db10(9U), -400.0, 2.0));

  // its lines are four times as wide: the same tone is on a quarter of the line
  make_tone(16384.0, 2153.3203125, 256U);          // line 100 of 1024, line 25 of 256
  small.run(sound);
  CHECK(near(small.line_db10(25U), -60.0, 1.0));
  CHECK(near(small.band_db10(2000U, 2300U, hz_rate), -60.0, 1.0));

  // the smallest and the largest block
  static sid::spectrum<4>  tiny;
  static sid::spectrum<12> large;
  CHECK_EQ(sid::spectrum<4>::size, 16U);
  CHECK_EQ(sid::spectrum<12>::size, 4096U);
  make_line(32767.0, 3.0, 16U);
  tiny.run(sound);
  CHECK(near(tiny.line_db10(3U), 0.0, 1.0));
  CHECK(tiny.line_db10(6U) < -700);
  make_line(32767.0, 1000.0, 4096U);
  large.run(sound);
  CHECK(near(large.line_db10(1000U), 0.0, 1.0));
  CHECK(near(large.line_db10(1001U), -60.0, 2.0));
  for (std::size_t i = 1U; i < 2048U; ++i) {
    if ((i < 998U) || (i > 1002U)) {
      CHECK(large.line_db10(i) < -700);
    }
  }
  for (std::size_t i = 0U; i < 4096U; ++i) {
    sound[i] = ((i & 1U) != 0U) ? -32768 : 32767;
  }
  large.run(sound);
  CHECK(large.line_db10(1U) < -700);
}


TEST_CASE(sid_spectrum_ring)
{
  // a block that is a ring: the same spectrum, wherever its oldest sample is
  static sid::spectrum<8> straight;
  static sid::spectrum<8> ring;
  make_tone(20000.0, 3000.0, 256U);
  for (std::size_t i = 0U; i < 256U; ++i) {
    sound[i] = static_cast<std::int16_t>(sound[i] + static_cast<std::int16_t>((i * 37U) % 500U));     // and something that is no tone
  }
  straight.run(sound);
  static const std::size_t firsts[] = { 0U, 1U, 100U, 255U };
  for (std::size_t f = 0U; f < (sizeof(firsts) / sizeof(firsts[0])); ++f) {
    std::int16_t turned[256];
    for (std::size_t i = 0U; i < 256U; ++i) {
      turned[(firsts[f] + i) % 256U] = sound[i];
    }
    ring.run(turned, firsts[f]);
    bool same = true;
    for (std::size_t i = 1U; i < 128U; ++i) {
      same = same && (ring.line_db10(i) == straight.line_db10(i));
    }
    CHECK(same);
  }
}


TEST_CASE(sid_spectrum_levels)
{
  // 255 is full scale, 0 is the range below it: 48 dB
  make_line(32767.0, 100.0, 1024U);
  fft.set_range(48U);
  fft.run(sound);
  CHECK_EQ(fft.line(100U), 255U);
  CHECK_EQ(fft.line(99U), 223U);                  // -6.0 dB
  CHECK_EQ(fft.line(300U), 0U);
  CHECK_EQ(fft.band(2000U, 2300U, hz_rate), 255U);
  CHECK_EQ(fft.band(5000U, 6000U, hz_rate), 0U);
  make_line(2068.0, 100.0, 1024U);                // -24 dB
  fft.run(sound);
  CHECK(near(fft.line(100U), 127.5, 1.0));

  // every line against floating point, in other ranges too; the range is limited to 1 .. 96 dB
  make_line(20000.0, 60.3, 1024U);
  for (std::size_t i = 0U; i < 1024U; ++i) {
    sound[i] = static_cast<std::int16_t>(sound[i] + static_cast<std::int16_t>((i * 7919U) % 3000U));
  }
  fft.run(sound);
  static const std::uint32_t ranges[] = { 1U, 6U, 24U, 48U, 60U, 96U };
  for (std::size_t r = 0U; r < (sizeof(ranges) / sizeof(ranges[0])); ++r) {
    fft.set_range(ranges[r]);
    std::size_t wrong = 0U;
    for (std::size_t i = 1U; i < 512U; ++i) {
      wrong += (fft.line(i) == level_of(fft.line_db10(i), ranges[r])) ? 0U : 1U;
    }
    CHECK_EQ(wrong, 0U);
  }
  fft.set_range(1000U);
  CHECK_EQ(fft.line(60U), level_of(fft.line_db10(60U), 96.0));
  fft.set_range(0U);
  CHECK_EQ(fft.line(60U), level_of(fft.line_db10(60U), 1.0));
  fft.set_range(48U);
}


TEST_CASE(sid_spectrum_meter_through)
{
  // the frames of a tone through the meter are the frames of the tone, in chunks of any size
  static const std::size_t chunks[] = { 1U, 37U, 64U, 100U, 1000U };
  for (std::size_t c = 0U; c < (sizeof(chunks) / sizeof(chunks[0])); ++c) {
    sid::tone plain(hz_rate);
    sid::tone inside(hz_rate);
    plain.set(440U, 50U);
    inside.set(440U, 50U);
    sid::spectrum_meter<8> bars(hz_rate, inside);

    std::vector<std::int16_t> a(chunks[c] * 2U);
    std::vector<std::int16_t> b(chunks[c] * 2U);
    std::size_t frames = 0U;
    bool same = true;
    for (;;) {
      const std::size_t na = plain.render(&a[0], chunks[c]);
      const std::size_t nb = bars.render(&b[0], chunks[c]);
      same = same && (na == nb);
      for (std::size_t i = 0U; same && (i < (na * 2U)); ++i) {
        same = (a[i] == b[i]);
      }
      frames += nb;
      if ((na < chunks[c]) || (nb < chunks[c])) {
        break;
      }
    }
    CHECK(same);
    CHECK_EQ(frames, 1102U);          // 50 ms
  }

  // nothing asked, nothing changed
  whistle src(1000.0, 16384.0, 10000U);
  sid::spectrum_meter<8> bars(hz_rate, src);
  std::int16_t frame[2] = { 0, 0 };
  CHECK_EQ(bars.render(frame, 0U), 0U);
  CHECK_EQ(play(bars, 1000U), 1000U);
  CHECK_EQ(bars.render(frame, 0U), 0U);
  bars.update();
  CHECK(bars.band_db10(loudest(bars, 8U), 8U) > -100);      // no frame asked is not the end
}


TEST_CASE(sid_spectrum_meter_bands)
{
  CHECK_EQ(sid::spectrum_meter<>::size, 1024U);
  CHECK_EQ(sid::spectrum_meter<8>::size, 256U);

  // a tone is in its band of 16 between 60 Hz and 12 kHz, once the meter is updated
  whistle tone(1000.0, 16384.0, 100000U);
  sid::spectrum_meter<> bars(hz_rate, tone);
  CHECK_EQ(bars.band_db10(0U, 16U), sid::meter_floor);
  CHECK_EQ(bars.band(0U, 16U), 0U);
  CHECK_EQ(play(bars, 2048U), 2048U);
  CHECK_EQ(bars.band_db10(8U, 16U), sid::meter_floor);
  bars.update();
  const std::size_t best = loudest(bars, 16U);
  CHECK((sid::spectrum<>::edge(best, 16U, 60U, 12000U) <= 1000U) && (sid::spectrum<>::edge(best + 1U, 16U, 60U, 12000U) >= 1000U));
  CHECK((bars.band_db10(best, 16U) <= -55) && (bars.band_db10(best, 16U) >= -80));
  CHECK(bars.band_db10(0U, 16U) < -600);
  CHECK(bars.band_db10(15U, 16U) < -600);
  CHECK_EQ(bars.band_db10(best, 16U), bars.analysis().band_db10(sid::spectrum<>::edge(best, 16U, 60U, 12000U), sid::spectrum<>::edge(best + 1U, 16U, 60U, 12000U), hz_rate));
  CHECK(bars.analysis().line_db10(46U) > -100);            // 1000 Hz is between line 46 and 47

  // 0 .. 255 on the range
  CHECK_EQ(bars.band(best, 16U), level_of(bars.band_db10(best, 16U), 48.0));
  CHECK_EQ(bars.band(0U, 16U), 0U);
  bars.set_range(96U);
  CHECK_EQ(bars.band(best, 16U), level_of(bars.band_db10(best, 16U), 96.0));
  CHECK(bars.band(best, 16U) > level_of(bars.band_db10(best, 16U), 48.0));

  // another span: four bands of an octave each from 250 Hz
  bars.set_span(250U, 4000U);
  CHECK_EQ(loudest(bars, 4U), 2U);                          // 1000 .. 2000 Hz: the line of the tone is above 1000 Hz
  whistle low(700.0, 16384.0, 100000U);
  sid::spectrum_meter<> other(hz_rate, low);
  other.set_span(250U, 4000U);
  CHECK_EQ(play(other, 1024U), 1024U);
  other.update();
  CHECK_EQ(loudest(other, 4U), 1U);
  CHECK_EQ(other.band_db10(0U, 0U), other.band_db10(0U, 1U));       // no bands: no crash
  other.set_span(0U, 0U);                                   // no span: no crash either
  (void)other.band(0U, 4U);

  // the last samples count: the tone before is forgotten after a block
  whistle high(3000.0, 16384.0, 100000U);
  sid::spectrum_meter<> change(hz_rate, high);
  CHECK_EQ(play(change, 3000U), 3000U);
  change.update();
  const std::size_t was = loudest(change, 16U);
  std::vector<std::int16_t> stereo(1024U * 2U);
  whistle next(500.0, 16384.0, 100000U);
  CHECK_EQ(next.render(&stereo[0], 1024U), 1024U);
  change.add(&stereo[0], 1024U);
  change.update();
  const std::size_t is = loudest(change, 16U);
  CHECK(is < was);
  CHECK((sid::spectrum<>::edge(is, 16U, 60U, 12000U) <= 500U) && (sid::spectrum<>::edge(is + 1U, 16U, 60U, 12000U) >= 500U));
  CHECK(change.band_db10(was, 16U) < -600);

  // the channels are mixed: one of them alone is 6 dB less
  const std::int32_t both = change.band_db10(is, 16U);
  for (std::size_t i = 0U; i < 1024U; ++i) {
    stereo[(i * 2U) + 1U] = 0;
  }
  change.add(&stereo[0], 1024U);
  change.update();
  CHECK(near(change.band_db10(is, 16U), both - 60.0, 1.0));
}


TEST_CASE(sid_spectrum_meter_add)
{
  // a meter that is given the frames reads what a meter around the source reads
  whistle one(3000.0, 10000.0, 100000U);
  whistle two(3000.0, 10000.0, 100000U);
  sid::spectrum_meter<> around(hz_rate, one);
  sid::spectrum_meter<> fed(hz_rate);
  std::int16_t a[200U * 2U];
  std::int16_t b[200U * 2U];
  for (std::size_t round = 0U; round < 17U; ++round) {
    CHECK_EQ(around.render(a, 200U), 200U);
    CHECK_EQ(two.render(b, 200U), 200U);
    fed.add(b, 200U);
  }
  around.update();
  fed.update();
  bool same = true;
  for (std::size_t i = 0U; i < 24U; ++i) {
    same = same && (around.band_db10(i, 24U) == fed.band_db10(i, 24U)) && (around.band(i, 24U) == fed.band(i, 24U));
  }
  for (std::size_t i = 1U; i < 512U; ++i) {
    same = same && (around.analysis().line_db10(i) == fed.analysis().line_db10(i));
  }
  CHECK(same);
  const std::size_t best = loudest(fed, 24U);
  CHECK(fed.band_db10(best, 24U) > -150);

  // it plays nothing: no frames, and its sound stays
  CHECK_EQ(fed.render(a, 200U), 0U);
  fed.add(b, 0U);
  fed.update();
  CHECK_EQ(fed.band_db10(best, 24U), around.band_db10(best, 24U));

  // reset: all levels are the lowest, at once and after the next update
  fed.reset();
  CHECK_EQ(fed.band_db10(best, 24U), sid::meter_floor);
  fed.update();
  CHECK_EQ(fed.band_db10(best, 24U), sid::meter_floor);
  CHECK_EQ(fed.band(best, 24U), 0U);

  // the end of the source: no sound is left to show
  whistle brief(3000.0, 10000.0, 3000U);
  sid::spectrum_meter<> ended(hz_rate, brief);
  CHECK_EQ(play(ended, 2900U, 100U), 2900U);
  ended.update();
  CHECK(ended.band_db10(best, 24U) > -150);
  CHECK_EQ(play(ended, 1000U, 100U), 100U);
  CHECK_EQ(ended.band_db10(best, 24U), sid::meter_floor);
  ended.update();
  CHECK_EQ(ended.band_db10(best, 24U), sid::meter_floor);
}
