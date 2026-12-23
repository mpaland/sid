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
// \brief sid tests: the MP3 decoder mp3mote (ext/mp3mote.h)
//        Frames that are made here, so every bit of them is known: layer III frames with one line of the
//        spectrum per channel, for every sample rate, bit rate and channel mode. They show the pitch and the
//        level of the sound, the check sum, tags, bytes that are no frame, the end of a stream, a new stream.
//        The bit streams of the standard (test/vectors): the decoder gives the sound that is recorded in
//        vectors.h, in whatever pieces the bytes come and the frames are asked for. Then a file in memory
//        (parse, player, play_mp3) and thousands of damaged streams.
//        The decoder has one arithmetic for every processor: what passes here is what a microcontroller
//        computes.
//
///////////////////////////////////////////////////////////////////////////////

#include <cmath>
#include <cstdio>
#include <string>
#include <vector>

#include "sid/src/ext/mp3mote.h"

#include "memory_device.h"
#include "test.h"
#include "vectors/vectors.h"

// where the bit streams are: set by CMake
#ifndef SID_TEST_VECTORS
#define SID_TEST_VECTORS    "test/vectors"
#endif


namespace {

const double pi = 3.14159265358979323846;

typedef std::vector<std::uint8_t> bytes_type;

// what a decoder made of a stream
typedef struct tag_sound_type {
  std::vector<std::int16_t>   samples;      // L, R, L, R ... (only when they are kept)
  std::size_t                 frames;
  std::uint32_t               crc;          // CRC-32 of all samples
  bool                        fine;         // read() never gave more than was asked for, and the decoder went on
} sound_type;


// CRC-32 (the one of zip) of samples, the low byte of each first
std::uint32_t crc32(std::uint32_t crc, const std::int16_t* samples, std::size_t count)
{
  static std::uint32_t table[256];
  static bool          made = false;
  if (!made) {
    for (std::uint32_t i = 0U; i < 256U; ++i) {
      std::uint32_t c = i;
      for (int bit = 0; bit < 8; ++bit) {
        c = ((c & 1U) != 0U) ? ((c >> 1U) ^ 0xEDB88320UL) : (c >> 1U);
      }
      table[i] = c;
    }
    made = true;
  }
  crc = ~crc;
  for (std::size_t i = 0U; i < count; ++i) {
    const std::uint16_t v = static_cast<std::uint16_t>(samples[i]);
    crc = table[(crc ^ v) & 0xFFU] ^ (crc >> 8U);
    crc = table[(crc ^ (v >> 8U)) & 0xFFU] ^ (crc >> 8U);
  }
  return ~crc;
}


// working memory of a decoder with a fence on both sides: a write outside of the memory is seen
class arena
{
private:
  static const std::size_t    fence = 64U;
  std::vector<std::uint8_t>   bytes_;

public:
  arena()
    : bytes_(sid::mp3mote::ram_size + (2U * fence), 0xA5U)
  { }

  void* ram()
  { return &bytes_[fence]; }

  bool intact() const
  {
    for (std::size_t i = 0U; i < fence; ++i) {
      if ((bytes_[i] != 0xA5U) || (bytes_[fence + sid::mp3mote::ram_size + i] != 0xA5U)) {
        return false;
      }
    }
    return true;
  }
};


/**
 * Decode a stream
 * \param decoder The decoder
 * \param stream The bytes
 * \param piece Bytes that are given at once
 * \param block Frames that are asked for at once
 * \param keep Keep the samples
 * \param end Tell the decoder that the stream has ended
 */
sound_type decode(sid::mp3mote::decoder& decoder, const bytes_type& stream, std::size_t piece, std::size_t block, bool keep = false, bool end = true)
{
  sound_type sound = { std::vector<std::int16_t>(), 0U, 0U, true };
  std::vector<std::int16_t> pcm((block + 1U) * 2U);
  std::size_t at    = 0U;
  std::size_t idle  = 0U;
  bool        ended = false;
  for (;;) {
    pcm[block * 2U]        = 12345;       // behind what is asked for
    pcm[(block * 2U) + 1U] = -12345;
    const std::size_t n = decoder.read(pcm.data(), block);
    if ((n > block) || (pcm[block * 2U] != 12345) || (pcm[(block * 2U) + 1U] != -12345)) {
      sound.fine = false;
      break;
    }
    if (n != 0U) {
      sound.frames += n;
      sound.crc     = crc32(sound.crc, pcm.data(), n * 2U);
      if (keep) {
        sound.samples.insert(sound.samples.end(), pcm.begin(), pcm.begin() + static_cast<std::ptrdiff_t>(n * 2U));
      }
      idle = 0U;
      continue;
    }
    if (at < stream.size()) {
      const std::size_t left = stream.size() - at;
      const std::size_t want = (left < piece) ? left : piece;
      const std::size_t took = decoder.write(&stream[at], want);
      idle = (took != 0U) ? 0U : (idle + 1U);
      if ((took > want) || (idle > 1U)) {
        sound.fine = false;       // more than there is, or it takes no bytes and gives no sound
        break;
      }
      at += took;
      continue;
    }
    if (ended || !end) {
      break;
    }
    decoder.end();
    ended = true;
  }
  return sound;
}


// decode a stream with a decoder of its own
sound_type decode(const bytes_type& stream, std::size_t piece = 4096U, std::size_t block = sid::mp3mote::frames_max, bool keep = false, bool end = true)
{
  arena memory;
  sid::mp3mote::decoder decoder(memory.ram(), sid::mp3mote::ram_size);
  sound_type sound = decode(decoder, stream, piece, block, keep, end);
  sound.fine = sound.fine && decoder.ok() && memory.intact();
  return sound;
}


// a bit stream of test/vectors
bool load(const char* name, bytes_type& stream)
{
  const std::string path = std::string(SID_TEST_VECTORS) + "/" + name + ".bit";
  std::FILE* f = nullptr;
#if defined(_MSC_VER)
  if (fopen_s(&f, path.c_str(), "rb") != 0) {
    f = nullptr;
  }
#else
  f = std::fopen(path.c_str(), "rb");
#endif
  if (f == nullptr) {
    std::printf("cannot open %s\n  the bit streams are not in the repository: CMake fetches them, or tools/mp3_vectors.py\n", path.c_str());
    return false;
  }
  stream.clear();
  std::uint8_t block[4096];
  for (std::size_t n = std::fread(block, 1U, sizeof(block), f); n != 0U; n = std::fread(block, 1U, sizeof(block), f)) {
    stream.insert(stream.end(), block, block + n);
  }
  std::fclose(f);
  return true;
}


// makes frames of layer III with one line of the spectrum per channel that is not 0, written with Huffman
// table 1, so no music file is needed. Line k of the 576 is the sound between k and k + 1 times rate / 1152 Hz.
// The same line in every frame is a sine: it repeats with the 576 samples of a granule, so its frequency is
// the even one of the two, and a line of 1.0 (gain 210) is a sine of full scale
class maker
{
private:
  bytes_type    frame_;
  std::size_t   bit_;       // where put() writes

  void put(std::uint32_t value, std::uint32_t bits)
  {
    while (bits-- != 0U) {
      if (((value >> bits) & 1U) != 0U) {
        frame_[bit_ >> 3U] = static_cast<std::uint8_t>(frame_[bit_ >> 3U] | (0x80U >> (bit_ & 7U)));
      }
      ++bit_;
    }
  }

  // bits of the sound of a granule: zeros up to the pair with the line, the pair, the sign
  static std::uint32_t sound_bits(int line)
  { return (line < 0) ? 0U : ((static_cast<std::uint32_t>(line) / 2U) + (((line & 1) != 0) ? 3U : 2U) + 1U); }

public:
  std::uint32_t version;      // 1 = MPEG-1, 2 = MPEG-2, 3 = MPEG-2.5
  std::uint32_t layer;        // 3; 1 and 2 are frames the decoder does not decode
  std::uint32_t pitch;        // which of the 3 sample rates of the version: 0 .. 2
  std::uint32_t speed;        // which of the bit rates: 1 .. 14
  std::uint32_t mode;         // 0 = stereo, 1 = joint stereo, 2 = two channels, 3 = mono
  std::uint32_t joined;       // joint stereo: 1 = with intensity stereo, 2 = with sum and difference
  std::uint32_t before;       // bytes before the frame where its sound begins: they are in the frames before it
  std::uint32_t widths;       // right channel: the number that says how wide its scale factors are
  std::uint32_t factors;      // right channel: bits of its scale factors, which are all 0
  std::uint32_t gain;         // loudness, a step of 4 is the double: 210 = 1.0 in the units of the format
  bool          checked;      // with a check sum
  bool          wrong;        // the check sum is wrong
  bool          padded;       // a byte more
  bool          named;        // the frame with the name of the encoder: no sound

  maker()
    : frame_()
    , bit_(0U)
    , version(1U)
    , layer(3U)
    , pitch(0U)
    , speed(9U)
    , mode(3U)
    , joined(0U)
    , before(0U)
    , widths(0U)
    , factors(0U)
    , gain(190U)
    , checked(false)
    , wrong(false)
    , padded(false)
    , named(false)
  { }

  std::uint32_t rate() const
  {
    static const std::uint32_t rates[3][3] = { { 44100U, 48000U, 32000U }, { 22050U, 24000U, 16000U }, { 11025U, 12000U, 8000U } };
    return rates[version - 1U][pitch];
  }

  std::uint32_t kbps() const
  {
    static const std::uint32_t one[15] = { 0U, 32U, 40U, 48U, 56U, 64U, 80U, 96U, 112U, 128U, 160U, 192U, 224U, 256U, 320U };
    static const std::uint32_t two[15] = { 0U, 8U, 16U, 24U, 32U, 40U, 48U, 56U, 64U, 80U, 96U, 112U, 128U, 144U, 160U };
    return (version == 1U) ? one[speed] : two[speed];
  }

  // frames of sound in a frame of the stream
  std::uint32_t samples() const
  { return (version == 1U) ? 1152U : 576U; }

  // bytes of a frame
  std::uint32_t size() const
  { return ((((version == 1U) ? 144000U : 72000U) * kbps()) / rate()) + (padded ? 1U : 0U); }

  // width of a line [Hz]
  double line_hz() const
  { return rate() / 1152.0; }

  // the frequency of the sine of a line [Hz]
  double hz(int line) const
  { return static_cast<double>(line + (line & 1)) * line_hz(); }

  // what the samples of the sine of a line are (root mean square)
  double rms() const
  { return (32768.0 / std::sqrt(2.0)) * std::pow(2.0, (static_cast<double>(gain) - 210.0) / 4.0); }

  /**
   * Add a frame to a stream
   * \param stream The stream
   * \param left Line of the spectrum of the left channel (of the one channel of mono), 0 .. 575; -1: silence
   * \param right Line of the right channel
   */
  void add(bytes_type& stream, int left, int right = -1)
  {
    const std::uint32_t channels = (mode == 3U) ? 1U : 2U;
    const std::uint32_t granules = (version == 1U) ? 2U : 1U;
    const std::uint32_t side     = (version == 1U) ? ((channels == 1U) ? 17U : 32U) : ((channels == 1U) ? 9U : 17U);
    static const std::uint8_t ids[3] = { 3U, 2U, 0U };
    frame_.assign(size(), 0U);
    frame_[0] = 0xFFU;
    frame_[1] = static_cast<std::uint8_t>(0xE0U | (ids[version - 1U] << 3U) | ((4U - layer) << 1U) | (checked ? 0U : 1U));
    frame_[2] = static_cast<std::uint8_t>((speed << 4U) | (pitch << 2U) | (padded ? 2U : 0U));
    frame_[3] = static_cast<std::uint8_t>((mode << 6U) | (joined << 4U));
    const std::size_t begin = 4U + (checked ? 2U : 0U);
    bit_ = begin * 8U;
    // the side info: where the sound begins; private bits, and no scale factors are shared
    if (version == 1U) {
      put(before, 9U);
      put(0U, ((channels == 1U) ? 5U : 3U) + (4U * channels));
    }
    else {
      put(before, 8U);
      put(0U, channels);
    }
    for (std::uint32_t g = 0U; g < granules; ++g) {
      for (std::uint32_t c = 0U; c < channels; ++c) {
        const int line = named ? -1 : ((c == 0U) ? left : right);
        put(sound_bits(line) + ((c == 1U) ? factors : 0U), 12U);
        put((line < 0) ? 0U : ((static_cast<std::uint32_t>(line) / 2U) + 1U), 9U);      // pairs of values
        put(gain, 8U);
        put((c == 1U) ? widths : 0U, (version == 1U) ? 4U : 9U);      // no scale factors, or those of 'factors'
        put(0U, 1U);                              // long blocks
        put(1U, 5U);                              // table 1 in all regions
        put(1U, 5U);
        put(1U, 5U);
        put(7U, 4U);
        put(7U, 3U);
        put(0U, (version == 1U) ? 3U : 2U);
      }
    }
    if (checked) {
      // CRC-16 of the last two bytes of the head and of the side info
      std::uint32_t crc = 0xFFFFU;
      for (std::size_t i = 2U; i < (begin + side); ++i) {
        if ((i == 4U) || (i == 5U)) {
          continue;
        }
        for (std::uint32_t bit = 0U; bit < 8U; ++bit) {
          const std::uint32_t in = (static_cast<std::uint32_t>(frame_[i]) >> (7U - bit)) & 1U;
          crc = ((((crc >> 15U) ^ in) & 1U) != 0U) ? (((crc << 1U) ^ 0x8005U) & 0xFFFFU) : ((crc << 1U) & 0xFFFFU);
        }
      }
      crc ^= wrong ? 0x0100U : 0U;
      frame_[4] = static_cast<std::uint8_t>(crc >> 8U);
      frame_[5] = static_cast<std::uint8_t>(crc);
    }
    // the sound
    bit_ = (begin + side) * 8U;
    if (named) {
      frame_[begin + side]      = 'I';
      frame_[begin + side + 1U] = 'n';
      frame_[begin + side + 2U] = 'f';
      frame_[begin + side + 3U] = 'o';
    }
    for (std::uint32_t g = 0U; (g < granules) && !named; ++g) {
      for (std::uint32_t c = 0U; c < channels; ++c) {
        const int line = (c == 0U) ? left : right;
        bit_ += (c == 1U) ? factors : 0U;         // scale factors: zeros
        if (line >= 0) {
          for (int i = 0; i < (line / 2); ++i) {
            put(1U, 1U);                          // 0, 0
          }
          put(1U, ((line & 1) != 0) ? 3U : 2U);   // 0, 1 or 1, 0
          put(0U, 1U);                            // plus
        }
      }
    }
    stream.insert(stream.end(), frame_.begin(), frame_.end());
  }

  // add a number of frames of a tone
  void add(bytes_type& stream, int left, int right, std::uint32_t frames)
  {
    for (std::uint32_t i = 0U; i < frames; ++i) {
      add(stream, left, right);
    }
  }
};


// what a tone is: where its power is and how much of it
typedef struct tag_tone_type {
  double hz;        // the frequency with the most power
  double share;     // share of the power that is at this frequency: 1.0 = nothing else sounds
  double rms;       // of the samples
} tone_type;

/**
 * Measure a channel of a sound in its middle
 * \param sound The sound
 * \param channel 0 = left, 1 = right
 * \param rate Its sample rate [Hz]
 * \param near Where the tone is looked for: 4 lines to both sides of it [Hz]
 * \param line Width of a line of the decoder [Hz]
 */
tone_type measure(const sound_type& sound, std::size_t channel, std::uint32_t rate, double near, double line)
{
  tone_type tone = { 0.0, 0.0, 0.0 };
  const std::size_t count = 7U * 576U;      // whole periods of the sine of a line
  if (sound.frames < (count + 2304U)) {
    return tone;                            // too short: the begin of a sound is not the sine yet
  }
  // the samples with a window of Hann
  std::vector<double> x(count);
  const std::size_t begin = (sound.frames - count) / 2U;
  double power = 0.0;
  double plain = 0.0;
  for (std::size_t i = 0U; i < count; ++i) {
    const double v = sound.samples[((begin + i) * 2U) + channel];
    x[i]   = v * (0.5 - (0.5 * std::cos((2.0 * pi * (static_cast<double>(i) + 0.5)) / static_cast<double>(count))));
    power += x[i] * x[i];
    plain += v * v;
  }
  tone.rms = std::sqrt(plain / static_cast<double>(count));
  // the power at the frequencies around the place, a tenth of a line apart
  double best = 0.0;
  for (int step = -40; step <= 40; ++step) {
    const double hz = near + (static_cast<double>(step) * line * 0.1);
    if (hz <= 0.0) {
      continue;
    }
    double re = 0.0;
    double im = 0.0;
    for (std::size_t i = 0U; i < count; ++i) {
      const double angle = (2.0 * pi * hz * static_cast<double>(i)) / rate;
      re += x[i] * std::cos(angle);
      im += x[i] * std::sin(angle);
    }
    const double here = (re * re) + (im * im);
    if (here > best) {
      best    = here;
      tone.hz = hz;
    }
  }
  // a tone of one frequency has all its power there: with the window w that is |X|^2 = power (sum w)^2 / (2 sum w^2)
  const double sum     = 0.5 * static_cast<double>(count);
  const double squares = 0.375 * static_cast<double>(count);
  tone.share = (power > 0.0) ? ((2.0 * best * squares) / (sum * sum * power)) : 0.0;
  return tone;
}

// a channel of a sound is the sine of a line of the maker
bool is_tone(const sound_type& sound, std::size_t channel, const maker& make, int line)
{
  const tone_type tone = measure(sound, channel, make.rate(), make.hz(line), make.line_hz());
  const bool ok = (std::fabs(tone.hz - make.hz(line)) <= (0.11 * make.line_hz())) && (tone.share >= 0.99) &&
                  (std::fabs((tone.rms / make.rms()) - 1.0) <= 0.01);
  if (!ok) {
    std::printf("  line %d: %.1f Hz (%.1f Hz), share %.4f, rms %.2f (%.2f)\n", line, tone.hz, make.hz(line), tone.share, tone.rms, make.rms());
  }
  return ok;
}


// a channel of a sound is silent: every sample is 0
bool is_silent(const sound_type& sound, std::size_t channel)
{
  for (std::size_t i = channel; i < sound.samples.size(); i += 2U) {
    if (sound.samples[i] != 0) {
      return false;
    }
  }
  return true;
}


// both channels of a sound are the same
bool is_mono(const sound_type& sound)
{
  for (std::size_t i = 0U; i < sound.samples.size(); i += 2U) {
    if (sound.samples[i] != sound.samples[i + 1U]) {
      return false;
    }
  }
  return true;
}


// a vector by its name
const vectors::vector_type* find(const char* name)
{
  for (std::size_t i = 0U; i < vectors::count; ++i) {
    if (std::string(vectors::list[i].name) == name) {
      return &vectors::list[i];
    }
  }
  return nullptr;
}


// numbers that are the same in every run
std::uint32_t dice_state = 1U;

std::uint32_t dice(std::uint32_t sides)
{
  dice_state = (dice_state * 1664525UL) + 1013904223UL;
  return (dice_state >> 8U) % sides;
}

} // namespace


TEST_CASE(mp3_memory)
{
  CHECK(sid::mp3mote::ram_size <= 13500U);
  CHECK_EQ(sid::mp3mote::frames_max, 1152U);

  maker make;
  bytes_type stream;
  make.add(stream, 20, -1, 4U);
  const sound_type whole = decode(stream);
  CHECK(whole.fine);
  CHECK_EQ(whole.frames, 4U * 1152U);

  // too little memory, or none: nothing is decoded and nothing is written
  arena memory;
  std::int16_t pcm[64] = { 0 };
  {
    sid::mp3mote::decoder small(memory.ram(), sid::mp3mote::ram_size - 8U);
    CHECK(!small.ok());
    CHECK_EQ(small.write(stream.data(), stream.size()), 0U);
    CHECK_EQ(small.read(pcm, 32U), 0U);
    small.end();
    small.reset();
    CHECK_EQ(small.rate(), 0U);
    CHECK_EQ(small.channels(), 0U);
    CHECK_EQ(small.kbps(), 0U);
    CHECK_EQ(small.skipped(), 0U);
  }
  {
    sid::mp3mote::decoder none(nullptr, sid::mp3mote::ram_size);
    CHECK(!none.ok());
    CHECK_EQ(none.write(stream.data(), stream.size()), 0U);
    CHECK_EQ(none.read(pcm, 32U), 0U);
  }
  CHECK(memory.intact());

  // no bytes
  {
    sid::mp3mote::decoder decoder(memory.ram(), sid::mp3mote::ram_size);
    CHECK(decoder.ok());
    CHECK_EQ(decoder.write(nullptr, 100U), 0U);
    CHECK_EQ(decoder.write(stream.data(), 0U), 0U);
    CHECK_EQ(decoder.read(pcm, 32U), 0U);
    CHECK_EQ(decoder.rate(), 0U);
    CHECK_EQ(decoder.channels(), 0U);
  }

  // memory at any address: the decoder begins at the next address it can use
  for (std::size_t shift = 0U; shift < 4U; ++shift) {
    std::vector<std::uint8_t> bytes(sid::mp3mote::ram_size + 8U);
    sid::mp3mote::decoder decoder(&bytes[shift], sid::mp3mote::ram_size);
    CHECK(decoder.ok());
    const sound_type sound = decode(decoder, stream, 4096U, 1152U);
    CHECK(sound.fine);
    CHECK_EQ(sound.frames, whole.frames);
    CHECK_EQ(sound.crc, whole.crc);
  }
}


TEST_CASE(mp3_tone)
{
  // a line in the lowest subband, at the edges of subbands, in the high ones
  const int lines[] = { 1, 5, 17, 18, 26, 60, 115, 300, 400 };
  for (std::size_t i = 0U; i < (sizeof(lines) / sizeof(lines[0])); ++i) {
    maker make;
    bytes_type stream;
    make.add(stream, lines[i], -1, 12U);
    arena memory;
    sid::mp3mote::decoder decoder(memory.ram(), sid::mp3mote::ram_size);
    const sound_type sound = decode(decoder, stream, 4096U, 1152U, true);
    CHECK(sound.fine);
    CHECK_EQ(sound.frames, 12U * 1152U);
    CHECK_EQ(decoder.rate(), 44100U);
    CHECK_EQ(decoder.kbps(), 128U);
    CHECK_EQ(decoder.channels(), 1U);
    CHECK_EQ(decoder.skipped(), 0U);
    CHECK(is_tone(sound, 0U, make, lines[i]));
    CHECK(is_mono(sound));
    CHECK(memory.intact());
  }
}


TEST_CASE(mp3_level)
{
  // 4 steps of the gain are the double; 210 is full scale
  for (std::uint32_t gain = 162U; gain <= 206U; gain += 4U) {
    maker make;
    make.gain = gain;
    bytes_type stream;
    make.add(stream, 20, -1, 12U);
    const sound_type sound = decode(stream, 4096U, 1152U, true);
    CHECK(sound.fine);
    CHECK(is_tone(sound, 0U, make, 20));
  }

  // louder than full scale: the samples stay at the limits, they do not wrap around
  maker make;
  make.gain = 222U;
  bytes_type stream;
  make.add(stream, 20, -1, 12U);
  const sound_type sound = decode(stream, 4096U, 1152U, true);
  CHECK(sound.fine);
  std::size_t top    = 0U;
  std::size_t bottom = 0U;
  std::size_t jumps  = 0U;
  for (std::size_t i = 4096U; (i + 2U) < sound.samples.size(); i += 2U) {
    top    += (sound.samples[i] == 32767)  ? 1U : 0U;
    bottom += (sound.samples[i] == -32768) ? 1U : 0U;
    jumps  += (std::abs(static_cast<int>(sound.samples[i + 2U]) - static_cast<int>(sound.samples[i])) > 40000) ? 1U : 0U;
  }
  CHECK(top > 1000U);
  CHECK(bottom > 1000U);
  CHECK_EQ(jumps, 0U);
}


TEST_CASE(mp3_sample_rates)
{
  // MPEG-1: 44100, 48000, 32000 Hz, MPEG-2: the half of them, MPEG-2.5: the quarter
  const std::uint32_t rates[3][3] = { { 44100U, 48000U, 32000U }, { 22050U, 24000U, 16000U }, { 11025U, 12000U, 8000U } };
  for (std::uint32_t version = 1U; version <= 3U; ++version) {
    for (std::uint32_t pitch = 0U; pitch < 3U; ++pitch) {
      for (std::uint32_t mode = 0U; mode <= 3U; mode += 3U) {
        maker make;
        make.version = version;
        make.pitch   = pitch;
        make.mode    = mode;
        make.speed   = 8U;
        bytes_type stream;
        make.add(stream, 40, (mode == 3U) ? -1 : 71, 14U);
        arena memory;
        sid::mp3mote::decoder decoder(memory.ram(), sid::mp3mote::ram_size);
        const sound_type sound = decode(decoder, stream, 4096U, 1152U, true);
        CHECK(sound.fine);
        CHECK_EQ(make.rate(), rates[version - 1U][pitch]);
        CHECK_EQ(decoder.rate(), rates[version - 1U][pitch]);
        CHECK_EQ(decoder.channels(), (mode == 3U) ? 1U : 2U);
        CHECK_EQ(sound.frames, 14U * ((version == 1U) ? 1152U : 576U));
        CHECK_EQ(decoder.skipped(), 0U);
        CHECK(is_tone(sound, 0U, make, 40));
        CHECK(is_tone(sound, 1U, make, (mode == 3U) ? 40 : 71));
      }
    }
  }
}


TEST_CASE(mp3_bit_rates)
{
  const std::uint32_t one[15] = { 0U, 32U, 40U, 48U, 56U, 64U, 80U, 96U, 112U, 128U, 160U, 192U, 224U, 256U, 320U };
  const std::uint32_t two[15] = { 0U, 8U, 16U, 24U, 32U, 40U, 48U, 56U, 64U, 80U, 96U, 112U, 128U, 144U, 160U };
  for (std::uint32_t version = 1U; version <= 3U; ++version) {
    for (std::uint32_t pitch = 0U; pitch < 3U; ++pitch) {
      for (std::uint32_t speed = 1U; speed <= 14U; ++speed) {
        maker make;
        make.version = version;
        make.pitch   = pitch;
        make.speed   = speed;
        bytes_type stream;
        make.add(stream, 10, -1, 8U);
        arena memory;
        sid::mp3mote::decoder decoder(memory.ram(), sid::mp3mote::ram_size);
        const sound_type sound = decode(decoder, stream, 4096U, 1152U);
        CHECK(sound.fine);
        CHECK_EQ(decoder.kbps(), (version == 1U) ? one[speed] : two[speed]);
        CHECK_EQ(sound.frames, 8U * make.samples());
        CHECK_EQ(decoder.skipped(), 0U);
      }
    }
  }

  // a stream whose frames have different bit rates, and frames with a byte more (44100 Hz needs them)
  maker make;
  bytes_type stream;
  for (std::uint32_t i = 0U; i < 40U; ++i) {
    make.speed  = 1U + ((i * 5U) % 14U);
    make.padded = (i % 3U) == 1U;
    make.add(stream, 20);
  }
  arena memory;
  sid::mp3mote::decoder decoder(memory.ram(), sid::mp3mote::ram_size);
  const sound_type sound = decode(decoder, stream, 4096U, 1152U, true);
  CHECK(sound.fine);
  CHECK_EQ(sound.frames, 40U * 1152U);
  CHECK_EQ(decoder.skipped(), 0U);
  CHECK(is_tone(sound, 0U, make, 20));
}


TEST_CASE(mp3_stereo)
{
  // 0 = stereo, 1 = joint stereo (with nothing joined), 2 = two channels: the same sound
  std::uint32_t crc = 0U;
  for (std::uint32_t mode = 0U; mode < 3U; ++mode) {
    maker make;
    make.mode = mode;
    bytes_type stream;
    make.add(stream, 30, 91, 12U);
    arena memory;
    sid::mp3mote::decoder decoder(memory.ram(), sid::mp3mote::ram_size);
    const sound_type sound = decode(decoder, stream, 4096U, 1152U, true);
    CHECK(sound.fine);
    CHECK_EQ(sound.frames, 12U * 1152U);
    CHECK_EQ(decoder.channels(), 2U);
    CHECK(is_tone(sound, 0U, make, 30));
    CHECK(is_tone(sound, 1U, make, 91));
    CHECK(!is_mono(sound));
    crc = (mode == 0U) ? sound.crc : crc;
    CHECK_EQ(sound.crc, crc);
  }

  // one channel only: the other one is silent
  for (std::uint32_t side = 0U; side < 2U; ++side) {
    maker make;
    make.mode = 0U;
    bytes_type stream;
    make.add(stream, (side == 0U) ? 30 : -1, (side == 0U) ? -1 : 30, 12U);
    const sound_type sound = decode(stream, 4096U, 1152U, true);
    CHECK(sound.fine);
    CHECK(is_tone(sound, side, make, 30));
    CHECK(is_silent(sound, 1U - side));
  }

  // no sound at all
  maker make;
  bytes_type stream;
  make.add(stream, -1, -1, 6U);
  const sound_type sound = decode(stream, 4096U, 1152U, true);
  CHECK_EQ(sound.frames, 6U * 1152U);
  CHECK(is_silent(sound, 0U));
  CHECK(is_silent(sound, 1U));

  // MPEG-2 with intensity stereo: the number that says how wide the scale factors are has another meaning for
  // the right channel. 500 and more make the high bands of a channel louder (preflag), but not of this one
  for (std::uint32_t version = 2U; version <= 3U; ++version) {
    maker joint;
    joint.version = version;
    joint.mode    = 1U;
    joint.joined  = 1U;
    joint.widths  = 500U;
    joint.factors = 16U;        // 8 bands with 2 bits, the others with none
    bytes_type lines;
    joint.add(lines, 100, 100, 24U);
    const sound_type both = decode(lines, 4096U, 576U, true);
    CHECK(both.fine);
    CHECK_EQ(both.frames, 24U * 576U);
    CHECK(is_tone(both, 0U, joint, 100));
    CHECK(is_tone(both, 1U, joint, 100));
  }
}


TEST_CASE(mp3_channels)
{
  // a stream can change between mono and stereo. The right channel is silent here behind the first frames: when
  // the stream is stereo again, nothing of what the right channel played before the mono frames is heard
  maker make;
  bytes_type stream;
  make.mode = 0U;
  make.add(stream, -1, 30, 6U);
  make.mode = 3U;
  make.add(stream, -1, -1, 40U);
  make.mode = 0U;
  make.add(stream, -1, -1, 6U);
  for (std::size_t block = 1U; block <= 1152U; block *= 1152U) {
    arena memory;
    sid::mp3mote::decoder decoder(memory.ram(), sid::mp3mote::ram_size);
    const sound_type sound = decode(decoder, stream, 4096U, block, true);
    CHECK(sound.fine);
    CHECK_EQ(sound.frames, 52U * 1152U);
    CHECK_EQ(decoder.channels(), 2U);
    bool loud  = false;
    bool quiet = true;
    for (std::size_t i = 0U; i < sound.samples.size(); ++i) {
      if (sound.samples[i] != 0) {
        loud  = loud  || (i < (6U * 1152U * 2U));
        quiet = quiet && (i < (8U * 1152U * 2U));
      }
    }
    CHECK(loud);
    CHECK(quiet);
  }

  // mono, then stereo: both channels sound, each with its own tone
  bytes_type tones;
  make.mode = 3U;
  make.add(tones, 20, -1, 4U);
  make.mode = 0U;
  make.add(tones, 30, 91, 24U);
  const sound_type sound = decode(tones, 4096U, 1152U, true);
  CHECK(sound.fine);
  CHECK_EQ(sound.frames, 28U * 1152U);
  CHECK(is_tone(sound, 0U, make, 30));
  CHECK(is_tone(sound, 1U, make, 91));
}


TEST_CASE(mp3_check_sum)
{
  // frames with a check sum: the same sound
  maker make;
  bytes_type plain;
  make.add(plain, 20, -1, 10U);
  const sound_type expected = decode(plain);
  for (std::uint32_t version = 1U; version <= 3U; ++version) {
    for (std::uint32_t mode = 0U; mode <= 3U; mode += 3U) {
      maker sum;
      sum.version = version;
      sum.mode    = mode;
      sum.checked = true;
      bytes_type stream;
      sum.add(stream, 20, 20, (version == 1U) ? 10U : 20U);
      arena memory;
      sid::mp3mote::decoder decoder(memory.ram(), sid::mp3mote::ram_size);
      const sound_type sound = decode(decoder, stream, 4096U, 1152U, true);
      CHECK(sound.fine);
      CHECK_EQ(sound.frames, 10U * 1152U);
      CHECK_EQ(decoder.skipped(), 0U);
      CHECK(is_tone(sound, 0U, sum, 20));
      if ((version == 1U) && (mode == 3U)) {
        CHECK_EQ(sound.crc, expected.crc);
      }
    }
  }

  // a frame in the stream with a wrong check sum is not played
  {
    maker sum;
    sum.checked = true;
    bytes_type stream;
    sum.add(stream, 20, -1, 4U);
    sum.wrong = true;
    sum.add(stream, 20);
    sum.wrong = false;
    sum.add(stream, 20, -1, 5U);
    arena memory;
    sid::mp3mote::decoder decoder(memory.ram(), sid::mp3mote::ram_size);
    const sound_type sound = decode(decoder, stream, 4096U, 1152U);
    CHECK(sound.fine);
    CHECK_EQ(sound.frames, 9U * 1152U);
    CHECK_EQ(decoder.skipped(), 0U);
  }

  // the first frame with a wrong check sum is no frame
  {
    maker sum;
    sum.checked = true;
    sum.wrong   = true;
    bytes_type stream;
    sum.add(stream, 20);
    sum.wrong = false;
    sum.add(stream, 20, -1, 9U);
    arena memory;
    sid::mp3mote::decoder decoder(memory.ram(), sid::mp3mote::ram_size);
    const sound_type sound = decode(decoder, stream, 4096U, 1152U);
    CHECK(sound.fine);
    CHECK_EQ(sound.frames, 9U * 1152U);
    CHECK_EQ(decoder.skipped(), sum.size());
  }
}


TEST_CASE(mp3_tags)
{
  maker make;
  bytes_type frames;
  make.add(frames, 20, -1, 8U);
  const sound_type expected = decode(frames);
  CHECK_EQ(expected.frames, 8U * 1152U);

  // an ID3 tag at the begin is passed over, whatever is in it; its bytes are not counted
  for (std::uint32_t kind = 0U; kind < 4U; ++kind) {
    const std::uint32_t length = (kind == 0U) ? 0U : ((kind == 1U) ? 300U : ((kind == 2U) ? 70000U : 1048576UL));     // the last one: the largest
    bytes_type stream;
    stream.push_back('I');
    stream.push_back('D');
    stream.push_back('3');
    stream.push_back(4U);
    stream.push_back(0U);
    stream.push_back((kind == 2U) ? 0x10U : 0U);      // with a footer of 10 bytes
    stream.push_back(static_cast<std::uint8_t>((length >> 21U) & 0x7FU));
    stream.push_back(static_cast<std::uint8_t>((length >> 14U) & 0x7FU));
    stream.push_back(static_cast<std::uint8_t>((length >> 7U) & 0x7FU));
    stream.push_back(static_cast<std::uint8_t>(length & 0x7FU));
    for (std::uint32_t i = 0U; i < (length + ((kind == 2U) ? 10U : 0U)); ++i) {
      stream.push_back(((i % 5U) == 0U) ? 0xFFU : 0xFBU);       // what looks like the heads of frames
    }
    stream.insert(stream.end(), frames.begin(), frames.end());
    for (std::size_t piece = (kind == 3U) ? 1000U : 1U; piece <= 1000U; piece *= 10U) {
      arena memory;
      sid::mp3mote::decoder decoder(memory.ram(), sid::mp3mote::ram_size);
      const sound_type sound = decode(decoder, stream, piece, 1152U);
      CHECK(sound.fine);
      CHECK_EQ(sound.frames, expected.frames);
      CHECK_EQ(sound.crc, expected.crc);
      CHECK_EQ(decoder.skipped(), 0U);
    }
  }

  // a tag that says it is larger than 1 MB is no tag: a size that is wrong (it can be 256 MB) would make the
  // stream silent that long. Its 10 bytes are bytes that are no frame, the frames behind them are played
  for (std::uint32_t kind = 0U; kind < 2U; ++kind) {
    const std::uint8_t head[10] = { 'I', 'D', '3', 4U, 0U, 0U, static_cast<std::uint8_t>((kind == 0U) ? 0x7FU : 0U),
                                    static_cast<std::uint8_t>((kind == 0U) ? 0x7FU : 0x40U), static_cast<std::uint8_t>((kind == 0U) ? 0x7FU : 0U),
                                    static_cast<std::uint8_t>((kind == 0U) ? 0x7FU : 1U) };      // 256 MB, and 1 MB and a byte
    bytes_type stream(head, head + 10);
    stream.insert(stream.end(), frames.begin(), frames.end());
    for (std::size_t piece = 1U; piece <= 1000U; piece *= 10U) {
      arena memory;
      sid::mp3mote::decoder decoder(memory.ram(), sid::mp3mote::ram_size);
      const sound_type sound = decode(decoder, stream, piece, 1152U);
      CHECK(sound.fine);
      CHECK_EQ(sound.frames, expected.frames);
      CHECK_EQ(sound.crc, expected.crc);
      CHECK_EQ(decoder.skipped(), 10U);
    }
  }

  // the first frame of a file can be the one with the name of the encoder: it has no sound
  {
    maker name;
    name.named = true;
    bytes_type stream;
    name.add(stream, -1);
    stream.insert(stream.end(), frames.begin(), frames.end());
    arena memory;
    sid::mp3mote::decoder decoder(memory.ram(), sid::mp3mote::ram_size);
    const sound_type sound = decode(decoder, stream, 4096U, 1152U);
    CHECK(sound.fine);
    CHECK_EQ(sound.frames, expected.frames);
    CHECK_EQ(sound.crc, expected.crc);
    CHECK_EQ(decoder.skipped(), 0U);
  }

  // a tag at the end of a file: the last frame is played without end(), the tag is no sound
  for (std::uint32_t kind = 0U; kind < 2U; ++kind) {
    bytes_type stream(frames);
    const char* word = (kind == 0U) ? "TAG" : "APETAGEX";
    for (std::size_t i = 0U; word[i] != '\0'; ++i) {
      stream.push_back(static_cast<std::uint8_t>(word[i]));
    }
    for (std::uint32_t i = 0U; i < 120U; ++i) {
      stream.push_back(static_cast<std::uint8_t>('a' + (i % 26U)));
    }
    arena memory;
    sid::mp3mote::decoder decoder(memory.ram(), sid::mp3mote::ram_size);
    const sound_type sound = decode(decoder, stream, 4096U, 1152U, false, false);
    CHECK(sound.fine);
    CHECK_EQ(sound.frames, expected.frames);
    CHECK_EQ(sound.crc, expected.crc);
    CHECK_EQ(decoder.skipped(), stream.size() - frames.size());
  }
}


TEST_CASE(mp3_no_frames)
{
  // bytes that are no frame are passed over and counted: before the frames, between them, behind them
  maker make;
  bytes_type frames;
  make.add(frames, 20, -1, 6U);
  bytes_type stream;
  for (std::uint32_t i = 0U; i < 1000U; ++i) {
    stream.push_back(static_cast<std::uint8_t>(i % 251U));
  }
  stream.insert(stream.end(), frames.begin(), frames.end());
  for (std::uint32_t i = 0U; i < 500U; ++i) {
    stream.push_back(static_cast<std::uint8_t>(i % 199U));
  }
  stream.insert(stream.end(), frames.begin(), frames.end());
  for (std::uint32_t i = 0U; i < 77U; ++i) {
    stream.push_back(0x55U);
  }
  for (std::size_t piece = 1U; piece <= 10000U; piece *= 100U) {
    arena memory;
    sid::mp3mote::decoder decoder(memory.ram(), sid::mp3mote::ram_size);
    const sound_type sound = decode(decoder, stream, piece, 1152U);
    CHECK(sound.fine);
    CHECK_EQ(sound.frames, 12U * 1152U);
    CHECK_EQ(decoder.skipped(), 1577U);
  }

  // what the decoder does not decode: the other layers, a version, a sample rate and a bit rate that do not
  // exist, the free format (no bit rate in the head)
  const std::uint8_t masks[7][3] = {
    //  byte, bits, value
    { 1U, 0x06U, 0x06U },     // layer I
    { 1U, 0x06U, 0x04U },     // layer II
    { 1U, 0x06U, 0x00U },     // no layer
    { 1U, 0x18U, 0x08U },     // no version
    { 2U, 0x0CU, 0x0CU },     // no sample rate
    { 2U, 0xF0U, 0xF0U },     // no bit rate
    { 2U, 0xF0U, 0x00U }      // free format
  };
  for (std::size_t kind = 0U; kind < 7U; ++kind) {
    bytes_type other(frames);
    for (std::size_t at = 0U; at < other.size(); at += make.size()) {
      other[at + masks[kind][0]] = static_cast<std::uint8_t>((other[at + masks[kind][0]] & ~masks[kind][1]) | masks[kind][2]);
    }
    arena memory;
    sid::mp3mote::decoder decoder(memory.ram(), sid::mp3mote::ram_size);
    const sound_type sound = decode(decoder, other, 4096U, 1152U);
    CHECK(sound.fine);
    CHECK_EQ(sound.frames, 0U);
    CHECK_EQ(decoder.skipped(), other.size());
    CHECK_EQ(decoder.rate(), 0U);
  }
}


TEST_CASE(mp3_end)
{
  maker make;
  // the first frame of a stream is played when the head of the next one is seen: that shows that it is a frame.
  // The frames behind it are played as they come. A stream of one frame is played when it is ended
  for (std::uint32_t count = 1U; count <= 3U; ++count) {
    bytes_type stream;
    make.add(stream, 20, -1, count);
    CHECK_EQ(decode(stream, 4096U, 1152U, false, false).frames, (count == 1U) ? 0U : (count * 1152U));
    CHECK_EQ(decode(stream, 4096U, 1152U, false, true).frames, count * 1152U);
    CHECK_EQ(decode(stream, 1U, 1U, false, true).frames, count * 1152U);
  }

  // a last frame that is not complete is not played
  bytes_type stream;
  make.add(stream, 20, -1, 4U);
  for (std::size_t cut = 1U; cut < make.size(); cut += 50U) {
    bytes_type part(stream.begin(), stream.end() - static_cast<std::ptrdiff_t>(cut));
    const sound_type sound = decode(part);
    CHECK(sound.fine);
    CHECK_EQ(sound.frames, 3U * 1152U);
  }

  // streams of a few bytes, and end() at any time
  for (std::size_t size = 0U; size < 24U; ++size) {
    bytes_type part(stream.begin(), stream.begin() + static_cast<std::ptrdiff_t>(size));
    arena memory;
    sid::mp3mote::decoder decoder(memory.ram(), sid::mp3mote::ram_size);
    decoder.end();
    const sound_type sound = decode(decoder, part, 4096U, 1152U);
    decoder.end();
    decoder.end();
    std::int16_t pcm[64];
    CHECK_EQ(decoder.read(pcm, 32U), 0U);
    CHECK(sound.fine);
    CHECK_EQ(sound.frames, 0U);
    CHECK(memory.intact());
  }

  // bytes that are given behind end() are a new stream, as with a new decoder: nothing of the stream before is in it
  {
    arena memory;
    sid::mp3mote::decoder decoder(memory.ram(), sid::mp3mote::ram_size);
    CHECK_EQ(decode(decoder, stream, 4096U, 1152U).frames, 4U * 1152U);
    // a frame whose sound begins 511 bytes before it. These bytes are not there: those of the stream before are not its
    maker late;
    late.before = 511U;
    bytes_type alone;
    late.add(alone, 20, -1, 1U);
    const sound_type none = decode(decoder, alone, 4096U, 1152U);
    CHECK(none.fine);
    CHECK_EQ(none.frames, 0U);
    // a stream with a tag at its begin and other frames: the tag is passed over, the sound is that of a new decoder
    const std::uint8_t tag[10] = { 'I', 'D', '3', 3U, 0U, 0U, 0U, 0U, 2U, 44U };      // 300 bytes
    bytes_type next(tag, tag + 10);
    next.insert(next.end(), 300U, 0xFFU);
    maker other;
    other.mode  = 0U;
    other.pitch = 2U;
    other.add(next, 40, 50, 5U);
    const sound_type expected = decode(next);
    const std::uint32_t skipped = decoder.skipped();
    for (std::uint32_t turn = 0U; turn < 2U; ++turn) {
      const sound_type sound = decode(decoder, next, (turn == 0U) ? 4096U : 7U, (turn == 0U) ? 1152U : 100U);
      CHECK(sound.fine);
      CHECK_EQ(sound.frames, 5U * 1152U);
      CHECK_EQ(sound.crc, expected.crc);
      CHECK_EQ(decoder.rate(), 32000U);
      CHECK_EQ(decoder.skipped(), skipped);
    }
    CHECK(memory.intact());
  }
}


TEST_CASE(mp3_reset)
{
  maker make;
  bytes_type first;
  make.add(first, 300, -1, 10U);
  make.mode  = 0U;
  make.pitch = 2U;
  bytes_type second;
  make.add(second, 20, 50, 10U);
  const sound_type expected = decode(second);

  // in the middle of a stream, of a frame, of a block of sound: the new stream sounds as with a new decoder
  for (std::size_t bytes = 0U; bytes < 3000U; bytes += 333U) {
    arena memory;
    sid::mp3mote::decoder decoder(memory.ram(), sid::mp3mote::ram_size);
    std::int16_t pcm[2U * 100U];
    std::size_t at = 0U;
    while (at < bytes) {
      at += decoder.write(&first[at], bytes - at);
      (void)decoder.read(pcm, 100U);
    }
    decoder.reset();
    CHECK_EQ(decoder.rate(), 0U);
    CHECK_EQ(decoder.skipped(), 0U);
    CHECK_EQ(decoder.read(pcm, 100U), 0U);
    const sound_type sound = decode(decoder, second, 4096U, 1152U);
    CHECK(sound.fine);
    CHECK_EQ(sound.frames, expected.frames);
    CHECK_EQ(sound.crc, expected.crc);
    CHECK_EQ(decoder.rate(), 32000U);
    CHECK_EQ(decoder.channels(), 2U);
  }

  // without reset(): a stream behind another one is found, its sample rate and channels are told
  bytes_type both(first);
  both.insert(both.end(), second.begin(), second.end());
  arena memory;
  sid::mp3mote::decoder decoder(memory.ram(), sid::mp3mote::ram_size);
  std::vector<std::int16_t> pcm(2U * 1152U);
  std::size_t at    = 0U;
  std::size_t fast  = 0U;       // frames with 44100 Hz
  std::size_t slow  = 0U;       // and with 32000 Hz
  bool        mixed = false;
  bool        ended = false;
  for (std::uint32_t turn = 0U; turn < 100000U; ++turn) {
    const std::size_t n = decoder.read(pcm.data(), 1152U);
    if (n != 0U) {
      fast += (decoder.rate() == 44100U) ? n : 0U;
      slow += (decoder.rate() == 32000U) ? n : 0U;
      mixed = mixed || (decoder.channels() != ((decoder.rate() == 44100U) ? 1U : 2U));
    }
    else if (at < both.size()) {
      at += decoder.write(&both[at], both.size() - at);
    }
    else if (!ended) {
      decoder.end();
      ended = true;
    }
    else {
      break;
    }
  }
  CHECK_EQ(fast, 10U * 1152U);
  CHECK_EQ(slow, 10U * 1152U);
  CHECK(!mixed);
  CHECK_EQ(decoder.skipped(), 0U);
}


TEST_CASE(mp3_vectors)
{
  // the bit streams of the standard: the sound that was compared with the reference (tools/mp3_conformance.py)
  for (std::size_t i = 0U; i < vectors::count; ++i) {
    const vectors::vector_type& v = vectors::list[i];
    bytes_type stream;
    REQUIRE(load(v.name, stream));
    CHECK_MSG(stream.size() == v.bytes, v.name);
    arena memory;
    sid::mp3mote::decoder decoder(memory.ram(), sid::mp3mote::ram_size);
    const sound_type sound = decode(decoder, stream, 4096U, 1152U);
    CHECK_MSG(sound.fine, v.name);
    CHECK_MSG(sound.frames == v.frames, v.name);
    CHECK_MSG(sound.crc == v.crc, v.name);
    CHECK_MSG(decoder.rate() == v.rate, v.name);
    CHECK_MSG(decoder.channels() == v.channels, v.name);
    CHECK_MSG(memory.intact(), v.name);
    if (v.frames == 0U) {
      CHECK_MSG(decoder.skipped() == v.bytes, v.name);      // not a byte of it is a frame
    }
    else {
      // every byte is a part of a frame, but the 215 zeros l3-sin1k0db begins with
      CHECK_MSG(decoder.skipped() == ((std::string(v.name) == "l3-sin1k0db") ? 215U : 0U), v.name);
    }
  }
}


TEST_CASE(mp3_pieces)
{
  // the bytes come in pieces of any size and the frames are asked for in blocks of any size: the same sound
  const char* names[] = { "l3-compl", "l3-hecommon", "l3-si_block", "M2L3_compl24" };
  const std::size_t sizes[6][2] = { { 1U, 1U }, { 7U, 31U }, { 1000U, 64U }, { 3U, 1152U }, { 100000U, 33U }, { 417U, 1000U } };
  for (std::size_t i = 0U; i < (sizeof(names) / sizeof(names[0])); ++i) {
    const vectors::vector_type* v = find(names[i]);
    REQUIRE(v != nullptr);
    bytes_type stream;
    REQUIRE(load(v->name, stream));
    for (std::size_t k = 0U; k < 6U; ++k) {
      const sound_type sound = decode(stream, sizes[k][0], sizes[k][1]);
      CHECK_MSG(sound.fine, v->name);
      CHECK_MSG(sound.frames == v->frames, v->name);
      CHECK_MSG(sound.crc == v->crc, v->name);
    }
  }
}


TEST_CASE(mp3_parse)
{
  maker make;
  bytes_type frames;
  make.add(frames, 20, -1, 5U);
  sid::mp3mote::info clip = { nullptr, 0U, 0U, 0U, 0U, 0U };
  CHECK(sid::mp3mote::parse(frames.data(), frames.size(), clip));
  CHECK(clip.file == frames.data());
  CHECK_EQ(clip.size, frames.size());
  CHECK_EQ(clip.rate, 44100U);
  CHECK_EQ(clip.channels, 1U);
  CHECK_EQ(clip.kbps, 128U);
  CHECK_EQ(clip.frames, 5U * 1152U);

  // a single frame
  CHECK(sid::mp3mote::parse(frames.data(), make.size(), clip));
  CHECK_EQ(clip.frames, 1152U);

  // with a tag at the begin, the frame with the name of the encoder and a tag at the end
  maker name;
  name.named = true;
  bytes_type file;
  const std::uint8_t tag[10] = { 'I', 'D', '3', 3U, 0U, 0U, 0U, 0U, 2U, 44U };      // 300 bytes
  file.insert(file.end(), tag, tag + 10);
  file.insert(file.end(), 300U, 0xFFU);
  name.add(file, -1);
  file.insert(file.end(), frames.begin(), frames.end());
  file.push_back('T');
  file.push_back('A');
  file.push_back('G');
  file.insert(file.end(), 125U, ' ');
  CHECK(sid::mp3mote::parse(file.data(), file.size(), clip));
  CHECK_EQ(clip.frames, 5U * 1152U);
  CHECK_EQ(clip.rate, 44100U);
  CHECK_EQ(decode(file).frames, clip.frames);

  // the other formats
  for (std::uint32_t version = 1U; version <= 3U; ++version) {
    maker other;
    other.version = version;
    other.pitch   = 2U;
    other.mode    = 0U;
    other.speed   = 5U;
    bytes_type stream;
    other.add(stream, 20, 30, 7U);
    CHECK(sid::mp3mote::parse(stream.data(), stream.size(), clip));
    CHECK_EQ(clip.rate, other.rate());
    CHECK_EQ(clip.channels, 2U);
    CHECK_EQ(clip.kbps, other.kbps());
    CHECK_EQ(clip.frames, 7U * other.samples());
  }

  // no MP3 file
  CHECK(!sid::mp3mote::parse(nullptr, 100U, clip));
  CHECK(!sid::mp3mote::parse(frames.data(), 0U, clip));
  CHECK(!sid::mp3mote::parse(frames.data(), 3U, clip));
  CHECK(!sid::mp3mote::parse(frames.data(), 300U, clip));       // a part of a frame
  bytes_type junk(2000U, 0x55U);
  CHECK(!sid::mp3mote::parse(junk.data(), junk.size(), clip));
  bytes_type other(frames);
  for (std::size_t at = 0U; at < other.size(); at += make.size()) {
    other[at + 1U] = static_cast<std::uint8_t>((other[at + 1U] & ~0x06U) | 0x04U);     // layer II
  }
  CHECK(!sid::mp3mote::parse(other.data(), other.size(), clip));

  // the bit streams of the standard: the frames parse() counts are the frames the decoder gives. l3-sin1k0db
  // is a piece of a longer stream: the sound of its first two frames begins in frames that are not in the file,
  // so they are counted but cannot be played
  for (std::size_t i = 0U; i < vectors::count; ++i) {
    const vectors::vector_type& v = vectors::list[i];
    bytes_type stream;
    REQUIRE(load(v.name, stream));
    const bool found = sid::mp3mote::parse(stream.data(), stream.size(), clip);
    CHECK_MSG(found == (v.frames != 0U), v.name);
    if (found) {
      CHECK_MSG(clip.frames == (v.frames + ((std::string(v.name) == "l3-sin1k0db") ? (2U * 1152U) : 0U)), v.name);
      CHECK_MSG(clip.rate == v.rate, v.name);
    }
  }
}


TEST_CASE(mp3_player)
{
  maker make;
  bytes_type frames;
  make.add(frames, 20, -1, 5U);
  const sound_type expected = decode(frames);
  sid::mp3mote::info clip = { nullptr, 0U, 0U, 0U, 0U, 0U };
  REQUIRE(sid::mp3mote::parse(frames.data(), frames.size(), clip));

  // a source that ends with the file: once, three times
  for (std::uint32_t loops = 1U; loops <= 3U; loops += 2U) {
    arena memory;
    sid::mp3mote::player player(memory.ram(), sid::mp3mote::ram_size, clip, loops);
    CHECK(!player.ended());
    std::int16_t  pcm[2U * 100U];
    std::size_t   total = 0U;
    std::uint32_t crc   = 0U;
    bool          more  = false;
    for (std::uint32_t turn = 0U; turn < 10000U; ++turn) {
      const std::size_t n = player.render(pcm, 100U);
      more   = more || (n > 100U);
      total += n;
      if (total <= expected.frames) {
        crc = crc32(crc, pcm, n * 2U);
      }
      if (n < 100U) {
        break;
      }
    }
    CHECK(!more);
    CHECK(player.ended());
    CHECK_EQ(player.render(pcm, 100U), 0U);
    CHECK_EQ(total, loops * expected.frames);
    if (loops == 1U) {
      CHECK_EQ(crc, expected.crc);
    }
    CHECK(memory.intact());
  }

  // for ever
  {
    arena memory;
    sid::mp3mote::player player(memory.ram(), sid::mp3mote::ram_size, clip, 0U);
    std::int16_t pcm[2U * 64U];
    std::size_t  total = 0U;
    for (std::uint32_t turn = 0U; turn < 2000U; ++turn) {
      total += player.render(pcm, 64U);
    }
    CHECK_EQ(total, 2000U * 64U);
    CHECK(!player.ended());
  }

  // a file with frames that cannot be decoded (their check sums are wrong) has no sound: it ends, also when it is
  // to be played for ever
  for (std::uint32_t loops = 0U; loops <= 2U; loops += 2U) {
    maker broken;
    broken.checked = true;
    broken.wrong   = true;
    bytes_type file;
    broken.add(file, 20, -1, 5U);
    sid::mp3mote::info silent = { nullptr, 0U, 0U, 0U, 0U, 0U };
    REQUIRE(sid::mp3mote::parse(file.data(), file.size(), silent));
    arena memory;
    sid::mp3mote::player player(memory.ram(), sid::mp3mote::ram_size, silent, loops);
    std::int16_t pcm[2U * 64U];
    CHECK(!player.ended());
    CHECK_EQ(player.render(pcm, 64U), 0U);
    CHECK(player.ended());
    CHECK_EQ(player.render(pcm, 64U), 0U);
    CHECK(memory.intact());
  }

  // too little memory, no file: it has ended
  {
    arena memory;
    std::int16_t pcm[2U * 64U];
    sid::mp3mote::player small(memory.ram(), sid::mp3mote::ram_size - 8U, clip);
    CHECK(small.ended());
    CHECK_EQ(small.render(pcm, 64U), 0U);
    const sid::mp3mote::info nothing = { nullptr, 0U, 0U, 0U, 0U, 0U };
    sid::mp3mote::player none(memory.ram(), sid::mp3mote::ram_size, nothing);
    CHECK(none.ended());
    CHECK_EQ(none.render(pcm, 64U), 0U);
    CHECK(memory.intact());
  }
}


TEST_CASE(mp3_play)
{
  // play_mp3() opens the output with the sample rate of the file
  for (std::uint32_t version = 1U; version <= 3U; ++version) {
    maker make;
    make.version = version;
    make.pitch   = 2U;
    make.speed   = 5U;
    bytes_type frames;
    make.add(frames, 20, -1, 6U);
    const sound_type expected = decode(frames, 4096U, 1152U, true);
    arena memory;
    memory_device dev;
    sid::output out(dev);
    CHECK(sid::play_mp3(out, memory.ram(), sid::mp3mote::ram_size, frames.data(), frames.size()));
    CHECK_EQ(out.rate(), make.rate());
    CHECK_EQ(dev.rate(), make.rate());
    CHECK_EQ(dev.frames(), 6U * make.samples());
    CHECK(dev.samples() == expected.samples);
    CHECK(sid::play_mp3(out, memory.ram(), sid::mp3mote::ram_size, frames.data(), frames.size(), 2U));
    CHECK_EQ(dev.frames(), 18U * make.samples());
    CHECK(memory.intact());
  }

  // what cannot be played
  maker make;
  bytes_type frames;
  make.add(frames, 20, -1, 3U);
  arena memory;
  memory_device dev;
  sid::output out(dev);
  bytes_type junk(1000U, 0x55U);
  CHECK(!sid::play_mp3(out, memory.ram(), sid::mp3mote::ram_size, junk.data(), junk.size()));
  CHECK(!sid::play_mp3(out, memory.ram(), sid::mp3mote::ram_size - 1U, frames.data(), frames.size()));
  CHECK(!sid::play_mp3(out, memory.ram(), sid::mp3mote::ram_size, nullptr, 0U));
  CHECK_EQ(dev.start_count(), 0U);
  dev.fail_start(true);
  CHECK(!sid::play_mp3(out, memory.ram(), sid::mp3mote::ram_size, frames.data(), frames.size()));
  dev.fail_start(false);
  dev.fail_write(true);
  CHECK(!sid::play_mp3(out, memory.ram(), sid::mp3mote::ram_size, frames.data(), frames.size()));
  CHECK_EQ(dev.frames(), 0U);
}


TEST_CASE(mp3_damage)
{
  // damaged copies of streams: flipped bits, wrong bytes, bytes that are missing, noise, a stream cut short.
  // Whatever is in a stream, the decoder goes on, stays in its memory and gives no more than is asked for
  const char* names[] = { "l3-hecommon", "l3-si_block", "l3-si_huff", "l3-compl" };
  dice_state = 1U;
  for (std::size_t i = 0U; i < (sizeof(names) / sizeof(names[0])); ++i) {
    bytes_type stream;
    REQUIRE(load(names[i], stream));
    stream.resize((stream.size() < 16000U) ? stream.size() : 16000U);
    std::uint32_t failures = 0U;
    for (std::uint32_t run = 0U; run < 250U; ++run) {
      bytes_type copy(stream);
      const std::uint32_t kind = dice(5U);
      const std::uint32_t many = 1U + dice(20U);
      for (std::uint32_t k = 0U; k < many; ++k) {
        const std::size_t at = dice(static_cast<std::uint32_t>(copy.size()));
        if (kind == 0U) {
          copy[at] = static_cast<std::uint8_t>(copy[at] ^ (1U << dice(8U)));
        }
        else if (kind == 1U) {
          copy[at] = static_cast<std::uint8_t>(dice(256U));
        }
        else if (kind == 2U) {
          const std::size_t length = 1U + dice(300U);
          if ((at + length) < copy.size()) {
            copy.erase(copy.begin() + static_cast<std::ptrdiff_t>(at), copy.begin() + static_cast<std::ptrdiff_t>(at + length));
          }
        }
        else if (kind == 3U) {
          const std::size_t length = 1U + dice(50U);
          for (std::size_t n = 0U; (n < length) && ((at + n) < copy.size()); ++n) {
            copy[at + n] = static_cast<std::uint8_t>(dice(256U));
          }
        }
        else {
          copy.resize(1U + at);
          break;
        }
      }
      const std::size_t piece = 1U + dice(2000U);
      const std::size_t block = 1U + dice(1152U);
      const sound_type sound = decode(copy, piece, block);
      // a frame of the stream has 24 bytes or more and 1152 frames of sound at most
      failures += (sound.fine && (sound.frames <= (((copy.size() / 24U) + 1U) * 1152U))) ? 0U : 1U;
    }
    CHECK_MSG(failures == 0U, names[i]);
  }

  // noise: almost nothing of it is a frame
  bytes_type noise(200000U);
  for (std::size_t i = 0U; i < noise.size(); ++i) {
    noise[i] = static_cast<std::uint8_t>(dice(256U));
  }
  arena memory;
  sid::mp3mote::decoder decoder(memory.ram(), sid::mp3mote::ram_size);
  const sound_type sound = decode(decoder, noise, 4096U, 1152U);
  CHECK(sound.fine);
  CHECK(memory.intact());
  CHECK(decoder.skipped() > 190000U);
}
