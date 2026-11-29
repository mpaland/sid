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
// \brief sid tests: the effects (ext/fx.h)
//        The sources are a click (one frame of full scale, then silence) and a sine, so where the sound of an
//        effect must be is known: the source as it is without the effect, the time and the fall of the echoes
//        of the delay and of ping-pong, the pitch and the width of the chorus, the length of the reverb by its
//        size, the end of each effect after its source, and the 8 bit lines.
//
///////////////////////////////////////////////////////////////////////////////

#include <cstdlib>
#include <vector>

#include "sid/src/tone.h"
#include "sid/src/ext/fx.h"

#include "test.h"


namespace {

typedef std::vector<std::int16_t> sound;

// one frame of full scale, then silence; it ends after its frames
class click : public sid::source
{
private:
  std::size_t     frames_;      // frames left
  std::size_t     played_;

public:
  explicit click(std::size_t frames)
    : frames_(frames)
    , played_(0U)
  { }


  virtual std::size_t render(std::int16_t* stereo, std::size_t frames)
  {
    std::size_t n = 0U;
    for (; (n < frames) && (frames_ != 0U); ++n, --frames_, ++played_) {
      const std::int16_t value = (played_ == 0U) ? 32767 : 0;
      stereo[n * 2U]        = value;
      stereo[(n * 2U) + 1U] = value;
    }
    return n;
  }
};


// all frames of a source until it ends, at most 'limit'
sound render_all(sid::source& src, std::size_t limit)
{
  sound all;
  std::int16_t chunk[64U * 2U];
  while ((all.size() / 2U) < limit) {
    const std::size_t got = src.render(chunk, 64U);
    all.insert(all.end(), chunk, chunk + (got * 2U));
    if (got < 64U) {
      break;
    }
  }
  return all;
}


// the frame with the largest value of a channel within [from, to)
std::size_t peak_at(const sound& s, std::size_t channel, std::size_t from, std::size_t to)
{
  std::size_t at   = from;
  int         peak = -1;
  for (std::size_t i = from; (i < to) && (((i * 2U) + channel) < s.size()); ++i) {
    const int value = std::abs(static_cast<int>(s[(i * 2U) + channel]));
    if (value > peak) {
      peak = value;
      at   = i;
    }
  }
  return at;
}


// the largest value of a channel within [from, to)
int peak_of(const sound& s, std::size_t channel, std::size_t from, std::size_t to)
{
  return std::abs(static_cast<int>(s[(peak_at(s, channel, from, to) * 2U) + channel]));
}


// frames of a channel from which on the sound stays below a level
std::size_t length_of(const sound& s, std::size_t channel, int level)
{
  std::size_t length = 0U;
  for (std::size_t i = 0U; ((i * 2U) + channel) < s.size(); ++i) {
    if (std::abs(static_cast<int>(s[(i * 2U) + channel])) >= level) {
      length = i + 1U;
    }
  }
  return length;
}


// zero crossings upwards of a channel
std::size_t crossings(const sound& s, std::size_t channel, std::size_t from, std::size_t to)
{
  std::size_t count = 0U;
  for (std::size_t i = from + 1U; (i < to) && (((i * 2U) + channel) < s.size()); ++i) {
    if ((s[((i - 1U) * 2U) + channel] < 0) && (s[(i * 2U) + channel] >= 0)) {
      ++count;
    }
  }
  return count;
}

} // namespace


TEST_CASE(sid_fx_dry)
{
  // without the effect the source is as it is, frame by frame
  sid::tone a(22050U);
  sid::tone b(22050U);
  a.set(440U, 200U, sid::wave_sine, 200U);
  b.set(440U, 200U, sid::wave_sine, 200U);
  const sound plain = render_all(a, 100000U);

  sid::chorus<> wide(22050U, b);
  wide.set_mix(255U, 0U);
  const sound through = render_all(wide, 100000U);
  REQUIRE(through.size() >= plain.size());
  bool same = true;
  for (std::size_t i = 0U; i < plain.size(); ++i) {
    same = same && (plain[i] == through[i]);
  }
  CHECK(same);
  CHECK(through.size() < (plain.size() + (2U * 22050U)));      // and it ends after it

  sid::tone c(22050U);
  c.set(440U, 200U, sid::wave_sine, 200U);
  sid::delay<> echo(22050U, c);
  echo.set_mix(255U, 0U);
  const sound through2 = render_all(echo, 100000U);
  same = through2.size() >= plain.size();
  for (std::size_t i = 0U; same && (i < plain.size()); ++i) {
    same = (plain[i] == through2[i]);
  }
  CHECK(same);

  sid::tone d(22050U);
  d.set(440U, 200U, sid::wave_sine, 200U);
  sid::reverb<> room(22050U, d);
  room.set_mix(255U, 0U);
  const sound through3 = render_all(room, 100000U);
  same = through3.size() >= plain.size();
  for (std::size_t i = 0U; same && (i < plain.size()); ++i) {
    same = (plain[i] == through3[i]);
  }
  CHECK(same);
}


TEST_CASE(sid_fx_delay_echo)
{
  // 20 ms at 22050 Hz: the echoes after 441 and 882 frames, the second half as loud as the first
  click src(100U);
  sid::delay<> echo(22050U, src);
  echo.set_mix(0U, 255U);
  echo.set_time(20U);
  echo.set_feedback(128U);
  echo.set_damping(0U);
  CHECK_EQ(echo.time(), 441U);
  const sound s = render_all(echo, 100000U);

  CHECK(peak_of(s, 0U, 0U, 430U) < 100);                       // nothing before the echo
  const std::size_t first  = peak_at(s, 0U, 300U, 600U);
  const std::size_t second = peak_at(s, 0U, 700U, 1100U);
  CHECK((first >= 439U) && (first <= 443U));
  CHECK((second >= 880U) && (second <= 884U));
  const int one = peak_of(s, 0U, 300U, 600U);
  const int two = peak_of(s, 0U, 700U, 1100U);
  CHECK(one > 8000);
  CHECK(((two * 100) / one >= 42) && ((two * 100) / one <= 58));
  CHECK_EQ(s[first * 2U], s[(first * 2U) + 1U]);               // on both sides

  // it ends when the echoes have faded, long before the longest tail
  CHECK((s.size() / 2U) < 22050U);
  CHECK(peak_of(s, 0U, (s.size() / 2U) - 100U, s.size() / 2U) < 16);
}


TEST_CASE(sid_fx_delay_damping)
{
  // the low pass in the loop: a dark echo comes back quieter than a bright one
  click a(100U);
  click b(100U);
  sid::delay<> bright(22050U, a);
  sid::delay<> dark(22050U, b);
  bright.set_mix(0U, 255U);
  dark.set_mix(0U, 255U);
  bright.set_time(20U);
  dark.set_time(20U);
  bright.set_damping(0U);
  dark.set_damping(224U);
  const sound sb = render_all(bright, 100000U);
  const sound sd = render_all(dark, 100000U);
  CHECK_EQ(peak_of(sb, 0U, 300U, 600U), peak_of(sd, 0U, 300U, 600U));    // the first echo has not been in the loop
  CHECK(peak_of(sd, 0U, 700U, 1100U) < (peak_of(sb, 0U, 700U, 1100U) / 2));
}


TEST_CASE(sid_fx_delay_pingpong)
{
  // left after the time, right after twice the time, left after three times
  click src(100U);
  sid::delay<> echo(22050U, src);
  echo.set_mix(0U, 255U);
  echo.set_pingpong(true);
  echo.set_time(20U);
  echo.set_feedback(200U);
  const sound s = render_all(echo, 100000U);

  CHECK(peak_of(s, 1U, 300U, 600U) < 100);                     // right is silent at the first echo
  const std::size_t left  = peak_at(s, 0U, 300U, 600U);
  const std::size_t right = peak_at(s, 1U, 700U, 1100U);
  const std::size_t third = peak_at(s, 0U, 1150U, 1500U);
  CHECK((left >= 439U) && (left <= 443U));
  CHECK((right >= 880U) && (right <= 884U));
  CHECK((third >= 1320U) && (third <= 1326U));
  CHECK(peak_of(s, 0U, 700U, 1100U) < 100);                    // left is silent at the second
  CHECK(peak_of(s, 1U, 700U, 1100U) > 4000);
}


TEST_CASE(sid_fx_delay_limit)
{
  // the line holds (64 - 2) * 2 frames; with ping-pong half of that
  click src(10U);
  sid::delay<64> echo(22050U, src);
  echo.set_time(1000U);
  CHECK_EQ(echo.time(), 124U);
  echo.set_pingpong(true);
  CHECK_EQ(echo.time(), 62U);
  echo.set_pingpong(false);
  CHECK_EQ(echo.time(), 124U);
  echo.set_time(0U);
  CHECK_EQ(echo.time(), 2U);
}


TEST_CASE(sid_fx_delay_8bit)
{
  // half the RAM: the same echoes, a little rougher, and they fade to silence
  CHECK_EQ(sizeof(sid::delay<1024, std::int8_t>) + 1024U, sizeof(sid::delay<1024, std::int16_t>));
  click src(100U);
  sid::delay<1024, std::int8_t> echo(22050U, src);
  echo.set_mix(0U, 255U);
  echo.set_time(20U);
  echo.set_feedback(200U);
  echo.set_damping(0U);
  const sound s = render_all(echo, 200000U);
  const std::size_t first = peak_at(s, 0U, 300U, 600U);
  CHECK((first >= 439U) && (first <= 443U));
  const int one = peak_of(s, 0U, 300U, 600U);
  const int two = peak_of(s, 0U, 700U, 1100U);
  CHECK(one > 8000);
  CHECK(((two * 100) / one >= 70) && ((two * 100) / one <= 86));
  CHECK((s.size() / 2U) < (4U * 22050U));                     // no limit cycle: it ends before the longest tail
}


TEST_CASE(sid_fx_chorus)
{
  // the pitch stays, the two sides differ
  sid::tone note(22050U);
  note.set(441U, 1000U, sid::wave_sine, 200U);
  sid::chorus<> wide(22050U, note);
  wide.set_mix(0U, 255U);
  const sound s = render_all(wide, 100000U);
  REQUIRE((s.size() / 2U) >= 22050U);
  const std::size_t left  = crossings(s, 0U, 1000U, 21050U);
  const std::size_t right = crossings(s, 1U, 1000U, 21050U);
  CHECK((left >= 398U) && (left <= 402U));                    // 441 Hz for 20000 frames: 400 periods
  CHECK((right >= 398U) && (right <= 402U));
  long difference = 0;
  for (std::size_t i = 1000U; i < 21050U; ++i) {
    difference += std::abs(static_cast<int>(s[i * 2U]) - static_cast<int>(s[(i * 2U) + 1U]));
  }
  CHECK((difference / 20050) > 1000);                          // a mean difference of more than 3 % of full scale
  CHECK(peak_of(s, 0U, 1000U, 21050U) > 15000);                 // a delayed copy at the level of the source
}


TEST_CASE(sid_fx_chorus_limit)
{
  // a delay longer than the line is shortened; even with feedback the sound stays finite and the chorus ends
  sid::tone note(22050U);
  note.set(441U, 300U, sid::wave_square, 255U);
  sid::chorus<64, std::int8_t> flanger(22050U, note);
  flanger.set_delay(500U, 500U);
  flanger.set_feedback(127);
  flanger.set_rate(255U);
  flanger.set_mix(128U, 128U);
  const sound s = render_all(flanger, 100000U);
  CHECK((s.size() / 2U) >= ((22050U * 300U) / 1000U));
  CHECK((s.size() / 2U) < (4U * 22050U));
}


TEST_CASE(sid_fx_reverb)
{
  // a click becomes a tail: longer in a larger room, different left and right, and it ends
  click a(100U);
  click b(100U);
  sid::reverb<> small(22050U, a);
  sid::reverb<> large(22050U, b);
  small.set_mix(0U, 255U);
  large.set_mix(0U, 255U);
  small.set_size(0U);
  large.set_size(255U);
  const sound ss = render_all(small, 400000U);
  const sound sl = render_all(large, 400000U);
  const std::size_t short_tail = length_of(ss, 0U, 64);
  const std::size_t long_tail  = length_of(sl, 0U, 64);
  CHECK(short_tail > 100U);
  CHECK(long_tail > (short_tail * 3U));
  CHECK((sl.size() / 2U) < (((22050U * SID_FX_TAIL_MS) / 1000U) + 200U));

  bool differ = false;
  for (std::size_t i = 0U; i < (sl.size() / 2U); ++i) {
    differ = differ || (sl[i * 2U] != sl[(i * 2U) + 1U]);
  }
  CHECK(differ);
  CHECK(peak_of(sl, 0U, 0U, sl.size() / 2U) > 1000);
  CHECK(peak_of(sl, 0U, 0U, sl.size() / 2U) < 32767);         // the room does not clip a click
}


TEST_CASE(sid_fx_reverb_8bit)
{
  // half the RAM: still a room, and it fades to silence (no value goes round for ever)
  CHECK_EQ(sizeof(sid::reverb<512, std::int8_t>) + 512U, sizeof(sid::reverb<512, std::int16_t>));
  click src(100U);
  sid::reverb<512, std::int8_t> room(22050U, src);
  room.set_mix(0U, 255U);
  room.set_size(255U);
  const sound s = render_all(room, 400000U);
  CHECK(length_of(s, 0U, 256) > 1000U);
  CHECK((s.size() / 2U) < (((22050U * SID_FX_TAIL_MS) / 1000U)));
}


TEST_CASE(sid_fx_endless)
{
  // around a source that never ends the effect never ends; effects are chained by putting one around the other
  sid::synth synth(22050U);
  sid::chorus<> wide(22050U, synth);
  sid::delay<>  echo(22050U, wide);
  sid::reverb<> room(22050U, echo);
  std::int16_t chunk[64U * 2U];
  bool full = true;
  for (std::size_t i = 0U; i < 1000U; ++i) {
    full = full && (room.render(chunk, 64U) == 64U);
  }
  CHECK(full);
}
