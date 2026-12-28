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
// \brief sid tests: the equalizer (ext/equalizer.h)
//        The sound is measured: a sine through a band comes out with the gain of the band, and with none two
//        octaves away, at every sample rate. Noise through every profile is compared, sample by sample, with
//        the same filters computed in floating point. The rest is what an application relies on: flat changes
//        nothing, sound of full scale is clipped and not wrapped, a change while the sound plays does not
//        click, silence comes out as silence, and process() gives what render() gives. The list of the profiles
//        has every profile at its place, with its name.
//
///////////////////////////////////////////////////////////////////////////////

#include <cmath>
#include <cstdlib>
#include <cstring>
#include <vector>

#include "sid/src/ext/equalizer.h"

#include "test.h"


namespace {

typedef std::vector<std::int16_t> sound;

const double pi = 3.14159265358979323846;

const sid::eq::profile* const profiles[] = {
  &sid::eq::flat, &sid::eq::clean, &sid::eq::bass, &sid::eq::treble, &sid::eq::loudness, &sid::eq::vocal, &sid::eq::pop,
  &sid::eq::rock, &sid::eq::jazz, &sid::eq::classic, &sid::eq::dance, &sid::eq::small_speaker, &sid::eq::piezo,
  &sid::eq::headphones
};
const std::size_t profile_count = sizeof(profiles) / sizeof(profiles[0]);


// a sine on both channels: frames * 2 samples
sound sine(double hz, double amplitude, std::uint32_t sample_rate, std::size_t frames)
{
  sound s(frames * 2U);
  for (std::size_t i = 0U; i < frames; ++i) {
    const std::int16_t v = static_cast<std::int16_t>(std::floor((amplitude * std::sin((2.0 * pi * hz * static_cast<double>(i)) / sample_rate)) + 0.5));
    s[i * 2U]        = v;
    s[(i * 2U) + 1U] = v;
  }
  return s;
}


// noise of an amplitude, different on both channels; the same for the same seed
sound noise(std::int32_t amplitude, std::size_t frames, std::uint32_t seed = 1U)
{
  sound s(frames * 2U);
  std::uint32_t state = seed;
  for (std::size_t i = 0U; i < (frames * 2U); ++i) {
    state = (state * 1664525U) + 1013904223U;
    const std::int32_t value = static_cast<std::int32_t>(state >> 16U) - 32768;       // -32768 .. 32767
    s[i] = static_cast<std::int16_t>((value * amplitude) / 32768);
  }
  return s;
}


// frames as a source that ends
class clip : public sid::source
{
private:
  const sound&  sound_;
  std::size_t   at_;        // the next frame

public:
  explicit clip(const sound& s)
    : sound_(s)
    , at_(0U)
  { }


  virtual std::size_t render(std::int16_t* stereo, std::size_t frames)
  {
    std::size_t n = 0U;
    for (; (n < frames) && (at_ < (sound_.size() / 2U)); ++n, ++at_) {
      stereo[n * 2U]        = sound_[at_ * 2U];
      stereo[(n * 2U) + 1U] = sound_[(at_ * 2U) + 1U];
    }
    return n;
  }
};


// all frames of a source until it ends
sound render_all(sid::source& src, std::size_t chunk = 64U)
{
  sound all;
  std::vector<std::int16_t> buffer(chunk * 2U);
  for (;;) {
    const std::size_t got = src.render(&buffer[0], chunk);
    all.insert(all.end(), buffer.begin(), buffer.begin() + static_cast<std::ptrdiff_t>(got * 2U));
    if (got < chunk) {
      break;
    }
  }
  return all;
}


// a sound through an equalizer without a source
sound through(sid::equalizer& tone, const sound& in, std::size_t block = 64U)
{
  sound out = in;
  for (std::size_t done = 0U; done < (out.size() / 2U); done += block) {
    const std::size_t part = ((out.size() / 2U) - done < block) ? ((out.size() / 2U) - done) : block;
    tone.process(&out[done * 2U], part);
  }
  return out;
}


// amplitude of a frequency in a channel of the frames [from, to)
double amplitude_of(const sound& s, std::size_t channel, double hz, std::uint32_t sample_rate, std::size_t from, std::size_t to)
{
  double re = 0.0;
  double im = 0.0;
  for (std::size_t i = from; i < to; ++i) {
    const double angle = (2.0 * pi * hz * static_cast<double>(i)) / sample_rate;
    re += s[(i * 2U) + channel] * std::cos(angle);
    im += s[(i * 2U) + channel] * std::sin(angle);
  }
  return (2.0 * std::sqrt((re * re) + (im * im))) / static_cast<double>(to - from);
}


/**
 * The gain of an equalizer at a frequency, measured with a sine
 * \return [dB]
 */
double gain_at(sid::equalizer& tone, double hz, std::uint32_t sample_rate, double amplitude = 6000.0)
{
  // the filters settle in a quarter of a second, then a whole number of periods is measured
  const std::size_t settle  = sample_rate / 4U;
  const double      periods = std::floor(((hz * 0.2) < 10.0) ? 10.0 : (hz * 0.2));
  const std::size_t window  = static_cast<std::size_t>(std::floor(((periods * sample_rate) / hz) + 0.5));
  const sound in  = sine(hz, amplitude, sample_rate, settle + window);
  tone.clear();
  const sound out = through(tone, in);
  return 20.0 * std::log10(amplitude_of(out, 0U, hz, sample_rate, settle, settle + window) /
                           amplitude_of(in,  0U, hz, sample_rate, settle, settle + window));
}


bool near(double value, double expected, double tolerance)
{
  return std::fabs(value - expected) <= tolerance;
}


// the filters of the equalizer in floating point: one channel of a sound through the gains [dB]
std::vector<double> model(const sound& in, std::size_t channel, std::uint32_t sample_rate, const double* gain, double preamp)
{
  static const double corner[sid::eq::bands] = { 105.0, 125.0, 250.0, 500.0, 1000.0, 2000.0, 4000.0, 4800.0 };
  std::vector<double> out(in.size() / 2U);
  for (std::size_t i = 0U; i < out.size(); ++i) {
    out[i] = in[(i * 2U) + channel] * std::pow(10.0, preamp / 20.0);
  }
  for (std::size_t b = 0U; b < sid::eq::bands; ++b) {
    if ((gain[b] == 0.0) || (corner[b] > (0.4 * sample_rate))) {
      continue;
    }
    const double a = std::pow(10.0, gain[b] / 40.0);
    double g  = std::tan((pi * corner[b]) / sample_rate);
    double k  = 1.0 / 0.8;
    double m0 = 1.0;
    double m1 = 0.0;
    double m2 = 0.0;
    if (b == 0U) {
      g /= std::sqrt(a);
      m1 = k * (a - 1.0);
      m2 = (a * a) - 1.0;
    }
    else if (b == (sid::eq::bands - 1U)) {
      g *= std::sqrt(a);
      m0 = a * a;
      m1 = k * (1.0 - a) * a;
      m2 = 1.0 - (a * a);
    }
    else {
      k  = 1.0 / (1.6 * a);
      m1 = k * ((a * a) - 1.0);
    }
    const double a1 = 1.0 / (1.0 + (g * (g + k)));
    const double a2 = g * a1;
    const double a3 = g * a2;
    double ic1 = 0.0;
    double ic2 = 0.0;
    for (std::size_t i = 0U; i < out.size(); ++i) {
      const double v3 = out[i] - ic2;
      const double v1 = (a1 * ic1) + (a2 * v3);
      const double v2 = ic2 + (a2 * ic1) + (a3 * v3);
      ic1 = (2.0 * v1) - ic1;
      ic2 = (2.0 * v2) - ic2;
      out[i] = (m0 * out[i]) + (m1 * v1) + (m2 * v2);
    }
  }
  return out;
}


// the gains of a profile [dB]
void gains_of(const sid::eq::profile& preset, double gain[sid::eq::bands], double& preamp)
{
  for (std::size_t b = 0U; b < sid::eq::bands; ++b) {
    gain[b] = preset.gain[b] / 10.0;
  }
  preamp = preset.preamp / 10.0;
}

} // namespace


// flat, a bypass and a new equalizer change nothing, not a bit
TEST_CASE(sid_equalizer_flat)
{
  const sound in = noise(32768, 5000U);
  sid::equalizer tone(44100U);
  CHECK(through(tone, in) == in);

  tone.set(sid::eq::flat);
  CHECK(through(tone, in) == in);

  tone.set(sid::eq::rock);
  CHECK(through(tone, in) != in);
  tone.set_bypass(true);
  CHECK(tone.bypass());
  CHECK(through(tone, in) == in);
  tone.set_bypass(false);
  CHECK(through(tone, in) != in);

  // a band is off again at 0 dB
  tone.set(sid::eq::flat);
  tone.clear();
  CHECK(through(tone, in) == in);
}


// every band has its gain at its frequency and none two octaves away, at every sample rate
TEST_CASE(sid_equalizer_bands)
{
  static const std::uint32_t rates[] = { 8000U, 11025U, 16000U, 22050U, 32000U, 44100U, 48000U };
  for (std::size_t r = 0U; r < (sizeof(rates) / sizeof(rates[0])); ++r) {
    const std::uint32_t sample_rate = rates[r];
    for (std::size_t b = 0U; b < sid::eq::bands; ++b) {
      for (std::int32_t db10 = -120; db10 <= 120; db10 += 240) {
        sid::equalizer tone(sample_rate);
        tone.set_band(b, db10);
        const double hz   = sid::equalizer::frequency(b);
        const double gain = db10 / 10.0;
        const double top  = 0.45 * sample_rate;
        if (!tone.available(b)) {
          // a band above what the sample rate has changes nothing
          const sound in = noise(20000, 2000U);
          CHECK(through(tone, in) == in);
          continue;
        }
        if (b == 0U) {
          // the low shelf: most of its gain at 63 Hz, all of it an octave below, none at 500 Hz
          CHECK(near(gain_at(tone, hz, sample_rate), gain, 1.5));
          CHECK(near(gain_at(tone, 30.0, sample_rate), gain, 0.5));
          CHECK(near(gain_at(tone, 500.0, sample_rate), 0.0, 0.5));
        }
        else if (b == (sid::eq::bands - 1U)) {
          // the high shelf: most of its gain at 8 kHz, all of it above, none at 1 kHz
          if (hz < top) {
            CHECK(near(gain_at(tone, hz, sample_rate), gain, 1.5));
          }
          if (14000.0 < top) {
            CHECK(near(gain_at(tone, 14000.0, sample_rate), gain, 0.5));
          }
          CHECK(near(gain_at(tone, 1000.0, sample_rate), 0.0, 0.5));
        }
        else {
          // a bell: its gain in the middle, less than 1 dB two octaves away
          const double here = gain_at(tone, hz, sample_rate);
          CHECK_MSG(near(here, gain, 0.5), "the gain of a bell at its frequency");
          CHECK(near(gain_at(tone, hz / 4.0, sample_rate), 0.0, 1.0));
          if ((hz * 4.0) < top) {
            CHECK(near(gain_at(tone, hz * 4.0, sample_rate), 0.0, 1.0));
          }
          // an octave away about a sixth of it is left
          if ((hz * 2.0) < (0.3 * sample_rate)) {
            CHECK(std::fabs(gain_at(tone, hz * 2.0, sample_rate)) < 3.5);
            CHECK(std::fabs(gain_at(tone, hz * 2.0, sample_rate)) > 1.0);
          }
        }
      }
    }
  }
}


// the bands a sample rate has
TEST_CASE(sid_equalizer_available)
{
  sid::equalizer low(8000U);
  CHECK(low.available(0U));
  CHECK(low.available(5U));
  CHECK(!low.available(6U));        // 4 kHz is half the rate
  CHECK(!low.available(7U));
  CHECK(!low.available(8U));        // there is no such band
  CHECK_EQ(low.rate(), 8000U);

  sid::equalizer mid(11025U);
  CHECK(mid.available(6U));
  CHECK(!mid.available(7U));

  sid::equalizer high(22050U);
  CHECK(high.available(7U));

  // another rate: the bands are those of the new one
  high.set_rate(8000U);
  CHECK(!high.available(7U));
  CHECK_EQ(high.rate(), 8000U);

  // no rate: nothing is computed, nothing is changed
  sid::equalizer none(0U);
  none.set(sid::eq::rock);
  none.set_preamp(0);
  const sound in = noise(20000, 500U);
  CHECK(through(none, in) == in);
}


// a band keeps its gain when the sample rate changes
TEST_CASE(sid_equalizer_rate)
{
  sid::equalizer tone(44100U);
  tone.set_band(4U, 90);
  CHECK(near(gain_at(tone, 1000.0, 44100U), 9.0, 0.3));
  tone.set_rate(16000U);
  CHECK(near(gain_at(tone, 1000.0, 16000U), 9.0, 0.3));
  CHECK_EQ(tone.band(4U), 90);
}


// what is set is what is read, and it is limited to what a band can do
TEST_CASE(sid_equalizer_set)
{
  sid::equalizer tone(22050U);
  for (std::size_t b = 0U; b < sid::eq::bands; ++b) {
    CHECK_EQ(tone.band(b), 0);
  }
  CHECK_EQ(tone.preamp(), 0);

  tone.set(sid::eq::rock);
  for (std::size_t b = 0U; b < sid::eq::bands; ++b) {
    CHECK_EQ(tone.band(b), sid::eq::rock.gain[b]);
  }
  CHECK_EQ(tone.preamp(), sid::eq::rock.preamp);

  tone.set_band(2U, 45);
  CHECK_EQ(tone.band(2U), 45);
  tone.set_band(2U, 500);
  CHECK_EQ(tone.band(2U), 120);
  tone.set_band(2U, -500);
  CHECK_EQ(tone.band(2U), -120);
  tone.set_preamp(-1000);
  CHECK_EQ(tone.preamp(), -120);
  tone.set_preamp(1000);
  CHECK_EQ(tone.preamp(), 120);

  // a band there is not
  tone.set_band(8U, 60);
  CHECK_EQ(tone.band(8U), 0);

  static const std::uint32_t named[sid::eq::bands] = { 63U, 125U, 250U, 500U, 1000U, 2000U, 4000U, 8000U };
  for (std::size_t b = 0U; b < sid::eq::bands; ++b) {
    CHECK_EQ(sid::equalizer::frequency(b), named[b]);
  }
  CHECK_EQ(sid::equalizer::frequency(8U), 0U);
  CHECK_EQ(sid::eq::bands, 8U);
  CHECK_EQ(sizeof(sid::eq::profile), 9U);
}


// the preamp is a gain for all frequencies, without a band and with one
TEST_CASE(sid_equalizer_preamp)
{
  sid::equalizer tone(44100U);
  tone.set_preamp(-60);
  CHECK(near(gain_at(tone, 100.0, 44100U), -6.0, 0.05));
  CHECK(near(gain_at(tone, 5000.0, 44100U), -6.0, 0.05));
  tone.set_preamp(60);
  CHECK(near(gain_at(tone, 1000.0, 44100U), 6.0, 0.05));
  tone.set_preamp(-120);
  tone.set_band(4U, 120);
  CHECK(near(gain_at(tone, 1000.0, 44100U), 0.0, 0.3));
  CHECK(near(gain_at(tone, 60.0, 44100U), -12.0, 0.3));
}


// the profiles as a list: every profile at its place in the order of the header, with its name
TEST_CASE(sid_equalizer_list)
{
  static const char* const names[] = {
    "flat", "clean", "bass", "treble", "loudness", "vocal", "pop", "rock", "jazz", "classic", "dance", "small_speaker",
    "piezo", "headphones"
  };
  CHECK_EQ(sid::eq::profiles, profile_count);
  CHECK_EQ(sid::eq::profiles, sizeof(names) / sizeof(names[0]));
  for (std::size_t p = 0U; p < sid::eq::profiles; ++p) {
    const sid::eq::profile& listed = sid::eq::get(p);
    CHECK_MSG(std::memcmp(&listed, profiles[p], sizeof(sid::eq::profile)) == 0,
              "a profile of the list is not the one of its place");
    CHECK_MSG(&listed != profiles[p], "the list is a copy");
    CHECK_MSG(&listed == &sid::eq::get(p), "the list is one");
    CHECK_MSG(std::strcmp(sid::eq::name(p), names[p]) == 0, "a name of the list is not the one of its place");
    CHECK_EQ(sid::eq::find(names[p]), p);
    CHECK_EQ(sid::eq::find(sid::eq::name(p)), p);
  }

  // what the list does not have: flat, no name, no place
  CHECK(&sid::eq::get(sid::eq::profiles) == &sid::eq::get(0U));
  CHECK(&sid::eq::get(static_cast<std::size_t>(-1)) == &sid::eq::get(0U));
  CHECK_EQ(std::strlen(sid::eq::name(sid::eq::profiles)), 0U);
  CHECK_EQ(std::strlen(sid::eq::name(static_cast<std::size_t>(-1))), 0U);
  CHECK_EQ(sid::eq::find("roc"), sid::eq::profiles);
  CHECK_EQ(sid::eq::find("rocks"), sid::eq::profiles);
  CHECK_EQ(sid::eq::find("Rock"), sid::eq::profiles);
  CHECK_EQ(sid::eq::find(" rock"), sid::eq::profiles);
  CHECK_EQ(sid::eq::find(""), sid::eq::profiles);
  CHECK_EQ(sid::eq::find(nullptr), sid::eq::profiles);

  // a profile of the list sets what the profile of its name sets
  for (std::size_t p = 0U; p < sid::eq::profiles; ++p) {
    sid::equalizer listed(44100U);
    sid::equalizer named(44100U);
    listed.set(sid::eq::get(p));
    named.set(*profiles[p]);
    for (std::size_t b = 0U; b < sid::eq::bands; ++b) {
      CHECK_EQ(listed.band(b), named.band(b));
    }
    CHECK_EQ(listed.preamp(), named.preamp());
  }
}


// the preamp of a profile makes the room for what the profile lifts: no frequency is above 0 dB, and one is close to it
TEST_CASE(sid_equalizer_profiles)
{
  for (std::size_t p = 0U; p < profile_count; ++p) {
    sid::equalizer tone(44100U);
    tone.set(*profiles[p]);
    double highest = -100.0;
    for (double hz = 25.0; hz < 18000.0; hz *= 1.26) {
      const double gain = gain_at(tone, hz, 44100U);
      highest = (gain > highest) ? gain : highest;
    }
    CHECK_MSG(highest < 0.3, "a profile lifts above full scale");
    CHECK_MSG(highest > -1.0, "a profile is quieter than it must be");
  }
}


// every sample is the one the same filters give in floating point
TEST_CASE(sid_equalizer_model)
{
  static const std::uint32_t rates[] = { 8000U, 22050U, 44100U, 48000U };
  for (std::size_t r = 0U; r < (sizeof(rates) / sizeof(rates[0])); ++r) {
    for (std::size_t p = 0U; p < profile_count; ++p) {
      const sound in = noise(8000, 6000U, static_cast<std::uint32_t>((r * 100U) + p + 1U));
      sid::equalizer tone(rates[r]);
      tone.set(*profiles[p]);
      const sound out = through(tone, in);
      double gain[sid::eq::bands];
      double preamp = 0.0;
      gains_of(*profiles[p], gain, preamp);
      for (std::size_t channel = 0U; channel < 2U; ++channel) {
        const std::vector<double> expected = model(in, channel, rates[r], gain, preamp);
        double error = 0.0;
        double power = 0.0;
        double worst = 0.0;
        for (std::size_t i = 0U; i < expected.size(); ++i) {
          const double off = out[(i * 2U) + channel] - expected[i];
          error += off * off;
          power += expected[i] * expected[i];
          worst  = (std::fabs(off) > worst) ? std::fabs(off) : worst;
        }
        error = std::sqrt(error / static_cast<double>(expected.size()));
        power = std::sqrt(power / static_cast<double>(expected.size()));
        // the rounding of the output is 0.29 steps; the gains are right to 0.1 %
        CHECK_MSG(error < (0.4 + (power * 0.001)), "the sound is not the one of the model");
        CHECK_MSG(worst < (2.0 + (power * 0.01)), "a sample is far from the model");
      }
    }
  }
}


// quiet sound at the lowest band, where a filter in integers has the most to lose
TEST_CASE(sid_equalizer_quiet)
{
  static const std::uint32_t rates[] = { 22050U, 48000U };
  for (std::size_t r = 0U; r < (sizeof(rates) / sizeof(rates[0])); ++r) {
    for (std::size_t b = 0U; b < 2U; ++b) {
      for (std::int32_t db10 = -120; db10 <= 120; db10 += 240) {
        // a sine of -60 dBFS
        const sound in = sine(sid::equalizer::frequency(b), 32.8, rates[r], rates[r]);
        sid::equalizer tone(rates[r]);
        tone.set_band(b, db10);
        const sound out = through(tone, in);
        double gain[sid::eq::bands] = { 0.0 };
        gain[b] = db10 / 10.0;
        const std::vector<double> expected = model(in, 0U, rates[r], gain, 0.0);
        double error = 0.0;
        for (std::size_t i = 0U; i < expected.size(); ++i) {
          const double off = out[i * 2U] - expected[i];
          error += off * off;
        }
        error = std::sqrt(error / static_cast<double>(expected.size()));
        CHECK_MSG(error < 0.4, "noise of the filter at 63 or 125 Hz");
      }
    }
  }
}


// sound of full scale is clipped at full scale, not wrapped
TEST_CASE(sid_equalizer_clip)
{
  // the same sine, quiet and at full scale: what is clipped is 8 times the quiet one, cut at full scale
  const sound quiet = sine(1000.0, 4000.0, 44100U, 8000U);
  const sound loud  = sine(1000.0, 32000.0, 44100U, 8000U);
  sid::equalizer tone(44100U);
  tone.set_band(4U, 120);
  const sound small = through(tone, quiet);
  tone.clear();
  const sound large = through(tone, loud);
  int highest = 0;
  int lowest  = 0;
  bool same   = true;
  for (std::size_t i = 0U; i < large.size(); ++i) {
    int expected = small[i] * 8;
    expected = (expected > 32767) ? 32767 : ((expected < -32768) ? -32768 : expected);
    same     = same && (std::abs(large[i] - expected) <= 16);
    highest  = (large[i] > highest) ? large[i] : highest;
    lowest   = (large[i] < lowest)  ? large[i] : lowest;
  }
  CHECK(same);
  CHECK_EQ(highest, 32767);
  CHECK_EQ(lowest, -32768);

  // all bands and the preamp as high as they go, noise of full scale: the worst there is
  tone.set_preamp(120);
  for (std::size_t b = 0U; b < sid::eq::bands; ++b) {
    tone.set_band(b, 120);
  }
  const sound in  = noise(32768, 20000U);
  const sound out = through(tone, in);
  CHECK_EQ(out.size(), in.size());

  // and a square of full scale at the frequency of every band
  for (std::size_t b = 0U; b < sid::eq::bands; ++b) {
    sound square = sine(sid::equalizer::frequency(b), 32000.0, 44100U, 8000U);
    for (std::size_t i = 0U; i < square.size(); ++i) {
      square[i] = (square[i] >= 0) ? 32767 : -32768;
    }
    tone.clear();
    CHECK_EQ(through(tone, square).size(), square.size());
  }

  // a band limits what it puts out only where the next one has no room for it: lifts behind each other, a cut
  // and a lift in turn, at sample rates low and high, with a square of full scale at every band and noise of
  // full scale. A sum that does not fit into 32 bit is what the sanitizer of the CI stops at; here the sound
  // must stay as loud as it is: more than half of it at full scale where all is lifted
  static const std::uint32_t rates[]     = { 8000U, 22050U, 96000U };
  static const std::int32_t  gains[3][2] = { { 120, 120 }, { -120, 120 }, { 120, -120 } };
  for (std::size_t r = 0U; r < (sizeof(rates) / sizeof(rates[0])); ++r) {
    for (std::size_t g = 0U; g < 3U; ++g) {
      sid::equalizer lifted(rates[r]);
      lifted.set_preamp((g == 0U) ? 60 : 0);
      for (std::size_t b = 0U; b < sid::eq::bands; ++b) {
        lifted.set_band(b, gains[g][b & 1U]);
      }
      bool whole = true;
      for (std::size_t b = 0U; b <= sid::eq::bands; ++b) {
        sound loudest = noise(32768, 3000U, static_cast<std::uint32_t>(r + g + 1U));
        if (b < sid::eq::bands) {
          loudest = sine(sid::equalizer::frequency(b), 32000.0, rates[r], 3000U);
          for (std::size_t i = 0U; i < loudest.size(); ++i) {
            loudest[i] = (loudest[i] >= 0) ? 32767 : -32768;
          }
        }
        lifted.clear();
        const sound heard = through(lifted, loudest);
        std::size_t full = 0U;
        for (std::size_t i = 0U; i < heard.size(); ++i) {
          full += ((heard[i] == 32767) || (heard[i] == -32768)) ? 1U : 0U;
        }
        whole = whole && (heard.size() == loudest.size()) && ((g != 0U) || ((full * 2U) > heard.size()));
      }
      CHECK(whole);
    }
  }
}


// a change while the sound plays is made in steps: no click, and the new gain is there a moment later
TEST_CASE(sid_equalizer_glide)
{
  const std::uint32_t sample_rate = 44100U;
  const double        amplitude   = 6000.0;
  const sound in = sine(1000.0, amplitude, sample_rate, 44100U);
  sid::equalizer tone(sample_rate);
  sound out = in;
  tone.process(&out[0], 8000U);                 // flat
  tone.set_band(4U, 120);
  tone.process(&out[8000U * 2U], 640U);         // 20 steps of 0.2 dB
  tone.process(&out[8640U * 2U], 35460U);

  // the first frames are as they were, and after 20 steps the gain is 4 of the 12 dB
  CHECK(sound(out.begin(), out.begin() + 16000) == sound(in.begin(), in.begin() + 16000));
  const double early = 20.0 * std::log10(amplitude_of(out, 0U, 1000.0, sample_rate, 8320U, 8640U) / amplitude);
  CHECK(early > 1.5);
  CHECK(early < 4.5);

  // at the end it is 12 dB
  CHECK(near(20.0 * std::log10(amplitude_of(out, 0U, 1000.0, sample_rate, 30000U, 44100U) / amplitude), 12.0, 0.3));

  // the largest step between two samples is the one of the loud sine
  const double step_of_sine = amplitude * 3.981 * 2.0 * std::sin((pi * 1000.0) / sample_rate);
  int largest = 0;
  for (std::size_t i = 1U; i < (out.size() / 2U); ++i) {
    const int step = std::abs(out[i * 2U] - out[(i - 1U) * 2U]);
    largest = (step > largest) ? step : largest;
  }
  CHECK(largest < (step_of_sine * 1.05));

  // back to flat: when the gain is there, the frames are as they are again
  tone.set_band(4U, 0);
  sound back = in;
  tone.process(&back[0], 44100U);
  CHECK(sound(back.begin(), back.begin() + 64) != sound(in.begin(), in.begin() + 64));
  CHECK(sound(back.begin() + 20000, back.end()) == sound(in.begin() + 20000, in.end()));

  // a profile after another one, and the preamp, without a click as well
  tone.set(sid::eq::rock);
  tone.clear();
  out = in;
  tone.process(&out[0], 10000U);
  tone.set(sid::eq::piezo);
  tone.process(&out[10000U * 2U], 34100U);
  largest = 0;
  for (std::size_t i = 1U; i < (out.size() / 2U); ++i) {
    const int step = std::abs(out[i * 2U] - out[(i - 1U) * 2U]);
    largest = (step > largest) ? step : largest;
  }
  CHECK(largest < (amplitude * 2.0 * std::sin((pi * 1000.0) / sample_rate) * 1.05));
}


// silence after sound comes out as silence: nothing is left in the filters
TEST_CASE(sid_equalizer_silence)
{
  static const std::uint32_t rates[] = { 8000U, 48000U };
  for (std::size_t r = 0U; r < (sizeof(rates) / sizeof(rates[0])); ++r) {
    for (std::size_t p = 0U; p < profile_count; ++p) {
      sound in = noise(8000, rates[r] * 2U, static_cast<std::uint32_t>(p + 7U));
      // an offset as well: the lowest band holds what is left of it the longest
      for (std::size_t i = 0U; i < rates[r]; ++i) {
        in[i] = static_cast<std::int16_t>(in[i] + 3000);
      }
      for (std::size_t i = rates[r]; i < in.size(); ++i) {
        in[i] = 0;
      }
      sid::equalizer tone(rates[r]);
      tone.set(*profiles[p]);
      tone.set_preamp(0);
      const sound out = through(tone, in);
      // half a second after the end of the sound
      bool silent = true;
      for (std::size_t i = rates[r] + (rates[r] / 2U); i < out.size(); ++i) {
        silent = silent && (out[i] == 0);
      }
      CHECK_MSG(silent, "sound is left in the filters");
    }
  }
}


// process() in blocks of any size gives what render() gives
TEST_CASE(sid_equalizer_process)
{
  const sound in = noise(10000, 9000U);
  clip song(in);
  sid::equalizer around(22050U, song);
  around.set(sid::eq::jazz);
  const sound played = render_all(around);
  CHECK_EQ(played.size(), in.size());

  static const std::size_t blocks[] = { 1U, 7U, 32U, 33U, 100U, 1152U };
  for (std::size_t b = 0U; b < (sizeof(blocks) / sizeof(blocks[0])); ++b) {
    sid::equalizer tone(22050U);
    tone.set(sid::eq::jazz);
    CHECK(through(tone, in, blocks[b]) == played);
  }

  // the chunks of render() do not matter either
  clip again(in);
  sid::equalizer other(22050U, again);
  other.set(sid::eq::jazz);
  CHECK(render_all(other, 1000U) == played);
}


// an equalizer ends with its source; without a source it plays nothing
TEST_CASE(sid_equalizer_end)
{
  const sound in = noise(10000, 150U);
  clip song(in);
  sid::equalizer tone(22050U, song);
  tone.set(sid::eq::pop);
  std::int16_t chunk[64U * 2U];
  CHECK_EQ(tone.render(chunk, 64U), 64U);
  CHECK_EQ(tone.render(chunk, 64U), 64U);
  CHECK_EQ(tone.render(chunk, 64U), 22U);
  CHECK_EQ(tone.render(chunk, 64U), 0U);

  sid::equalizer alone(22050U);
  CHECK_EQ(alone.render(chunk, 64U), 0U);

  // no frames: nothing happens
  alone.process(chunk, 0U);
}


// the two channels do not know of each other
TEST_CASE(sid_equalizer_stereo)
{
  // sound on the left, silence on the right
  sound in = sine(250.0, 8000.0, 44100U, 8000U);
  for (std::size_t i = 0U; i < (in.size() / 2U); ++i) {
    in[(i * 2U) + 1U] = 0;
  }
  sid::equalizer tone(44100U);
  tone.set(sid::eq::dance);
  const sound out = through(tone, in);
  bool silent = true;
  for (std::size_t i = 0U; i < (out.size() / 2U); ++i) {
    silent = silent && (out[(i * 2U) + 1U] == 0);
  }
  CHECK(silent);
  CHECK(amplitude_of(out, 0U, 250.0, 44100U, 4000U, 8000U) > 1000.0);
}
