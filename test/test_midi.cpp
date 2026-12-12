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
// \brief sid tests: the MIDI player (ext/midi.h)
//        The MIDI files are made here, in memory, event by event. The sounds are squares that are held at
//        their level, so a note is measured: where it starts and ends, its pitch by the zero crossings, its
//        loudness by the peak. Notes of the same key on several channels are the same wave, so their peaks add
//        up - that shows which voices sound. Checked: what parse() takes and refuses, the time of the events by
//        ticks and tempo and the length of a song to the frame, notes, programs, velocity and the controllers,
//        the pitch bend, the voices and which one a new note takes, the drums, the tracks of format 1, files
//        that are cut off, broken or random bytes, the sounds of midi::general, loops and play_midi().
//
///////////////////////////////////////////////////////////////////////////////

#include <cmath>
#include <vector>

#include "sid/src/ext/midi.h"

#include "test.h"
#include "memory_device.h"


namespace {

const std::uint32_t RATE = 22050U;

// frames of a quarter note at the tempo a file starts with (120 per minute): 480 ticks in the files made here
const std::size_t QUARTER = RATE / 2U;

typedef std::vector<std::int16_t> sound;
typedef std::vector<std::uint8_t> bytes_type;

// a MIDI file, made event by event. An event is written behind the time since the event before it [ticks]
class midi_file
{
public:
  explicit midi_file(std::uint32_t format = 0U, std::uint32_t division = 480U)
    : format_(format)
    , division_(division)
    , tracks_(1U)
  { }

  // the events that follow go into a new track
  midi_file& track()
  {
    tracks_.push_back(bytes_type());
    return *this;
  }

  // any bytes
  midi_file& raw(std::uint32_t delta, const bytes_type& data)
  {
    bytes_type& t = tracks_.back();
    number(t, delta);
    t.insert(t.end(), data.begin(), data.end());
    return *this;
  }

  // any bytes, as they are: no time in front of them
  midi_file& append(const bytes_type& data)
  {
    bytes_type& t = tracks_.back();
    t.insert(t.end(), data.begin(), data.end());
    return *this;
  }

  midi_file& on(std::uint32_t delta, std::uint32_t channel, std::uint32_t note, std::uint32_t velocity = 127U)
  { return event(delta, 0x90U | channel, note, velocity); }

  midi_file& off(std::uint32_t delta, std::uint32_t channel, std::uint32_t note)
  { return event(delta, 0x80U | channel, note, 64U); }

  midi_file& control(std::uint32_t delta, std::uint32_t channel, std::uint32_t controller, std::uint32_t value)
  { return event(delta, 0xB0U | channel, controller, value); }

  // \param value -8192 .. 8191
  midi_file& bend(std::uint32_t delta, std::uint32_t channel, std::int32_t value)
  {
    const std::uint32_t wheel = static_cast<std::uint32_t>(value + 8192);
    return event(delta, 0xE0U | channel, wheel & 0x7FU, wheel >> 7U);
  }

  midi_file& program(std::uint32_t delta, std::uint32_t channel, std::uint32_t instrument)
  {
    bytes_type data;
    data.push_back(static_cast<std::uint8_t>(0xC0U | channel));
    data.push_back(static_cast<std::uint8_t>(instrument));
    return raw(delta, data);
  }

  // \param us Duration of a quarter note
  midi_file& tempo(std::uint32_t delta, std::uint32_t us)
  {
    bytes_type data;
    data.push_back(0xFFU);
    data.push_back(0x51U);
    data.push_back(0x03U);
    data.push_back(static_cast<std::uint8_t>(us >> 16U));
    data.push_back(static_cast<std::uint8_t>(us >> 8U));
    data.push_back(static_cast<std::uint8_t>(us));
    return raw(delta, data);
  }

  // the end of the track
  midi_file& end(std::uint32_t delta)
  {
    bytes_type data;
    data.push_back(0xFFU);
    data.push_back(0x2FU);
    data.push_back(0x00U);
    return raw(delta, data);
  }

  // the file: the header and the tracks as they are
  bytes_type bytes() const
  {
    bytes_type all;
    text(all, "MThd");
    be32(all, 6U);
    be16(all, format_);
    be16(all, static_cast<std::uint32_t>(tracks_.size()));
    be16(all, division_);
    for (std::size_t i = 0U; i < tracks_.size(); ++i) {
      text(all, "MTrk");
      be32(all, static_cast<std::uint32_t>(tracks_[i].size()));
      all.insert(all.end(), tracks_[i].begin(), tracks_[i].end());
    }
    return all;
  }

private:
  midi_file& event(std::uint32_t delta, std::uint32_t status, std::uint32_t first, std::uint32_t second)
  {
    bytes_type data;
    data.push_back(static_cast<std::uint8_t>(status));
    data.push_back(static_cast<std::uint8_t>(first));
    data.push_back(static_cast<std::uint8_t>(second));
    return raw(delta, data);
  }

  // a number of variable length
  // Its bytes are appended with one insert: a push_back behind a track that is just full makes GCC 15 (C++20, -O3)
  // warn of a write beyond the buffer (-Wstringop-overflow), which the reallocation of the vector rules out.
  static void number(bytes_type& to, std::uint32_t value)
  {
    std::uint8_t data[4];
    std::size_t  count = 0U;
    for (int shift = 21; shift > 0; shift -= 7) {
      if ((value >> shift) != 0U) {
        data[count++] = static_cast<std::uint8_t>(0x80U | ((value >> shift) & 0x7FU));
      }
    }
    data[count++] = static_cast<std::uint8_t>(value & 0x7FU);
    to.insert(to.end(), data, data + count);
  }

  static void text(bytes_type& to, const char* id)
  {
    for (std::size_t i = 0U; i < 4U; ++i) {
      to.push_back(static_cast<std::uint8_t>(id[i]));
    }
  }

  static void be16(bytes_type& to, std::uint32_t value)
  {
    to.push_back(static_cast<std::uint8_t>(value >> 8U));
    to.push_back(static_cast<std::uint8_t>(value));
  }

  static void be32(bytes_type& to, std::uint32_t value)
  {
    be16(to, value >> 16U);
    be16(to, value & 0xFFFFU);
  }

  std::uint32_t               format_;
  std::uint32_t               division_;
  std::vector<bytes_type>     tracks_;
};

// some bytes, for midi_file::raw()
bytes_type bytes(int a, int b = -1, int c = -1, int d = -1, int e = -1, int f = -1, int g = -1, int h = -1)
{
  const int all[8] = { a, b, c, d, e, f, g, h };
  bytes_type result;
  for (std::size_t i = 0U; (i < 8U) && (all[i] >= 0); ++i) {
    result.push_back(static_cast<std::uint8_t>(all[i]));
  }
  return result;
}

// a square that is held at its level, and ends 10 ms after its note
sid::patch square(std::uint32_t level)
{
  sid::patch p = { };
  p.wave    = sid::osc_pulse;
  p.level   = static_cast<std::uint8_t>(level);
  p.sustain = 255U;
  p.release = 10U;
  p.pulse   = 128U;
  return p;
}

// the sounds of the tests: every program is a square of level 200, and so is the drum of key 36 (it plays a4).
// The key 37 of the drum channel has no drum
const sid::patch      one_square[1] = { square(200U) };
const sid::midi::drum two_drums[2]  = { { 0U, 69U }, { sid::midi::no_drum, 0U } };
const sid::midi::bank squares       = { one_square, 1U, one_square, two_drums, 36U, 2U };

// all frames of a source that ends, 60 s at most; the left channel, and both carry the same
sound all_of(sid::source& src, std::size_t limit = 60U * RATE)
{
  sound all;
  bool  same = true;
  std::vector<std::int16_t> part(2U * 61U);
  while (all.size() < limit) {
    const std::size_t n = src.render(&part[0], 61U);
    for (std::size_t i = 0U; i < n; ++i) {
      all.push_back(part[i * 2U]);
      same = same && (part[i * 2U] == part[(i * 2U) + 1U]);
    }
    if (n < 61U) {
      break;
    }
  }
  CHECK_MSG(same, "left and right differ");
  return all;
}

// the sound of a file, played once; empty if parse() refuses the file
sound play(const bytes_type& file, const sid::midi::bank& sounds = squares, std::uint32_t loops = 1U, std::uint32_t rate = RATE)
{
  sid::midi::info song;
  if (file.empty() || !sid::midi::parse(&file[0], file.size(), song)) {
    return sound();
  }
  sid::midi::player p(rate, song, loops, sounds);
  const sound all = all_of(p, 60U * static_cast<std::size_t>(rate));
  CHECK_MSG(p.ended(), "the song has not ended");
  return all;
}

// part of a sound [frames]
sound cut(const sound& s, std::size_t from, std::size_t to)
{
  from = (from < s.size()) ? from : s.size();
  to   = (to < s.size()) ? to : s.size();
  to   = (to < from) ? from : to;
  return sound(s.begin() + static_cast<std::ptrdiff_t>(from), s.begin() + static_cast<std::ptrdiff_t>(to));
}

// the inner part of a quarter note of a sound: 50 ms behind its start to 10 ms before its end
sound quarter(const sound& s, std::size_t number)
{
  return cut(s, (number * QUARTER) + (RATE / 20U), ((number + 1U) * QUARTER) - (RATE / 100U));
}

int peak(const sound& s)
{
  int p = 0;
  for (std::size_t i = 0U; i < s.size(); ++i) {
    const int a = (s[i] < 0) ? -s[i] : s[i];
    p = (a > p) ? a : p;
  }
  return p;
}

// the first frame that is not silent; the size of the sound if there is none
std::size_t first_sound(const sound& s)
{
  std::size_t i = 0U;
  while ((i < s.size()) && (s[i] == 0)) {
    ++i;
  }
  return i;
}

// frequency [Hz] from the first to the last rising zero crossing
double frequency(const sound& s, std::uint32_t rate = RATE)
{
  double first = 0.0;
  double last  = 0.0;
  std::size_t count = 0U;
  for (std::size_t i = 1U; i < s.size(); ++i) {
    if ((s[i - 1U] < 0) && (s[i] >= 0)) {
      const double at = static_cast<double>(i - 1U)
                      + (static_cast<double>(-s[i - 1U]) / static_cast<double>(s[i] - s[i - 1U]));
      if (count == 0U) {
        first = at;
      }
      last = at;
      ++count;
    }
  }
  return (count < 2U) ? 0.0 : ((static_cast<double>(count - 1U) * static_cast<double>(rate)) / (last - first));
}

bool near(double value, double expected, double tolerance)
{
  return std::fabs(value - expected) <= tolerance;
}

// the peak of a square of a level, within 3 % and 40
bool loud_as(int value, double level)
{
  const double expected = (level * 32767.0) / 255.0;
  return near(static_cast<double>(value), expected, (expected * 0.03) + 40.0);
}

// frames of a number of ticks
std::size_t frames_of(std::uint64_t ticks, std::uint64_t tempo = 500000U, std::uint64_t division = 480U, std::uint64_t rate = RATE)
{
  return static_cast<std::size_t>((ticks * tempo * rate) / (division * 1000000U));
}

// channel number n of those that are no drums
std::uint32_t channel_of(std::size_t n)
{
  return static_cast<std::uint32_t>((n < 9U) ? n : (n + 1U));
}

} // namespace


TEST_CASE(sid_midi_parse)
{
  midi_file f;
  f.on(0U, 0U, 69U).off(480U, 0U, 69U).end(0U);
  const bytes_type file = f.bytes();
  sid::midi::info song;
  REQUIRE(sid::midi::parse(&file[0], file.size(), song));
  CHECK_EQ(song.format, 0U);
  CHECK_EQ(song.tracks, 1U);
  CHECK_EQ(song.division, 480U);
  CHECK(song.file == &file[0]);
  CHECK_EQ(song.size, file.size());

  // what is refused: no file, less than a header, another tag, format 2, a time in frames per second or none,
  // a header that is too short or longer than the file, no track
  CHECK(!sid::midi::parse(nullptr, file.size(), song));
  CHECK(!sid::midi::parse(&file[0], 13U, song));
  CHECK(!sid::midi::parse(&file[0], 14U, song));
  bytes_type bad = file;
  bad[3] = 'x';
  CHECK(!sid::midi::parse(&bad[0], bad.size(), song));
  bad = file;
  bad[9] = 2U;
  CHECK(!sid::midi::parse(&bad[0], bad.size(), song));
  bad = file;
  bad[12] = 0xE7U;      // 25 frames per second
  bad[13] = 40U;
  CHECK(!sid::midi::parse(&bad[0], bad.size(), song));
  bad = file;
  bad[12] = 0U;
  bad[13] = 0U;
  CHECK(!sid::midi::parse(&bad[0], bad.size(), song));
  bad = file;
  bad[7] = 5U;
  CHECK(!sid::midi::parse(&bad[0], bad.size(), song));
  bad = file;
  bad[4] = 0x7FU;
  CHECK(!sid::midi::parse(&bad[0], bad.size(), song));
  bad = file;
  bad[17] = 'x';        // MTrx
  CHECK(!sid::midi::parse(&bad[0], bad.size(), song));
  CHECK(play(bad).empty());

  // format 1: the tracks of the file are counted, whatever the header says
  midi_file three(1U, 96U);
  three.end(96U).track().end(96U).track().end(96U);
  bytes_type more = three.bytes();
  REQUIRE(sid::midi::parse(&more[0], more.size(), song));
  CHECK_EQ(song.format, 1U);
  CHECK_EQ(song.tracks, 3U);
  CHECK_EQ(song.division, 96U);
  more[11] = 9U;
  REQUIRE(sid::midi::parse(&more[0], more.size(), song));
  CHECK_EQ(song.tracks, 3U);

  // a header that is longer, and a chunk that is no track: both are skipped, the note plays
  bytes_type longer = file;
  longer[7] = 8U;
  longer.insert(longer.begin() + 14, 2U, static_cast<std::uint8_t>(0x55U));
  REQUIRE(sid::midi::parse(&longer[0], longer.size(), song));
  CHECK_EQ(song.tracks, 1U);
  CHECK(near(frequency(quarter(play(longer), 0U)), 440.0, 0.5));
  bytes_type other = file;
  const std::uint8_t chunk[11] = { 'X', 'F', 'I', 'H', 0U, 0U, 0U, 3U, 1U, 2U, 3U };
  other.insert(other.begin() + 14, chunk, chunk + 11);
  REQUIRE(sid::midi::parse(&other[0], other.size(), song));
  CHECK_EQ(song.tracks, 1U);
  CHECK(near(frequency(quarter(play(other), 0U)), 440.0, 0.5));

  // a file that is cut off plays as far as it goes: here the note, which then ends with the song
  bytes_type cut_off = file;
  cut_off.resize(file.size() - 6U);       // within the note off
  REQUIRE(sid::midi::parse(&cut_off[0], cut_off.size(), song));
  CHECK_EQ(song.tracks, 1U);
  const sound rest = play(cut_off);
  CHECK(near(frequency(quarter(rest, 0U)), 440.0, 0.5));
  CHECK(rest.size() >= QUARTER);
  CHECK(rest.size() <= (QUARTER + (RATE / 20U)));
}


TEST_CASE(sid_midi_time)
{
  // a quarter note has 480 ticks and lasts half a second: the note starts after one and lasts one
  midi_file f;
  f.on(480U, 0U, 69U).off(480U, 0U, 69U).end(0U);
  const sound s = play(f.bytes());
  CHECK(first_sound(s) >= QUARTER);
  CHECK(first_sound(s) <= (QUARTER + 30U));
  CHECK(near(frequency(quarter(s, 1U)), 440.0, 0.5));
  CHECK(s.size() >= (2U * QUARTER));
  CHECK(s.size() <= ((2U * QUARTER) + (RATE / 20U)));       // its release of 10 ms
  CHECK_EQ(peak(cut(s, s.size() - 10U, s.size())), 0);

  // the tempo: a quarter note of a quarter of a second, set at the start
  midi_file fast;
  fast.tempo(0U, 250000U).on(480U, 0U, 69U).off(480U, 0U, 69U).end(0U);
  const sound quick = play(fast.bytes());
  CHECK(first_sound(quick) >= (QUARTER / 2U));
  CHECK(first_sound(quick) <= ((QUARTER / 2U) + 30U));

  // a tempo within the song counts from there on; a tempo of 0 is none
  midi_file change;
  change.tempo(480U, 1000000U).raw(0U, bytes(0xFF, 0x51, 0x03, 0, 0, 0)).on(480U, 0U, 69U).off(480U, 0U, 69U).end(0U);
  const sound slow = play(change.bytes());
  CHECK(first_sound(slow) >= (3U * QUARTER));
  CHECK(first_sound(slow) <= ((3U * QUARTER) + 30U));

  // a song without a note is as long as its ticks, to the frame
  midi_file silent;
  silent.end(4800U);
  CHECK_EQ(play(silent.bytes()).size(), 10U * QUARTER);

  // what is left of a frame is carried: 1000 events 7 ticks apart at 140 quarter notes of 96 ticks per minute
  midi_file odd(0U, 96U);
  odd.tempo(0U, 428571U);
  for (std::uint32_t i = 0U; i < 1000U; ++i) {
    odd.control(7U, 0U, 7U, 100U);
  }
  odd.end(0U);
  CHECK_EQ(play(odd.bytes()).size(), frames_of(7000U, 428571U, 96U));
  CHECK_EQ(frames_of(7000U, 428571U, 96U), 689061U);

  // a long time between two events (more ticks than are taken in one piece), and other sample rates
  midi_file wide;
  wide.tempo(0U, 100000U).end(200000U);
  CHECK_EQ(play(wide.bytes()).size(), 918750U);
  CHECK_EQ(play(silent.bytes(), squares, 1U, 44100U).size(), 220500U);
  CHECK_EQ(play(silent.bytes(), squares, 1U, 8000U).size(), 40000U);
  CHECK_EQ(play(odd.bytes(), squares, 1U, 48000U).size(), frames_of(7000U, 428571U, 96U, 48000U));

  // the position: the tick of the events played last
  const bytes_type file = f.bytes();
  sid::midi::info song;
  REQUIRE(sid::midi::parse(&file[0], file.size(), song));
  sid::midi::player p(RATE, song, 1U, squares);
  std::vector<std::int16_t> part(2U * QUARTER);
  CHECK_EQ(p.ticks(), 0U);
  CHECK_EQ(p.render(&part[0], QUARTER / 2U), QUARTER / 2U);
  CHECK_EQ(p.ticks(), 0U);
  CHECK_EQ(p.render(&part[0], QUARTER), QUARTER);
  CHECK_EQ(p.ticks(), 480U);
  CHECK(!p.ended());
  CHECK_EQ(p.render(&part[0], (QUARTER / 2U) + 100U), (QUARTER / 2U) + 100U);
  CHECK_EQ(p.ticks(), 960U);
}


TEST_CASE(sid_midi_notes)
{
  // the keys: a4 = 69 = 440 Hz, 12 per octave
  midi_file keys;
  keys.on(0U, 0U, 69U).off(480U, 0U, 69U).on(0U, 0U, 57U).off(480U, 0U, 57U).on(0U, 3U, 76U).off(480U, 3U, 76U).end(0U);
  const sound k = play(keys.bytes());
  CHECK(near(frequency(quarter(k, 0U)), 440.0, 0.5));
  CHECK(near(frequency(quarter(k, 1U)), 220.0, 0.3));
  CHECK(near(frequency(quarter(k, 2U)), 659.26, 0.8));

  // the loudness: the square of the velocity, of the volume (7) and of the expression (11). At full volume the
  // level of the patch is the level of the note; a file starts with a volume of 100
  midi_file loud;
  loud.on(0U, 0U, 69U).off(480U, 0U, 69U);
  loud.control(0U, 0U, 7U, 127U).on(0U, 0U, 69U).off(480U, 0U, 69U);
  loud.on(0U, 0U, 69U, 64U).off(480U, 0U, 69U);
  loud.control(0U, 0U, 7U, 64U).on(0U, 0U, 69U).off(480U, 0U, 69U);
  loud.control(0U, 0U, 7U, 127U).control(0U, 0U, 11U, 64U).on(0U, 0U, 69U).off(480U, 0U, 69U);
  loud.control(0U, 0U, 7U, 64U).on(0U, 0U, 69U).off(480U, 0U, 69U);
  loud.control(0U, 0U, 7U, 0U).on(0U, 0U, 69U).off(480U, 0U, 69U);
  loud.end(0U);
  const sound l = play(loud.bytes());
  CHECK(loud_as(peak(quarter(l, 0U)), 200.0 * (100.0 * 100.0) / (127.0 * 127.0)));
  CHECK(loud_as(peak(quarter(l, 1U)), 200.0));
  CHECK(loud_as(peak(quarter(l, 2U)), 200.0 * (64.0 * 64.0) / (127.0 * 127.0)));
  CHECK(loud_as(peak(quarter(l, 3U)), 200.0 * (64.0 * 64.0) / (127.0 * 127.0)));
  CHECK(loud_as(peak(quarter(l, 4U)), 200.0 * (64.0 * 64.0) / (127.0 * 127.0)));
  CHECK(loud_as(peak(quarter(l, 5U)), 200.0 * (64.0 * 64.0 * 64.0 * 64.0) / (127.0 * 127.0 * 127.0 * 127.0)));
  CHECK_EQ(peak(quarter(l, 6U)), 0);

  // volume and expression move a note that sounds; those of another channel do not
  midi_file moved;
  moved.control(0U, 0U, 7U, 127U).on(0U, 0U, 69U).control(480U, 0U, 7U, 64U).control(480U, 0U, 11U, 64U);
  moved.control(480U, 1U, 7U, 0U).off(480U, 0U, 69U).end(0U);
  const sound m = play(moved.bytes());
  CHECK(loud_as(peak(quarter(m, 0U)), 200.0));
  CHECK(loud_as(peak(quarter(m, 1U)), 200.0 * 0.254));
  CHECK(loud_as(peak(quarter(m, 2U)), 200.0 * 0.254 * 0.254));
  CHECK(loud_as(peak(quarter(m, 3U)), 200.0 * 0.254 * 0.254));

  // a note on with a velocity of 0 ends the note, and an event without a status is one more of the kind before
  midi_file running;
  running.raw(0U, bytes(0x90, 69, 127)).raw(480U, bytes(69, 0)).raw(0U, bytes(81, 127)).raw(480U, bytes(81, 0)).end(480U);
  const sound r = play(running.bytes());
  CHECK(near(frequency(quarter(r, 0U)), 440.0, 0.5));
  CHECK(near(frequency(quarter(r, 1U)), 880.0, 1.0));
  CHECK_EQ(peak(quarter(r, 2U)), 0);
  CHECK_EQ(r.size(), 3U * QUARTER);

  // events that are not played are left out with their length: aftertouch, pressure, a controller without a
  // meaning here, a system exclusive message, a text. The note behind them is in time; so is one behind the end
  // of a key that is not down
  midi_file skipped;
  skipped.raw(0U, bytes(0xA0, 69, 50)).raw(0U, bytes(0xD0, 50)).raw(0U, bytes(0xB0, 91, 40));
  skipped.raw(0U, bytes(0xF0, 0x03, 1, 2, 0xF7)).raw(0U, bytes(0xFF, 0x01, 0x03, 'a', 'b', 'c')).off(0U, 0U, 60U);
  skipped.raw(0U, bytes(0xF7, 0x02, 1, 2)).on(480U, 0U, 69U).off(480U, 0U, 69U).end(0U);
  const sound sk = play(skipped.bytes());
  CHECK(first_sound(sk) >= QUARTER);
  CHECK(first_sound(sk) <= (QUARTER + 30U));
  CHECK(near(frequency(quarter(sk, 1U)), 440.0, 0.5));

  // the pedal (64) holds the notes whose keys go up, until it goes up itself
  midi_file pedal;
  pedal.control(0U, 0U, 64U, 127U).on(0U, 0U, 69U).off(480U, 0U, 69U).control(480U, 0U, 64U, 0U).end(480U);
  const sound held = play(pedal.bytes());
  CHECK(near(frequency(quarter(held, 0U)), 440.0, 0.5));
  CHECK(near(frequency(quarter(held, 1U)), 440.0, 0.5));
  CHECK_EQ(peak(quarter(held, 2U)), 0);
  // a key that goes down again while the pedal holds its note is one note, which ends with the key
  midi_file again;
  again.control(0U, 0U, 7U, 127U).control(0U, 0U, 64U, 127U).on(0U, 0U, 69U).off(240U, 0U, 69U).on(240U, 0U, 69U);
  again.control(240U, 0U, 64U, 0U).off(240U, 0U, 69U).end(480U);
  const sound twice = play(again.bytes());
  CHECK(loud_as(peak(quarter(twice, 1U)), 200.0));
  CHECK_EQ(peak(quarter(twice, 2U)), 0);

  // all notes off (123) and all sound off (120) end the notes of their channel
  const std::uint32_t off[2] = { 123U, 120U };
  for (std::size_t i = 0U; i < 2U; ++i) {
    midi_file all;
    all.on(0U, 0U, 69U).on(0U, 0U, 73U).on(0U, 1U, 57U).control(480U, 0U, off[i], 0U).control(480U, 1U, off[i], 0U).end(480U);
    const sound a = play(all.bytes());
    CHECK(peak(quarter(a, 0U)) > 20000);
    CHECK(near(frequency(quarter(a, 1U)), 220.0, 0.3));
    CHECK_EQ(peak(quarter(a, 2U)), 0);
  }

  // the modulation wheel (1) is a vibrato: the pitch moves around the note, and stands again without it
  midi_file wheel;
  wheel.on(0U, 0U, 69U).control(960U, 0U, 1U, 127U).control(960U, 0U, 1U, 0U).off(960U, 0U, 69U).end(0U);
  const sound w = play(wheel.bytes());
  double low  = 10000.0;
  double high = 0.0;
  for (std::size_t i = 0U; i < 28U; ++i) {
    const double hz = frequency(cut(w, (2U * QUARTER) + (i * 700U) + 1000U, (2U * QUARTER) + (i * 700U) + 1700U));
    low  = (hz < low) ? hz : low;
    high = (hz > high) ? hz : high;
  }
  CHECK(near(frequency(cut(w, 2000U, 2U * QUARTER)), 440.0, 0.5));
  CHECK((low < 432.0) && (low > 420.0));          // half a semitone down is 427.5 Hz
  CHECK((high > 448.0) && (high < 460.0));        // and up 452.9 Hz
  CHECK(near(frequency(cut(w, (4U * QUARTER) + 2000U, 6U * QUARTER)), 440.0, 0.5));
}


TEST_CASE(sid_midi_programs)
{
  // a bank of 16 patches: one for 8 programs. The level of a patch shows which one plays
  sid::patch sixteen[16];
  for (std::size_t i = 0U; i < 16U; ++i) {
    sixteen[i] = square(static_cast<std::uint32_t>((i + 1U) * 15U));
  }
  const sid::midi::bank families = { sixteen, 16U, nullptr, nullptr, 0U, 0U };
  const std::uint32_t programs[6] = { 0U, 7U, 8U, 40U, 120U, 127U };
  midi_file f;
  f.control(0U, 0U, 7U, 127U);
  for (std::size_t i = 0U; i < 6U; ++i) {
    f.program(0U, 0U, programs[i]).on(0U, 0U, 69U).off(480U, 0U, 69U);
  }
  f.end(0U);
  const sound s = play(f.bytes(), families);
  for (std::size_t i = 0U; i < 6U; ++i) {
    CHECK_MSG(loud_as(peak(quarter(s, i)), static_cast<double>(((programs[i] / 8U) + 1U) * 15U)), "the patch of the family");
  }
  // a channel starts with program 0, and the program of one channel is not that of another
  midi_file two;
  two.control(0U, 0U, 7U, 127U).control(0U, 1U, 7U, 127U).program(0U, 1U, 127U);
  two.on(0U, 0U, 69U).off(480U, 0U, 69U).on(0U, 1U, 69U).off(480U, 1U, 69U).end(0U);
  const sound t = play(two.bytes(), families);
  CHECK(loud_as(peak(quarter(t, 0U)), 15.0));
  CHECK(loud_as(peak(quarter(t, 1U)), 240.0));

  // a bank of 128 patches: one for each program. Only program 77 has a sound here
  std::vector<sid::patch> many(128U, square(0U));
  many[77] = square(200U);
  const sid::midi::bank each = { &many[0], 128U, nullptr, nullptr, 0U, 0U };
  midi_file g;
  g.control(0U, 0U, 7U, 127U);
  for (std::uint32_t program = 76U; program <= 78U; ++program) {
    g.program(0U, 0U, program).on(0U, 0U, 69U).off(480U, 0U, 69U);
  }
  g.end(0U);
  const sound e = play(g.bytes(), each);
  CHECK_EQ(peak(quarter(e, 0U)), 0);
  CHECK(loud_as(peak(quarter(e, 1U)), 200.0));
  CHECK_EQ(peak(quarter(e, 2U)), 0);

  // one patch is the sound of all programs; a bank without patches is silent, and so are its drums
  CHECK(loud_as(peak(quarter(play(g.bytes()), 2U)), 200.0));
  const sid::midi::bank none  = { nullptr, 0U, nullptr, nullptr, 0U, 0U };
  const sid::midi::bank empty = { sixteen, 0U, sixteen, nullptr, 35U, 47U };
  midi_file h;
  h.on(0U, 0U, 69U).on(0U, 9U, 36U).off(480U, 0U, 69U).end(0U);
  CHECK_EQ(play(h.bytes(), none).size(), QUARTER);
  CHECK_EQ(peak(play(h.bytes(), none)), 0);
  CHECK_EQ(peak(play(h.bytes(), empty)), 0);
}


TEST_CASE(sid_midi_bend)
{
  // the wheel bends a note that sounds: two semitones up and down at its ends
  midi_file f;
  f.on(0U, 0U, 69U).bend(480U, 0U, 8191).bend(480U, 0U, -8192).bend(480U, 0U, 0).off(480U, 0U, 69U).end(0U);
  const sound s = play(f.bytes());
  CHECK(near(frequency(quarter(s, 0U)), 440.0, 0.5));
  CHECK(near(frequency(quarter(s, 1U)), 493.77, 0.8));
  CHECK(near(frequency(quarter(s, 2U)), 392.0, 0.6));
  CHECK(near(frequency(quarter(s, 3U)), 440.0, 0.5));

  // the range is the registered parameter 0: an octave here. The data entry (6) sets it only while that
  // parameter is chosen, and the reset of the controllers (121) takes the bend back
  midi_file range;
  range.control(0U, 0U, 6U, 7U).bend(0U, 0U, 8191).on(0U, 0U, 69U);
  range.control(480U, 0U, 101U, 0U).control(0U, 0U, 100U, 0U).control(0U, 0U, 6U, 12U);
  range.control(480U, 0U, 101U, 127U).control(0U, 0U, 100U, 127U).control(0U, 0U, 6U, 3U);
  range.control(480U, 0U, 121U, 0U).off(480U, 0U, 69U).end(0U);
  const sound r = play(range.bytes());
  CHECK(near(frequency(quarter(r, 0U)), 493.77, 0.8));
  CHECK(near(frequency(quarter(r, 1U)), 879.8, 1.5));
  CHECK(near(frequency(quarter(r, 2U)), 879.8, 1.5));
  CHECK(near(frequency(quarter(r, 3U)), 440.0, 0.5));

  // more than two octaves are two octaves
  midi_file far;
  far.control(0U, 0U, 101U, 0U).control(0U, 0U, 100U, 0U).control(0U, 0U, 6U, 60U).bend(0U, 0U, -8192).on(0U, 0U, 69U);
  far.off(480U, 0U, 69U).end(0U);
  CHECK(near(frequency(quarter(play(far.bytes()), 0U)), 110.0, 0.3));

  // the bend of a channel is that of its notes to come, not that of other channels, and never that of the drums
  midi_file others;
  others.bend(0U, 1U, 8191).bend(0U, 9U, 8191).on(0U, 0U, 69U).off(480U, 0U, 69U).on(0U, 1U, 69U).off(480U, 1U, 69U);
  others.on(0U, 9U, 36U).bend(240U, 9U, -8192).end(240U);
  const sound o = play(others.bytes());
  CHECK(near(frequency(quarter(o, 0U)), 440.0, 0.5));
  CHECK(near(frequency(quarter(o, 1U)), 493.77, 0.8));
  CHECK(near(frequency(quarter(o, 2U)), 440.0, 0.5));

  // a voice that had a bent note plays the note of another channel straight
  midi_file next;
  next.bend(0U, 0U, 8191);
  for (std::size_t i = 0U; i < SID_VOICES; ++i) {
    next.on(0U, 0U, static_cast<std::uint32_t>(60U + i));
  }
  for (std::size_t i = 0U; i < SID_VOICES; ++i) {
    next.off((i == 0U) ? 480U : 0U, 0U, static_cast<std::uint32_t>(60U + i));
  }
  next.on(480U, 1U, 69U).off(480U, 1U, 69U).end(0U);
  CHECK(near(frequency(quarter(play(next.bytes()), 2U)), 440.0, 0.5));
}


TEST_CASE(sid_midi_voices)
{
  REQUIRE((SID_VOICES >= 3U) && (SID_VOICES <= 8U));

  // notes of the same key are the same wave: their peaks add up. A loud one and a soft one, to tell them apart
  midi_file one;
  one.on(0U, 0U, 69U, 100U).off(480U, 0U, 69U).on(0U, 0U, 69U, 64U).off(480U, 0U, 69U).end(0U);
  const sound o = play(one.bytes());
  const int loud = peak(quarter(o, 0U));
  const int soft = peak(quarter(o, 1U));
  const int voices = static_cast<int>(SID_VOICES);
  CHECK(loud > (2 * soft));
  CHECK(soft > 3000);

  // a note for every voice: all of them sound. One more takes the voice of the oldest note, the loud one
  midi_file full;
  full.on(0U, 0U, 69U, 100U);
  for (std::size_t i = 1U; i < SID_VOICES; ++i) {
    full.on(0U, channel_of(i), 69U, 64U);
  }
  full.on(480U, channel_of(SID_VOICES), 69U, 64U).end(480U);
  const sound f = play(full.bytes());
  CHECK(near(peak(quarter(f, 0U)), loud + ((voices - 1) * soft), 150.0));
  CHECK(near(peak(quarter(f, 1U)), voices * soft, 150.0));

  // a voice whose note has ended is taken before one whose note is held: the loud one stays
  midi_file ended;
  ended.on(0U, 0U, 69U, 100U);
  for (std::size_t i = 1U; i < SID_VOICES; ++i) {
    ended.on(0U, channel_of(i), 69U, 64U);
  }
  ended.off(480U, channel_of(1U), 69U).on(0U, channel_of(SID_VOICES), 69U, 64U).end(480U);
  const sound e = play(ended.bytes());
  CHECK(near(peak(quarter(e, 1U)), loud + ((voices - 1) * soft), 150.0));

  // a key that goes down twice is one note on one voice
  midi_file twice;
  twice.on(0U, 0U, 69U, 64U).on(0U, 0U, 69U, 64U).on(0U, 0U, 69U, 64U).end(480U);
  CHECK(near(peak(quarter(play(twice.bytes()), 0U)), soft, 60.0));

  // a drum does not hold its voice: the next note takes it, not that of a held note
  midi_file drums;
  drums.on(0U, 0U, 69U, 100U);
  for (std::size_t i = 2U; i < SID_VOICES; ++i) {
    drums.on(0U, channel_of(i), 69U, 64U);
  }
  drums.on(0U, 9U, 36U, 64U).on(480U, channel_of(1U), 69U, 64U).end(480U);
  const sound d = play(drums.bytes());
  CHECK(near(peak(quarter(d, 0U)), loud + ((voices - 1) * soft), 150.0));
  CHECK(near(peak(quarter(d, 1U)), loud + ((voices - 1) * soft), 150.0));

  // more notes than voices, for a long time: nothing but the notes that fit
  midi_file crowd;
  for (std::uint32_t i = 0U; i < 200U; ++i) {
    crowd.on(10U, i % 9U, 40U + (i % 50U), 30U + (i % 90U));
    if ((i % 3U) == 0U) {
      crowd.off(0U, (i / 2U) % 9U, 40U + ((i / 2U) % 50U));
    }
  }
  crowd.end(480U);
  const sound c = play(crowd.bytes());
  CHECK(peak(c) > 5000);
  CHECK(c.size() >= frames_of(2480U));
  CHECK(c.size() <= (frames_of(2480U) + (RATE / 20U)));
}


TEST_CASE(sid_midi_drums)
{
  // channel 10 plays the drums of the bank: the drum of the key at the key of the drum, whatever the program is
  sid::patch quiet[1] = { square(0U) };
  const sid::midi::bank kit = { quiet, 1U, one_square, two_drums, 36U, 2U };
  midi_file f;
  f.control(0U, 9U, 7U, 127U).program(0U, 9U, 30U).on(0U, 9U, 36U).on(480U, 9U, 36U, 64U).end(480U);
  const sound s = play(f.bytes(), kit);
  CHECK(near(frequency(quarter(s, 0U)), 440.0, 0.5));
  CHECK(loud_as(peak(quarter(s, 0U)), 200.0));
  // the velocity is its loudness; the first one sounds on (a drum is not ended by its key, and this one never ends)
  CHECK(loud_as(peak(quarter(s, 1U)), 200.0 + (200.0 * 0.254)));

  // the end of the key does not end a drum
  midi_file up;
  up.on(0U, 9U, 36U).off(240U, 9U, 36U).raw(0U, bytes(0x99, 36, 0)).end(720U);
  const sound u = play(up.bytes(), kit);
  CHECK(peak(quarter(u, 1U)) > 10000);

  // a key without a drum, and the keys below and above the kit, are silent
  midi_file out;
  out.on(0U, 9U, 37U).on(0U, 9U, 35U).on(0U, 9U, 38U).on(0U, 9U, 0U).on(0U, 9U, 127U).end(480U);
  CHECK_EQ(peak(play(out.bytes(), kit)), 0);
  CHECK_EQ(play(out.bytes(), kit).size(), QUARTER);

  // the same keys on another channel are notes
  midi_file notes;
  notes.on(0U, 8U, 36U).off(480U, 8U, 36U).end(0U);
  CHECK(near(frequency(quarter(play(notes.bytes()), 0U)), 65.41, 0.2));
}


TEST_CASE(sid_midi_tracks)
{
  // format 1: the tracks play together. The tempo of the first track is the tempo of all, and at the same tick
  // a track is played before the one behind it
  sid::patch sixteen[16];
  for (std::size_t i = 0U; i < 16U; ++i) {
    sixteen[i] = square(static_cast<std::uint32_t>((i + 1U) * 15U));
  }
  const sid::midi::bank families = { sixteen, 16U, nullptr, nullptr, 0U, 0U };
  midi_file f(1U);
  f.tempo(0U, 250000U).control(0U, 0U, 7U, 127U).program(960U, 0U, 127U).end(0U);
  f.track().on(960U, 0U, 69U).off(960U, 0U, 69U).end(0U);
  f.track().on(1920U, 1U, 57U).off(960U, 1U, 57U).end(0U);
  const bytes_type file = f.bytes();
  sid::midi::info song;
  REQUIRE(sid::midi::parse(&file[0], file.size(), song));
  CHECK_EQ(song.tracks, 3U);
  const sound s = play(file, families);
  CHECK_EQ(peak(quarter(s, 0U)), 0);
  CHECK(near(frequency(quarter(s, 1U)), 440.0, 0.5));
  CHECK(loud_as(peak(quarter(s, 1U)), 240.0));
  CHECK(near(frequency(quarter(s, 2U)), 220.0, 0.3));
  CHECK(s.size() >= (3U * QUARTER));
  CHECK(s.size() <= ((3U * QUARTER) + (RATE / 20U)));

  // of format 0 the first track plays
  midi_file single(0U);
  single.end(480U).track().on(0U, 0U, 69U).off(480U, 0U, 69U).end(0U);
  CHECK_EQ(peak(play(single.bytes())), 0);
  CHECK_EQ(play(single.bytes()).size(), QUARTER);

  // more tracks than the player takes: the tracks behind them are mute. Each track has a note in a quarter of
  // its own
  const std::uint32_t count = static_cast<std::uint32_t>(SID_MIDI_TRACKS) + 2U;
  midi_file wide(1U);
  for (std::uint32_t i = 0U; i < count; ++i) {
    if (i != 0U) {
      wide.track();
    }
    wide.on(480U * i, 0U, 69U).off(240U, 0U, 69U).end(0U);
  }
  const bytes_type all = wide.bytes();
  REQUIRE(sid::midi::parse(&all[0], all.size(), song));
  CHECK_EQ(song.tracks, count);
  const sound w = play(all);
  for (std::uint32_t i = 0U; i < count; ++i) {
    const int level = peak(cut(w, (i * QUARTER) + 1000U, (i * QUARTER) + 4000U));
    CHECK_MSG((i < SID_MIDI_TRACKS) ? (level > 10000) : (level == 0), "the tracks that play");
  }
}


TEST_CASE(sid_midi_broken)
{
  // tracks that are cut off or wrong: what is before the fault plays, the song ends
  const bytes_type broken[] = {
    bytes_type(),                                                 // nothing
    bytes(0x00),                                                   // a time without an event
    bytes(0x00, 0x90),                                             // an event that is cut off
    bytes(0x00, 0x90, 0x45),
    bytes(0xFF, 0xFF, 0xFF, 0xFF, 0xFF, 0xFF),                     // a number that does not end
    bytes(0x00, 0x45, 0x7F),                                       // data without an event before
    bytes(0x00, 0xF0, 0x7F, 0x01, 0x02),                           // a system exclusive message over the end
    bytes(0x00, 0xFF, 0x51, 0x03, 0x07),                           // a tempo that is cut off
    bytes(0x00, 0xFF, 0x01, 0xFF, 0xFF, 0xFF, 0x7F, 0x01),         // a text that is longer than the file
    bytes(0x00, 0xFF),                                             // a meta event without its type
    bytes(0x00, 0xF4, 0x00, 0x90, 0x45, 0x7F),                     // a system message that is not in a file
    bytes(0x00, 0x90, 0x45, 0x7F, 0x83, 0x60, 0x90)               // a note, and a quarter later an event that is cut off
  };
  for (std::size_t i = 0U; i < (sizeof(broken) / sizeof(broken[0])); ++i) {
    midi_file f;
    f.append(broken[i]);
    const bytes_type file = f.bytes();
    sid::midi::info song;
    REQUIRE(sid::midi::parse(&file[0], file.size(), song));
    const sound s = play(file);
    CHECK(s.size() < RATE);
    CHECK_EQ(peak(s) != 0, i == 11U);     // the note of the last one
  }

  // a track that is longer than the file by its header: it ends with the file
  midi_file f;
  f.on(0U, 0U, 69U).off(480U, 0U, 69U).end(0U);
  bytes_type longer = f.bytes();
  longer[18] = 0x7FU;
  CHECK(near(frequency(quarter(play(longer), 0U)), 440.0, 0.5));

  // a song without time ends, also when it shall play for ever
  midi_file still;
  still.on(0U, 0U, 69U).control(0U, 0U, 7U, 10U).end(0U);
  const bytes_type none = still.bytes();
  sid::midi::info song;
  REQUIRE(sid::midi::parse(&none[0], none.size(), song));
  sid::midi::player forever(RATE, song, 0U, squares);
  CHECK(all_of(forever).size() < RATE);
  CHECK(forever.ended());

  // a file with a bit of all, cut off at every length: it is refused or plays to an end
  midi_file whole(1U, 96U);
  whole.tempo(0U, 300000U).raw(0U, bytes(0xFF, 0x03, 0x02, 'h', 'i')).end(96U);
  whole.track().program(0U, 0U, 20U).control(0U, 0U, 7U, 110U).on(0U, 0U, 60U, 90U).bend(24U, 0U, 3000).off(24U, 0U, 60U);
  whole.raw(0U, bytes(0x90, 64, 80)).raw(24U, bytes(64, 0)).raw(0U, bytes(0xF0, 0x02, 0x7E, 0xF7)).end(0U);
  whole.track().on(0U, 9U, 36U).on(48U, 9U, 37U).control(0U, 9U, 64U, 127U).off(24U, 9U, 36U).end(24U);
  const bytes_type complete = whole.bytes();
  std::size_t played = 0U;
  for (std::size_t size = 0U; size <= complete.size(); ++size) {
    const bytes_type part(complete.begin(), complete.begin() + static_cast<std::ptrdiff_t>(size));
    if (!part.empty() && sid::midi::parse(&part[0], part.size(), song)) {
      sid::midi::player p(RATE, song, 1U, squares);
      CHECK(all_of(p).size() < (3U * RATE));
      CHECK(p.ended());
      ++played;
    }
  }
  CHECK(played > (complete.size() / 2U));

  // random bytes as tracks behind a header: whatever is in them, nothing is read behind the file and a song
  // that does not end by then is left after 20000 frames
  std::uint32_t random = 0x2545F491UL;
  std::size_t   parsed = 0U;
  std::size_t   ended  = 0U;
  for (std::uint32_t n = 0U; n < 3000U; ++n) {
    bytes_type file = bytes('M', 'T', 'h', 'd', 0, 0, 0, 6);
    std::vector<std::uint8_t> noise;
    for (std::size_t i = 0U; i < 160U; ++i) {
      random ^= random << 13U;
      random ^= random >> 17U;
      random ^= random << 5U;
      noise.push_back(static_cast<std::uint8_t>(random >> 11U));
    }
    file.push_back(0U);
    file.push_back(static_cast<std::uint8_t>(noise[0] & 1U));                 // format
    file.push_back(0U);
    file.push_back(static_cast<std::uint8_t>(noise[1] & 3U));                 // tracks
    file.push_back(static_cast<std::uint8_t>(noise[2] & 0x7FU));              // division
    file.push_back(static_cast<std::uint8_t>(noise[3] | 1U));
    std::size_t at = 4U;
    for (std::size_t tracks = 1U + (noise[1] & 3U); (tracks != 0U) && (at < 150U); --tracks) {
      const std::size_t length = noise[at] % 60U;
      const bytes_type head = bytes('M', 'T', 'r', 'k', 0, 0, (noise[at + 1U] < 8U) ? 9 : 0,
                                   static_cast<int>(((noise[at + 1U] & 0x10U) != 0U) ? length : (length + noise[at + 2U])));
      file.insert(file.end(), head.begin(), head.end());
      for (std::size_t i = 0U; (i < length) && ((at + 3U + i) < noise.size()); ++i) {
        // half of the bytes as they are, the others made a likely event: more of the files get far
        const std::uint8_t b = noise[at + 3U + i];
        file.push_back(((n % 2U) == 0U) ? b : static_cast<std::uint8_t>(((i % 4U) == 0U) ? (b & 0x1FU) : (((i % 4U) == 1U) ? (0x80U | b) : (b & 0x7FU))));
      }
      at += 3U + length;
    }
    if (sid::midi::parse(&file[0], file.size(), song)) {
      ++parsed;
      sid::midi::player p(RATE, song, 1U + (n % 2U), (n % 3U) == 0U ? squares : sid::midi::general);
      const std::size_t frames = all_of(p, 20000U).size();
      ended += p.ended() ? 1U : 0U;
      CHECK(p.ended() || (frames >= 20000U));
    }
  }
  CHECK(parsed > 2500U);
  CHECK(ended > 500U);
}


TEST_CASE(sid_midi_general)
{
  // every program of General MIDI sounds, does not clip at its loudest, and ends by itself after its key
  for (std::uint32_t program = 0U; program < 128U; ++program) {
    midi_file f;
    f.control(0U, 0U, 7U, 127U).program(0U, 0U, program).on(0U, 0U, 60U).off(480U, 0U, 60U).end(0U);
    const sound s = play(f.bytes(), sid::midi::general);
    CHECK_MSG(peak(s) > 2000, "a program without a sound");
    CHECK_MSG(peak(s) < 32767, "a program that clips");
    CHECK_MSG(s.size() < (QUARTER + ((RATE * 19U) / 10U)), "a program that does not end");
  }
  // a chord of four of each family at the loudness of a file does not clip either
  for (std::uint32_t program = 0U; program < 128U; program += 8U) {
    midi_file f;
    f.program(0U, 0U, program).on(0U, 0U, 48U, 110U).on(0U, 0U, 55U, 110U).on(0U, 0U, 60U, 110U).on(0U, 0U, 64U, 110U).end(960U);
    CHECK_MSG(peak(play(f.bytes(), sid::midi::general)) < 32767, "a chord that clips");
  }

  // every key of the drums sounds, does not clip and ends by itself; the keys around them are silent
  for (std::uint32_t note = 35U; note <= 81U; ++note) {
    midi_file f;
    f.control(0U, 9U, 7U, 127U).on(0U, 9U, note).end(1920U);
    const sound s = play(f.bytes(), sid::midi::general);
    CHECK_MSG(peak(s) > 1000, "a key without a drum");
    CHECK_MSG(peak(s) < 32767, "a drum that clips");
    CHECK_MSG(peak(cut(s, 3U * QUARTER, 4U * QUARTER)) < 60, "a drum that does not end");
  }
  midi_file out;
  out.on(0U, 9U, 34U).on(0U, 9U, 82U).on(0U, 9U, 0U).on(0U, 9U, 127U).end(480U);
  CHECK_EQ(peak(play(out.bytes(), sid::midi::general)), 0);

  // and a piece of it all at once: a bass, a chord and drums
  midi_file piece(1U);
  piece.program(0U, 0U, 33U).program(0U, 1U, 48U).program(0U, 2U, 80U).end(1920U);
  piece.track();
  for (std::uint32_t beat = 0U; beat < 4U; ++beat) {
    piece.on(0U, 0U, 33U, 100U).on(0U, 9U, 36U, 110U).on(0U, 9U, 42U, 80U).off(240U, 0U, 33U);
    piece.on(0U, 9U, (beat % 2U) == 1U ? 38U : 42U, 100U).on(0U, 0U, 45U, 90U).off(240U, 0U, 45U);
  }
  piece.end(0U);
  piece.track().on(0U, 1U, 57U, 80U).on(0U, 1U, 60U, 80U).on(0U, 2U, 76U, 100U).off(1900U, 1U, 57U).off(0U, 1U, 60U).off(0U, 2U, 76U).end(20U);
  const sound p = play(piece.bytes(), sid::midi::general);
  CHECK(peak(p) > 5000);
  CHECK(peak(p) < 32767);
}


TEST_CASE(sid_midi_play)
{
  // loops: the song that many times, a round behind the other; then it has ended and gives no more frames
  midi_file f;
  f.on(0U, 0U, 69U).off(240U, 0U, 69U).end(240U);
  const bytes_type file = f.bytes();
  CHECK_EQ(play(file, squares, 1U).size(), QUARTER);
  const sound three = play(file, squares, 3U);
  CHECK_EQ(three.size(), 3U * QUARTER);
  for (std::size_t round = 0U; round < 3U; ++round) {
    CHECK(near(frequency(cut(three, (round * QUARTER) + 1000U, (round * QUARTER) + 5000U)), 440.0, 0.5));
    CHECK_EQ(peak(cut(three, (round * QUARTER) + 7000U, (round + 1U) * QUARTER)), 0);
  }

  sid::midi::info song;
  REQUIRE(sid::midi::parse(&file[0], file.size(), song));
  sid::midi::player once(RATE, song, 1U, squares);
  std::vector<std::int16_t> part(4U * QUARTER);
  CHECK(!once.ended());
  CHECK_EQ(once.render(&part[0], QUARTER - 1U), QUARTER - 1U);
  CHECK(!once.ended());
  CHECK_EQ(once.render(&part[0], 100U), 1U);
  CHECK(once.ended());
  CHECK_EQ(once.render(&part[0], 100U), 0U);

  // a note that is held at the end of a round ends there, and the channels start anew: the volume is 100 again
  midi_file open;
  open.on(240U, 0U, 69U).control(0U, 0U, 7U, 20U).end(240U);
  const sound again = play(open.bytes(), squares, 2U);
  CHECK(loud_as(peak(cut(again, 1000U, QUARTER / 2U)), 0.0));
  CHECK(loud_as(peak(cut(again, QUARTER + 1000U, QUARTER + (QUARTER / 2U))), 0.0));
  midi_file reset;
  reset.on(0U, 0U, 69U).control(240U, 0U, 7U, 20U).end(240U);
  const sound anew = play(reset.bytes(), squares, 2U);
  CHECK(loud_as(peak(cut(anew, QUARTER + 1000U, QUARTER + (QUARTER / 2U))), 200.0 * (100.0 * 100.0) / (127.0 * 127.0)));

  // for ever: it never ends
  sid::midi::player forever(RATE, song, 0U, squares);
  for (std::uint32_t i = 0U; i < 20U; ++i) {
    CHECK_EQ(forever.render(&part[0], 2U * QUARTER), 2U * QUARTER);
  }
  CHECK(!forever.ended());
  CHECK(forever.ticks() <= 480U);

  // play_midi(): to the end on an open output, with the sounds of General MIDI
  memory_device dev;
  sid::output out(dev);
  CHECK(!sid::play_midi(out, &file[0], file.size()));     // not open
  REQUIRE(out.open(RATE));
  CHECK(!sid::play_midi(out, &file[0], 10U));             // no MIDI file
  CHECK(!sid::play_midi(out, nullptr, 0U));
  CHECK(sid::play_midi(out, &file[0], file.size()));
  CHECK(dev.frames() >= QUARTER);
  CHECK(dev.frames() <= (QUARTER + (RATE / 2U)));
  const std::size_t once_frames = dev.frames();
  CHECK(sid::play_midi(out, &file[0], file.size(), 2U));
  CHECK(near(static_cast<double>(dev.frames()), static_cast<double>((2U * once_frames) + QUARTER), 221.0));     // the fading end: 10 ms more or less
  out.close();

  // any sample rate
  memory_device other;
  sid::output out2(other);
  REQUIRE(out2.open(44100U));
  midi_file silent;
  silent.end(960U);
  const bytes_type quiet = silent.bytes();
  CHECK(sid::play_midi(out2, &quiet[0], quiet.size()));
  CHECK_EQ(other.frames(), 44100U);
}
