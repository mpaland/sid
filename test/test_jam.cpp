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
// \brief sid tests: music made of a number (ext/jam.h)
//        A jam shows nothing but its sound, so the sound is what is measured. The seed: the same one is the
//        same samples, whatever the size of the pieces it is rendered in, another one is another tune. Every
//        tune sounds in every bar and does not clip. The parts: each one sounds, and one by one they add up to
//        the whole, sample by sample - a part that is left out changes nothing of the others. Speed and steps
//        are the length of a tune to the frame, and the notes are the same at another sample rate. The end of
//        a tune with bars, a tune without them, and play_jam().
//
///////////////////////////////////////////////////////////////////////////////

#include <vector>

#include "sid/src/ext/jam.h"

#include "test.h"
#include "memory_device.h"


namespace {

const std::uint32_t RATE = 22050U;

typedef std::vector<std::int16_t> sound;

// frames of a time
std::size_t frames_of(std::uint32_t ms, std::uint32_t rate = RATE)
{
  return static_cast<std::size_t>((static_cast<std::uint64_t>(rate) * ms) / 1000U);
}

// the next ms of a jam, or less if it ends before; rendered in pieces of 'chunk' frames
sound take(sid::jam& music, std::uint32_t ms, std::size_t chunk = 37U, std::uint32_t rate = RATE)
{
  const std::size_t frames = frames_of(ms, rate);
  sound s(frames * 2U);
  std::size_t done = 0U;
  while (done < frames) {
    const std::size_t part = ((frames - done) < chunk) ? (frames - done) : chunk;
    const std::size_t got  = music.render(&s[done * 2U], part);
    done += got;
    if (got < part) {
      break;
    }
  }
  s.resize(done * 2U);
  return s;
}

// a tune with bars to its end, 10 minutes at most
sound to_the_end(sid::jam& music)
{
  return take(music, 600000U, 512U);
}

int peak(const sound& s, std::size_t first, std::size_t last)
{
  int p = 0;
  for (std::size_t i = first * 2U; (i < (last * 2U)) && (i < s.size()); ++i) {
    const int a = (s[i] < 0) ? -s[i] : s[i];
    p = (a > p) ? a : p;
  }
  return p;
}

// rising zero crossings of the left channel in the frames first .. last - 1
std::size_t crossings(const sound& s, std::size_t first, std::size_t last)
{
  std::size_t count = 0U;
  for (std::size_t i = first + 1U; (i < last) && ((i * 2U) < s.size()); ++i) {
    if ((s[(i - 1U) * 2U] < 0) && (s[i * 2U] >= 0)) {
      ++count;
    }
  }
  return count;
}

} // namespace


TEST_CASE(sid_jam_seed)
{
  // the same seed is the same tune, sample by sample
  sid::jam one(RATE, 1234U);
  sid::jam same(RATE, 1234U);
  const sound a = take(one, 8000U);
  CHECK_EQ(a.size(), frames_of(8000U) * 2U);
  CHECK(a == take(same, 8000U));
  CHECK(peak(a, 0U, frames_of(8000U)) > 8000);

  // the size of the pieces it is rendered in does not show
  sid::jam by_frame(RATE, 1234U);
  sid::jam by_block(RATE, 1234U);
  CHECK(a == take(by_frame, 8000U, 1U));
  CHECK(a == take(by_block, 8000U, 512U));

  // every seed is a tune of its own, the ones next to each other too
  std::vector<sound> tunes;
  for (std::uint32_t seed = 0U; seed < 16U; ++seed) {
    sid::jam music(RATE, seed);
    tunes.push_back(take(music, 4000U));
    CHECK_MSG(peak(tunes.back(), 0U, frames_of(4000U)) > 8000, "it sounds");
  }
  for (std::size_t i = 0U; i < tunes.size(); ++i) {
    for (std::size_t k = i + 1U; k < tunes.size(); ++k) {
      CHECK_MSG(tunes[i] != tunes[k], "two seeds, one tune");
    }
  }

  // any number is a seed
  sid::jam last(RATE, 0xFFFFFFFFUL);
  CHECK(peak(take(last, 4000U), 0U, frames_of(4000U)) > 8000);
}


TEST_CASE(sid_jam_sound)
{
  // 8 bars of 16 steps of 125 ms are 16 s, the last chord half a bar; then the tune fades
  for (std::uint32_t seed = 0U; seed < 32U; ++seed) {
    sid::jam music(RATE, seed, 8U);
    const sound s = to_the_end(music);
    const std::size_t frames = s.size() / 2U;
    CHECK_MSG(frames >= frames_of(17000U), "its bars and its last chord");
    CHECK_MSG(frames <= frames_of(17000U + SID_JAM_TAIL_MS), "its end");

    // it does not clip, and there is no bar without sound
    CHECK_MSG(peak(s, 0U, frames) < 32767, "clipped");
    for (std::uint32_t bar = 0U; bar < 8U; ++bar) {
      CHECK_MSG(peak(s, frames_of(bar * 2000U), frames_of((bar + 1U) * 2000U)) > 4000, "a silent bar");
    }
    CHECK_MSG(peak(s, frames_of(16000U), frames_of(17000U)) > 4000, "the last chord");

    // the same on both channels
    bool mono = true;
    for (std::size_t f = 0U; f < frames; ++f) {
      mono = mono && (s[f * 2U] == s[f * 2U + 1U]);
    }
    CHECK_MSG(mono, "left and right differ");
  }
}


TEST_CASE(sid_jam_parts)
{
  static const std::uint32_t part[4] = { sid::jam_lead, sid::jam_bass, sid::jam_chords, sid::jam_drums };
  const std::size_t tune = frames_of(17000U);     // 8 bars and the last chord: what every part has, before the fading end

  for (std::uint32_t seed = 1U; seed <= 4U; ++seed) {
    sid::jam all(RATE, seed, 8U);
    const sound whole = to_the_end(all);
    REQUIRE((whole.size() / 2U) >= tune);

    // each part sounds, and is not the whole
    sound       alone[4];
    std::size_t longest = 0U;
    for (std::size_t i = 0U; i < 4U; ++i) {
      sid::jam music(RATE, seed, 8U, 125U, 16U, part[i]);
      alone[i] = to_the_end(music);
      REQUIRE((alone[i].size() / 2U) >= tune);
      CHECK_MSG(peak(alone[i], 0U, tune) > 1000, "a part without sound");
      CHECK_MSG(peak(alone[i], 0U, tune) < peak(whole, 0U, tune), "a part as loud as all of them");
      longest = (alone[i].size() > longest) ? alone[i].size() : longest;
    }

    // one by one they add up to the whole: a part that does not sound changes no note of the others
    bool sum = true;
    for (std::size_t n = 0U; n < (tune * 2U); ++n) {
      sum = sum && (whole[n] == (alone[0][n] + alone[1][n] + alone[2][n] + alone[3][n]));
    }
    CHECK_MSG(sum, "the parts are not the whole");
    CHECK_MSG(whole.size() == longest, "the whole fades as long as its longest part");

    // and so do two of them
    sid::jam two(RATE, seed, 8U, 125U, 16U, sid::jam_lead | sid::jam_bass);
    const sound duo = to_the_end(two);
    REQUIRE((duo.size() / 2U) >= tune);
    bool both = true;
    for (std::size_t n = 0U; n < (tune * 2U); ++n) {
      both = both && (duo[n] == (alone[0][n] + alone[1][n]));
    }
    CHECK_MSG(both, "lead and bass");
  }

  // no part: silence, as long as the tune
  sid::jam none(RATE, 1U, 8U, 125U, 16U, 0U);
  const sound nothing = to_the_end(none);
  CHECK_EQ(nothing.size() / 2U, tune);
  CHECK_EQ(peak(nothing, 0U, tune), 0);
}


TEST_CASE(sid_jam_speed)
{
  // without a part nothing fades: the frames are the bars and the last chord of half a bar, to the frame
  typedef struct tag_entry {
    std::uint32_t   rate;
    std::uint32_t   bars;
    std::uint32_t   step_ms;
    std::uint32_t   steps;
    std::uint32_t   ms;         // duration of the tune
  } entry;
  static const entry all[] = {
    { 22050U, 2U,   125U,   16U,  5000U },    // (2 * 16 + 8) * 125
    { 22050U, 2U,   250U,   16U, 10000U },    // half the speed
    { 22050U, 2U,   125U,   12U,  3750U },    // 3/4: (2 * 12 + 6) * 125
    { 22050U, 3U,    90U,   14U,  4410U },    // (3 * 14 + 7) * 90
    { 44100U, 2U,   125U,   16U,  5000U },    // another sample rate, the same time
    { 11025U, 1U,   133U,   16U,  3192U },    // steps of 1466.325 frames
    { 22050U, 1U,     0U,    0U,   120U },    // the limits: 20 ms and 4 steps at least
    { 22050U, 1U, 60000U, 1000U, 96000U }     // 2000 ms and 32 steps at most
  };
  for (std::size_t i = 0U; i < (sizeof(all) / sizeof(all[0])); ++i) {
    sid::jam music(all[i].rate, 5U, all[i].bars, all[i].step_ms, all[i].steps, 0U);
    const sound s = take(music, 600000U, 512U, all[i].rate);
    CHECK_EQ(s.size() / 2U, frames_of(all[i].ms, all[i].rate));
  }

  // with sound it is as long, and its fading end
  sid::jam slow(RATE, 5U, 2U, 250U);
  const std::size_t frames = to_the_end(slow).size() / 2U;
  CHECK(frames > frames_of(10000U));
  CHECK(frames <= frames_of(10000U + SID_JAM_TAIL_MS));

  // the notes are the same at another sample rate: the pitch of the lead in every step of four bars
  for (std::uint32_t seed = 1U; seed <= 3U; ++seed) {
    sid::jam low(22050U, seed, 0U, 125U, 16U, sid::jam_lead);
    sid::jam high(44100U, seed, 0U, 125U, 16U, sid::jam_lead);
    const sound a = take(low, 8000U, 37U, 22050U);
    const sound b = take(high, 8000U, 37U, 44100U);
    bool same = true;
    std::size_t notes = 0U;
    for (std::uint32_t step = 0U; step < 64U; ++step) {
      const std::size_t ca = crossings(a, frames_of(step * 125U, 22050U), frames_of((step + 1U) * 125U, 22050U));
      const std::size_t cb = crossings(b, frames_of(step * 125U, 44100U), frames_of((step + 1U) * 125U, 44100U));
      same   = same && ((ca + 3U) >= cb) && ((cb + 3U) >= ca);
      notes += (ca > 10U) ? 1U : 0U;
    }
    CHECK_MSG(same, "the pitch of a step");
    CHECK_MSG(notes > 32U, "steps with a note of the lead");
  }

  // and at another speed: a step of 250 ms has the pitch of the step of 125 ms
  {
    sid::jam fast(RATE, 2U, 0U, 125U, 16U, sid::jam_lead);
    sid::jam half(RATE, 2U, 0U, 250U, 16U, sid::jam_lead);
    const sound a = take(fast, 4000U);
    const sound b = take(half, 8000U);
    bool same = true;
    for (std::uint32_t step = 0U; step < 32U; ++step) {
      // the first 100 ms of a step, in which a note of both sounds alike
      const std::size_t ca = crossings(a, frames_of(step * 125U), frames_of((step * 125U) + 100U));
      const std::size_t cb = crossings(b, frames_of(step * 250U), frames_of((step * 250U) + 100U));
      same = same && ((ca + 3U) >= cb) && ((cb + 3U) >= ca);
    }
    CHECK_MSG(same, "the pitch of a step");
  }
}


TEST_CASE(sid_jam_bars)
{
  // a tune of four bars ends: 8 s, its last chord, its fading end - and then nothing more
  sid::jam four(RATE, 77U, 4U);
  const sound s = to_the_end(four);
  const std::size_t frames = s.size() / 2U;
  CHECK(frames >= frames_of(9000U));
  CHECK(frames <= frames_of(9000U + SID_JAM_TAIL_MS));
  CHECK(peak(s, frames_of(8000U), frames_of(9000U)) > 4000);
  CHECK_MSG(peak(s, frames - frames_of(10U), frames) < 200, "it has faded");
  std::int16_t buffer[8] = { 77, 77, 77, 77, 77, 77, 77, 77 };
  CHECK_EQ(four.render(buffer, 4U), 0U);
  CHECK_EQ(four.render(buffer, 4U), 0U);
  CHECK_EQ(buffer[0], 77);

  // nothing is rendered for no frames
  sid::jam idle(RATE, 77U, 4U);
  CHECK_EQ(idle.render(buffer, 0U), 0U);
  CHECK_EQ(buffer[0], 77);

  // it is the start of the tune without an end
  sid::jam endless(RATE, 77U);
  const sound start = take(endless, 8000U);
  bool same = (start.size() == (frames_of(8000U) * 2U));
  for (std::size_t n = 0U; same && (n < start.size()); ++n) {
    same = (start[n] == s[n]);
  }
  CHECK_MSG(same, "the bars of a tune do not change its notes");

  // which still plays after two minutes, and something else than at its start
  sound later;
  for (std::uint32_t i = 0U; i < 14U; ++i) {
    later = take(endless, 8000U, 512U);
    CHECK_EQ(later.size(), frames_of(8000U) * 2U);
    CHECK_MSG(peak(later, 0U, frames_of(8000U)) > 8000, "silence");
    CHECK_MSG(peak(later, 0U, frames_of(8000U)) < 32767, "clipped");
  }
  CHECK(later != start);
}


TEST_CASE(sid_jam_play)
{
  memory_device dev;
  sid::output out(dev);
  CHECK(!sid::play_jam(out, 7U, 2U));                 // the output is not open
  REQUIRE(out.open(RATE));

  // two bars: what a jam of that seed renders
  CHECK(sid::play_jam(out, 7U, 2U));
  sid::jam music(RATE, 7U, 2U);
  const sound two = to_the_end(music);
  CHECK(dev.frames() >= frames_of(5000U));
  CHECK(dev.samples() == two);

  // speed, steps and parts: one bar of 12 steps of 100 ms and the last chord of 6 steps, of no part
  const std::size_t before = dev.frames();
  CHECK(sid::play_jam(out, 7U, 1U, 100U, 12U, 0U));
  CHECK_EQ(dev.frames() - before, frames_of(1800U));
  CHECK_EQ(peak(dev.samples(), before, dev.frames()), 0);
  out.close();

  // 16 bars when nothing is said
  memory_device long_one;
  sid::output long_out(long_one);
  REQUIRE(long_out.open(RATE));
  CHECK(sid::play_jam(long_out, 7U));
  CHECK(long_one.frames() >= frames_of(33000U));
  CHECK(long_one.frames() <= frames_of(33000U + SID_JAM_TAIL_MS));
  long_out.close();

  dev.fail_write(true);
  REQUIRE(out.open(RATE));
  CHECK(!sid::play_jam(out, 7U, 2U));                 // the device does not take the frames
  out.close();
}
