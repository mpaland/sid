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
// \brief sid example 24: an MP3 decoder (ext/mp3mote.h)
//          sid_example_24_mp3                    a jingle that is in the program, as it is in the flash of a microcontroller
//          sid_example_24_mp3 song.mp3           the file into 24_mp3.wav
//          sid_example_24_mp3 song.mp3 --play    live (Windows)
//        The jingle (data/jingle.h: 26 KB for 3.2 s in stereo, made by data/make_jingle.py) is played with one
//        call, sid::play_mp3(). All the decoder needs is a buffer of sid::mp3mote::ram_size bytes (13.4 KB): it
//        computes with integers only and has no other memory.
//        A file shows the decoder as a radio uses it: the bytes come in pieces - here of the file, there of
//        the network - and are given to mp3mote::decoder::write(); read() gives the sound as soon as a frame is
//        complete. The source below does that. The file is not read into memory: it can have any length.
//        MP3 is layer III of MPEG-1, 2 and 2.5: 8 to 48 kHz, mono and stereo, every bit rate.
//
///////////////////////////////////////////////////////////////////////////////

#include <cstdio>

#include "sid/src/ext/mp3mote.h"

#include "common.h"
#include "data/jingle.h"


// working memory of the decoder
static std::uint8_t ram[sid::mp3mote::ram_size];

// the file that plays; nullptr: the jingle
static const char* path = nullptr;


// an MP3 file as a source: the bytes go from the file to the decoder in pieces
class file_source : public sid::source
{
private:
  sid::mp3mote::decoder decoder_;
  std::FILE*            file_;
  std::size_t           have_;      // bytes in piece_
  std::size_t           at_;        // the next one the decoder gets
  bool                  ended_;     // the file is read
  std::uint8_t          piece_[1024];

  // bytes for the decoder: false when the file has no more
  bool feed()
  {
    if (at_ == have_) {
      have_ = (file_ != nullptr) ? std::fread(piece_, 1U, sizeof(piece_), file_) : 0U;
      at_   = 0U;
      if (have_ == 0U) {
        if (ended_) {
          return false;
        }
        decoder_.end();       // the last frame has no frame behind it that shows where it ends
        ended_ = true;
        return true;
      }
    }
    at_ += decoder_.write(&piece_[at_], have_ - at_);
    return true;
  }

public:
  explicit file_source(const char* name)
    : decoder_(ram, sizeof(ram))
    , file_(nullptr)
    , have_(0U)
    , at_(0U)
    , ended_(false)
  {
#if defined(_MSC_VER)
    if (fopen_s(&file_, name, "rb") != 0) {
      file_ = nullptr;
    }
#else
    file_ = std::fopen(name, "rb");
#endif
  }

  ~file_source()
  {
    if (file_ != nullptr) {
      (void)std::fclose(file_);
    }
  }

  bool is_open() const
  { return file_ != nullptr; }

  // the decoder: its sample rate is known when the first frame is found
  const sid::mp3mote::decoder& decoder() const
  { return decoder_; }

  // read on until the first frame is found: false if there is none in the file
  bool find()
  {
    while (decoder_.rate() == 0U) {
      if (!feed()) {
        return false;
      }
    }
    return true;
  }

  virtual std::size_t render(std::int16_t* stereo, std::size_t frames)
  {
    std::size_t n = 0U;
    for (;;) {
      n += decoder_.read(&stereo[n * 2U], frames - n);
      if ((n == frames) || !feed()) {
        return n;
      }
    }
  }
};


static bool play(sid::output& out)
{
  if (path == nullptr) {
    // a clip in the flash: one call
    sid::mp3mote::info clip;
    if (sid::mp3mote::parse(jingle, sizeof(jingle), clip)) {
      std::fprintf(stderr, "jingle: %u bytes, %u Hz, %u channel(s), %u kbit/s, %u frames = %u ms\n", static_cast<unsigned>(clip.size),
                   static_cast<unsigned>(clip.rate), static_cast<unsigned>(clip.channels), static_cast<unsigned>(clip.kbps),
                   static_cast<unsigned>(clip.frames), static_cast<unsigned>((clip.frames * 1000ULL) / clip.rate));
    }
    const bool ok = sid::play_mp3(out, ram, sizeof(ram), jingle, sizeof(jingle));
    out.close();
    return ok;
  }

  // a stream: the output is opened with the sample rate of the first frame
  file_source music(path);
  if (!music.is_open() || !music.find()) {
    std::fprintf(stderr, "24_mp3: %s %s\n", music.is_open() ? "no MP3 frame in" : "cannot read", path);
    return false;
  }
  std::fprintf(stderr, "%s: %u Hz, %u channel(s), %u kbit/s\n", path, static_cast<unsigned>(music.decoder().rate()),
               static_cast<unsigned>(music.decoder().channels()), static_cast<unsigned>(music.decoder().kbps()));
  const bool ok = out.open(music.decoder().rate()) && out.play(music);
  std::fprintf(stderr, "%u frames = %u ms, %u bytes of the file are no sound\n", static_cast<unsigned>(out.frames()),
               static_cast<unsigned>((out.frames() * 1000U) / music.decoder().rate()), static_cast<unsigned>(music.decoder().skipped()));
  out.close();
  return ok;
}


int main(int argc, char** argv)
{
  for (int i = 1; i < argc; ++i) {
    if ((argv[i][0] != '-') && (path == nullptr)) {
      path = argv[i];
    }
  }
  return example::run(argc, argv, "24_mp3", &play, 2U);
}
