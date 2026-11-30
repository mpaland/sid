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
// \brief sid extension: a small player for MIDI files (Standard MIDI File, format 0 and 1)
//        The music files of the PCs and keyboards of the 90s. A MIDI file has no sound of its own, only the
//        notes: which key of which of its 16 channels goes down and up, and when. The sound is that of the
//        synthesizer (synth.h): a bank has a patch for the programs (the instruments) of General MIDI and a
//        drum for the keys of the drum channel (10). The file is played from where it is (flash or RAM),
//        nothing is copied.
//          midi::parse(file, size, tune)             checks a file: format 0 or 1, the time in ticks of a quarter note
//          midi::player(rate, tune, loops, sounds)   the song as a source: it ends after its last event
//          sid::play_midi(out, file, size)           plays a file on an open output
//        The bank of this file, midi::general, has 16 patches, one for each family of 8 programs of General
//        MIDI (pianos, organs, guitars, basses, strings ...), and 8 drums: a piece sounds the way a home
//        computer would have played it. A bank of your own is a constant of midi::bank with up to a patch per
//        program; a patch of osc_sample makes an instrument of a recording.
//        The notes play on the SID_VOICES voices of the synthesizer (4), and a MIDI file plays as many notes at
//        a time as it likes. When all voices are busy a new note takes the voice whose note has ended the
//        longest time ago, else that of the oldest note. A file of a few parts is fine with 4 voices, most
//        files want 8 to 16: #define SID_VOICES 16U before the first include of sid.
//        What is played: notes with their velocity, programs, the pitch bend and its range (RPN 0), tempo
//        changes and the controllers 1 (modulation: vibrato), 7 (volume), 11 (expression), 64 (the pedal that
//        holds notes), 120 and 123 (all notes off) and 121 (reset). Not played: pan (the synthesizer is mono),
//        the sends to reverb and chorus (ext/fx.h around the player is a room), aftertouch, system exclusive
//        messages, files of format 2 and files whose time is in frames per second (SMPTE).
//        Of a file of format 1 the first SID_MIDI_TRACKS tracks (24) play, the tracks behind them are mute.
//        A file that is cut off or broken plays as far as it goes.
//        Integer only, no heap. One task: render() is called from the task that plays.
//
//          sid::midi::info tune;
//          if (sid::midi::parse(file, size, tune) && out.open(22050U)) {
//            sid::midi::player music(out.rate(), tune);
//            out.play(music);
//          }
//
///////////////////////////////////////////////////////////////////////////////

#ifndef _SID_EXT_MIDI_H_
#define _SID_EXT_MIDI_H_

#include "../synth.h"

// tracks of a file that play, the tracks behind them are mute: a track takes 16 bytes of the player. Many
// files have 17, one for the tempo and one for each channel
#ifndef SID_MIDI_TRACKS
#define SID_MIDI_TRACKS         24U
#endif

// longest time the last notes of a song may take to fade [ms]: the song ends then
#ifndef SID_MIDI_TAIL_MS
#define SID_MIDI_TAIL_MS        2000U
#endif


namespace sid {
namespace midi {

// channels of a MIDI file
const std::size_t channels = 16U;

// the channel of the drums: 10 the way musicians count, from 1
const std::uint32_t drum_channel = 9U;

// drum: the key has no sound
const std::uint8_t no_drum = 0xFFU;

// a MIDI file, checked by parse()
typedef struct tag_info {
  const std::uint8_t*   file;       // the file
  std::size_t           size;       // its size [bytes]
  std::uint16_t         format;     // 0: one track, 1: tracks that play together
  std::uint16_t         tracks;     // tracks in the file
  std::uint16_t         division;   // ticks of a quarter note
} info;

// what a key of the drum channel plays
typedef struct tag_drum {
  std::uint8_t          sound;      // index in the drums of the bank, no_drum: nothing
  std::uint8_t          key;        // key it is played at: the pitch of a tom, the color of the noise
} drum;

// the sounds of a song. All of it must stay valid while a song plays with it: constants
typedef struct tag_bank {
  const patch*          programs;   // the instruments
  std::uint8_t          count;      // their number, spread over the 128 programs: 16 = one for each family of
                                    // General MIDI (8 programs), 128 = one for each program
  const patch*          drums;      // the sounds of the drums
  const drum*           kit;        // what the keys of the drum channel play, from the key 'kit_first' on
  std::uint8_t          kit_first;  // General MIDI: 35
  std::uint8_t          kit_count;  // keys in the kit, General MIDI: 47
} bank;


namespace detail {

inline std::uint32_t be16(const std::uint8_t* p)
{ return (static_cast<std::uint32_t>(p[0]) << 8U) | static_cast<std::uint32_t>(p[1]); }

inline std::uint32_t be32(const std::uint8_t* p)
{ return (be16(p) << 16U) | be16(p + 2); }

inline bool tag(const std::uint8_t* p, const char* id)
{ return (p[0] == static_cast<std::uint8_t>(id[0])) && (p[1] == static_cast<std::uint8_t>(id[1])) &&
         (p[2] == static_cast<std::uint8_t>(id[2])) && (p[3] == static_cast<std::uint8_t>(id[3])); }


/**
 * The next track of a file. Chunks that are no tracks are skipped; a track that is cut off ends with the file
 * \param tune The file
 * \param at Offset of a chunk, moved behind the track that is found
 * \param from Offset of the first byte of the track
 * \param to Offset behind its last byte
 * \return False if there is no more track
 */
inline bool next_track(const info& tune, std::size_t& at, std::size_t& from, std::size_t& to)
{
  while ((at <= tune.size) && ((tune.size - at) >= 8U)) {
    const std::uint8_t* const chunk  = tune.file + at;
    const std::size_t         length = be32(chunk + 4);
    const std::size_t         room   = tune.size - (at + 8U);
    from = at + 8U;
    to   = from + ((length < room) ? length : room);
    at   = to;
    if (tag(chunk, "MTrk")) {
      return true;
    }
  }
  return false;
}


// The sounds of General MIDI. Their levels are made for each other and for about eight notes at a time (a narrow
// pulse swings further than its level says). None goes through the filter, which is one for all voices

//                               wave          level attack decay sustain release pulse pwm lfo: rate delay vibrato sweep glide  arpeggio     ms  mod     pitch  filter    reson. cutoff end ms

// one patch for each family of 8 programs
const patch general_programs[16] = {
  /*   0 pianos            */ { osc_pulse,     68U,   1U,  900U,   40U,  180U,   80U,  0U,       0U,   0U,     0U,     0,   0U, { 0U,  0U },  0U, mod_none,  0, filter_off,  0U,    0U, 0U, 0U, nullptr },
  /*   8 bells, mallets    */ { osc_triangle,  88U,   0U,  500U,    0U,  300U,    0U,  0U,       0U,   0U,     0U,     0,   0U, { 0U,  0U },  0U, mod_none,  0, filter_off,  0U,    0U, 0U, 0U, nullptr },
  /*  16 organs            */ { osc_pulse,     52U,   4U,    0U,  255U,   60U,  128U,  0U,      60U,   0U,     6U,     0,   0U, { 0U,  0U },  0U, mod_none,  0, filter_off,  0U,    0U, 0U, 0U, nullptr },
  /*  24 guitars           */ { osc_saw,       68U,   1U,  500U,   30U,  140U,    0U,  0U,       0U,   0U,     0U,     0,   0U, { 0U,  0U },  0U, mod_none,  0, filter_off,  0U,    0U, 0U, 0U, nullptr },
  /*  32 basses            */ { osc_triangle,  96U,   2U,  300U,  150U,   60U,    0U,  0U,       0U,   0U,     0U,     0,   0U, { 0U,  0U },  0U, mod_none,  0, filter_off,  0U,    0U, 0U, 0U, nullptr },
  /*  40 strings           */ { osc_saw,       56U,  60U,  200U,  200U,  200U,    0U,  0U,      55U,  20U,    15U,     0,   0U, { 0U,  0U },  0U, mod_none,  0, filter_off,  0U,    0U, 0U, 0U, nullptr },
  /*  48 ensembles, choirs */ { osc_pulse,     48U,  90U,  300U,  200U,  300U,  128U, 40U,      30U,   0U,     0U,     0,   0U, { 0U,  0U },  0U, mod_none,  0, filter_off,  0U,    0U, 0U, 0U, nullptr },
  /*  56 brass             */ { osc_saw,       60U,  25U,  150U,  190U,  100U,    0U,  0U,      55U,  30U,    10U,     0,   0U, { 0U,  0U },  0U, mod_none,  0, filter_off,  0U,    0U, 0U, 0U, nullptr },
  /*  64 reeds             */ { osc_pulse,     52U,  15U,  100U,  210U,   80U,   64U,  0U,      50U,  25U,    12U,     0,   0U, { 0U,  0U },  0U, mod_none,  0, filter_off,  0U,    0U, 0U, 0U, nullptr },
  /*  72 pipes, flutes     */ { osc_triangle,  88U,  20U,  100U,  230U,  100U,    0U,  0U,      50U,  20U,    20U,     0,   0U, { 0U,  0U },  0U, mod_none,  0, filter_off,  0U,    0U, 0U, 0U, nullptr },
  /*  80 synth leads       */ { osc_pulse,     56U,   3U,  300U,  170U,  120U,  128U,  0U,      55U,  20U,    25U,     0,   0U, { 0U,  0U },  0U, mod_none,  0, filter_off,  0U,    0U, 0U, 0U, nullptr },
  /*  88 synth pads        */ { osc_saw,       44U, 250U,  400U,  180U,  600U,    0U,  0U,      40U,   0U,     8U,     0,   0U, { 0U,  0U },  0U, mod_none,  0, filter_off,  0U,    0U, 0U, 0U, nullptr },
  /*  96 synth effects     */ { osc_pulse,     44U, 120U,  500U,  150U,  600U,   64U, 48U,      20U,   0U,    10U,     0,   0U, { 0U,  0U },  0U, mod_none,  0, filter_off,  0U,    0U, 0U, 0U, nullptr },
  /* 104 ethnic, plucked   */ { osc_pulse,     64U,   1U,  400U,   20U,  150U,   40U,  0U,       0U,   0U,     0U,     0,   0U, { 0U,  0U },  0U, mod_none,  0, filter_off,  0U,    0U, 0U, 0U, nullptr },
  /* 112 percussive        */ { osc_triangle,  88U,   0U,  200U,    0U,   80U,    0U,  0U,       0U,   0U,     0U,   -12,   0U, { 0U,  0U },  0U, mod_none,  0, filter_off,  0U,    0U, 0U, 0U, nullptr },
  /* 120 sound effects     */ { osc_noise,     32U,  20U,  600U,   60U,  300U,    0U,  0U,       0U,   0U,     0U,     0,   0U, { 0U,  0U },  0U, mod_none,  0, filter_off,  0U,    0U, 0U, 0U, nullptr }
};

// the drums: triangles that fall, noise of several lengths, a tick. They end by themselves
const patch general_drums[8] = {
  /* 0 bass drum           */ { osc_triangle, 120U,   0U,  140U,    0U,   40U,    0U,  0U,       0U,   0U,     0U,  -300,   0U, { 0U,  0U },  0U, mod_none,  0, filter_off,  0U,    0U, 0U, 0U, nullptr },
  /* 1 snare drum          */ { osc_noise,     80U,   0U,  110U,    0U,   40U,    0U,  0U,       0U,   0U,     0U,   -60,   0U, { 0U,  0U },  0U, mod_none,  0, filter_off,  0U,    0U, 0U, 0U, nullptr },
  /* 2 closed hi-hat       */ { osc_noise,     36U,   0U,   35U,    0U,   20U,    0U,  0U,       0U,   0U,     0U,     0,   0U, { 0U,  0U },  0U, mod_none,  0, filter_off,  0U,    0U, 0U, 0U, nullptr },
  /* 3 open hi-hat         */ { osc_noise,     36U,   0U,  260U,    0U,   60U,    0U,  0U,       0U,   0U,     0U,     0,   0U, { 0U,  0U },  0U, mod_none,  0, filter_off,  0U,    0U, 0U, 0U, nullptr },
  /* 4 tom, hand drum      */ { osc_triangle, 104U,   0U,  220U,    0U,   60U,    0U,  0U,       0U,   0U,     0U,   -40,   0U, { 0U,  0U },  0U, mod_none,  0, filter_off,  0U,    0U, 0U, 0U, nullptr },
  /* 5 cymbal              */ { osc_noise,     40U,   0U,  800U,    0U,  200U,    0U,  0U,       0U,   0U,     0U,     0,   0U, { 0U,  0U },  0U, mod_none,  0, filter_off,  0U,    0U, 0U, 0U, nullptr },
  /* 6 clap                */ { osc_noise,     64U,   0U,   90U,    0U,   40U,    0U,  0U,       0U,   0U,     0U,     0,   0U, { 0U,  0U },  0U, mod_none,  0, filter_off,  0U,    0U, 0U, 0U, nullptr },
  /* 7 block, bell         */ { osc_pulse,     48U,   0U,   50U,    0U,   20U,  128U,  0U,       0U,   0U,     0U,     0,   0U, { 0U,  0U },  0U, mod_none,  0, filter_off,  0U,    0U, 0U, 0U, nullptr }
};

// what the keys 35 .. 81 of the drum channel play: the drum and its key
const drum general_kit[47] = {
  { 0U,  55U }, { 0U,  57U }, { 7U,  88U }, { 1U,  78U },     // 35 acoustic bass drum, bass drum 1, side stick, acoustic snare
  { 6U,  84U }, { 1U,  82U }, { 4U,  45U }, { 2U, 102U },     // 39 hand clap, electric snare, low floor tom, closed hi-hat
  { 4U,  48U }, { 2U, 100U }, { 4U,  52U }, { 3U, 102U },     // 43 high floor tom, pedal hi-hat, low tom, open hi-hat
  { 4U,  55U }, { 4U,  59U }, { 5U, 106U }, { 4U,  62U },     // 47 low-mid tom, hi-mid tom, crash cymbal 1, high tom
  { 3U, 110U }, { 5U, 100U }, { 7U, 100U }, { 2U, 108U },     // 51 ride cymbal 1, chinese cymbal, ride bell, tambourine
  { 5U, 110U }, { 7U,  80U }, { 5U, 104U }, { 6U,  90U },     // 55 splash cymbal, cowbell, crash cymbal 2, vibraslap
  { 3U, 108U }, { 4U,  72U }, { 4U,  67U }, { 4U,  69U },     // 59 ride cymbal 2, high bongo, low bongo, mute high conga
  { 4U,  66U }, { 4U,  62U }, { 4U,  70U }, { 4U,  64U },     // 63 open high conga, low conga, high timbale, low timbale
  { 7U,  89U }, { 7U,  84U }, { 2U, 104U }, { 2U, 110U },     // 67 high agogo, low agogo, cabasa, maracas
  { 7U,  98U }, { 7U,  96U }, { 2U,  96U }, { 3U,  96U },     // 71 short whistle, long whistle, short guiro, long guiro
  { 7U,  94U }, { 7U,  91U }, { 7U,  86U }, { 4U,  76U },     // 75 claves, high wood block, low wood block, mute cuica
  { 4U,  74U }, { 2U, 114U }, { 3U, 114U }                    // 79 open cuica, mute triangle, open triangle
};

} // namespace detail


// General MIDI in the sound of the synthesizer: a patch for each family of 8 programs, and the drums
const bank general = { detail::general_programs, 16U, detail::general_drums, detail::general_kit, 35U, 47U };


/**
 * Check a MIDI file: format 0 or 1 with a track, the time in ticks of a quarter note. A file whose tracks are
 * cut off plays as far as it goes
 * \param file The file
 * \param size Size of the file [bytes]
 * \param result The song, valid if true is returned
 * \return False if this is no MIDI file this player takes
 */
inline bool parse(const std::uint8_t* file, std::size_t size, info& result)
{
  if ((file == nullptr) || (size < 14U) || !detail::tag(file, "MThd")) {
    return false;
  }
  const std::uint32_t length   = detail::be32(file + 4);
  const std::uint32_t format   = detail::be16(file + 8);
  const std::uint32_t division = detail::be16(file + 12);
  if ((length < 6U) || (length > (size - 8U))) {
    return false;
  }
  if ((format > 1U) || (division == 0U) || ((division & 0x8000U) != 0U)) {
    return false;     // format 2, or a time in frames per second
  }
  result.file     = file;
  result.size     = size;
  result.format   = static_cast<std::uint16_t>(format);
  result.tracks   = 0U;
  result.division = static_cast<std::uint16_t>(division);

  // the tracks that are in the file: the number in the header is not trusted
  std::size_t   at     = 8U + static_cast<std::size_t>(length);
  std::size_t   from   = 0U;
  std::size_t   to     = 0U;
  std::uint32_t tracks = 0U;
  while ((tracks < 0xFFFFU) && detail::next_track(result, at, from, to)) {
    ++tracks;
  }
  result.tracks = static_cast<std::uint16_t>(tracks);
  return tracks != 0U;
}


// plays a song: a source that ends after the last event (never with loops = 0)
class player : public source
{
private:
  // where a track is
  typedef struct tag_cursor_type {
    std::size_t     pos;          // offset of its next byte in the file
    std::size_t     end;          // offset behind its last byte
    std::uint32_t   due;          // tick of its next event
    std::uint8_t    status;       // of its last event: an event without one is one more of that kind
    bool            done;         // it has no more events
  } cursor_type;

  // what a channel is set to
  typedef struct tag_channel_type {
    std::int16_t    bend;         // pitch bend: -8192 .. 8191
    std::uint8_t    program;      // its instrument: 0 .. 127
    std::uint8_t    volume;       // controller 7: 0 .. 127
    std::uint8_t    expression;   // controller 11: 0 .. 127
    std::uint8_t    wheel;        // controller 1, the modulation wheel: 0 .. 127
    std::uint8_t    range;        // of the pitch bend [semitones]
    std::uint8_t    rpn_high;     // the parameter a data entry sets (controllers 101, 100): 0, 0 is the range of
    std::uint8_t    rpn_low;      // the pitch bend
    bool            pedal;        // controller 64: notes are held
  } channel_type;

  // the note of a voice
  typedef struct tag_voice_type {
    const patch*    base;         // patch of the note in the bank, nullptr: the voice has not played yet
    std::uint32_t   stamp;        // when the note has started, or ended: the count of the notes then
    std::uint8_t    channel;
    std::uint8_t    number;       // its key in the file
    std::uint8_t    velocity;     // 1 .. 127
    bool            held;         // the key is down, or the pedal holds the note
    bool            pedaled;      // the key is up, the pedal holds the note
  } voice_type;

  // what is done to all voices of a channel
  typedef enum tag_action_type {
    action_shape = 0,             // their loudness and vibrato are set
    action_bend,                  // their pitch is bent
    action_lift,                  // the pedal is lifted: the notes it holds end
    action_end                    // all notes end
  } action_type;

  synth           synth_;
  patch           sound_[SID_VOICES];         // sound of each voice: the patch of its note, as loud as the note is
  voice_type      voice_[SID_VOICES];
  channel_type    channel_[channels];
  cursor_type     track_[SID_MIDI_TRACKS];
  const info      song_;                      // a copy: five words
  const bank&     bank_;
  std::uint64_t   unit_;                      // division * 1000000: a frame in the unit of rest_
  std::uint64_t   rest_;                      // carried to the next event [1 / unit_ frame]
  std::uint32_t   loops_;                     // rounds left, 0 = for ever
  std::uint32_t   tracks_;                    // tracks that play
  std::uint32_t   tick_;                      // tick of the song the frames reach up to: that of the next events
  std::uint32_t   at_;                        // tick of the events played last
  std::uint32_t   tempo_;                     // duration of a quarter note [us]
  std::uint32_t   left_;                      // frames left to the next event (or of the fading end)
  std::uint32_t   count_;                     // notes that have started or ended so far
  std::uint32_t   tail_;                      // [ms] of the fading end so far
  bool            moved_;                     // this round has frames
  bool            last_;                      // all events are played
  bool            done_;                      // the source has ended

  static const std::uint32_t tempo_default = 500000UL;     // 120 quarter notes per minute
  static const std::uint32_t range_max     = 24U;          // of the pitch bend [semitones]: what the synth bends
  static const std::uint32_t span_max      = 0xFFFFU;      // ticks taken in one piece: their frames fit in 64 bit
  static const std::uint32_t full          = 127U * 127U;  // loudness: velocity and volume are squared

public:
  /**
   * \param sample_rate Sample rate of the output [Hz]
   * \param tune The song (midi::parse()); the file must stay valid while it plays, the info is copied
   * \param loops Times the song plays, 0 = for ever
   * \param sounds The sounds; they must stay valid while the song plays
   */
  player(std::uint32_t sample_rate, const info& tune, std::uint32_t loops = 1U, const bank& sounds = general)
    : synth_(sample_rate)
    , song_(tune)
    , bank_(sounds)
    , unit_(static_cast<std::uint64_t>((tune.division != 0U) ? tune.division : 1U) * 1000000UL)
    , rest_(0U)
    , loops_(loops)
    , tracks_(0U)
    , tick_(0U)
    , at_(0U)
    , tempo_(tempo_default)
    , left_(0U)
    , count_(0U)
    , tail_(0U)
    , moved_(false)
    , last_(false)
    , done_(false)
  {
    for (std::size_t i = 0U; i < SID_VOICES; ++i) {
      const patch      silence = { };
      const voice_type unused  = { nullptr, 0U, 0U, 0U, 0U, false, false };
      sound_[i] = silence;
      voice_[i] = unused;
    }
    for (std::size_t i = 0U; i < SID_MIDI_TRACKS; ++i) {
      const cursor_type nowhere = { 0U, 0U, 0U, 0U, true };
      track_[i] = nowhere;
    }
    rewind();
  }


  /**
   * Produce the next frames
   * \return Frames produced: less than 'frames' when the song has ended
   */
  virtual std::size_t render(std::int16_t* stereo, std::size_t frames)
  {
    std::size_t n = 0U;
    while (n < frames) {
      if ((left_ == 0U) && !next()) {
        break;
      }
      const std::size_t piece = ((frames - n) < left_) ? (frames - n) : left_;
      (void)synth_.render(&stereo[n * 2U], piece);
      n     += piece;
      left_ -= static_cast<std::uint32_t>(piece);
    }
    return n;
  }


  // where the song is: the tick of the events played last; info::division ticks are a quarter note
  std::uint32_t ticks() const
  { return at_; }


  // true when the song has ended
  bool ended() const
  { return done_; }


private:
  player(const player&);                // the synth plays the sounds of this player: no copies
  player& operator=(const player&);


  // the next byte of a track; behind its last one the track is done
  std::uint32_t byte(cursor_type& t) const
  {
    if (t.pos >= t.end) {
      t.done = true;
      return 0U;
    }
    return song_.file[t.pos++];
  }


  // a number of variable length: 7 bits in a byte, the last byte has no bit 7. More than 4 bytes: broken
  std::uint32_t varlen(cursor_type& t) const
  {
    std::uint32_t value = 0U;
    for (std::uint32_t i = 0U; i < 4U; ++i) {
      const std::uint32_t b = byte(t);
      value = (value << 7U) | (b & 0x7FU);
      if ((b & 0x80U) == 0U) {
        return value;
      }
    }
    t.done = true;
    return value;
  }


  // leave bytes of a track out
  static void skip(cursor_type& t, std::uint32_t length)
  {
    if (length > (t.end - t.pos)) {
      t.pos  = t.end;
      t.done = true;
    }
    else {
      t.pos += length;
    }
  }


  // to the start of the song: the tracks of the file, and tempo and channels as a file expects them
  void rewind()
  {
    const channel_type fresh = { 0, 0U, 100U, 127U, 0U, 2U, 127U, 127U, false };
    for (std::size_t i = 0U; i < channels; ++i) {
      channel_[i] = fresh;
    }
    for (std::size_t i = 0U; i < SID_VOICES; ++i) {
      if (voice_[i].held) {
        release(i);       // notes of the round before
      }
    }

    tracks_ = 0U;
    if ((song_.file != nullptr) && (song_.size >= 14U)) {
      const std::uint32_t most = (song_.format == 0U) ? 1U : static_cast<std::uint32_t>(SID_MIDI_TRACKS);
      std::size_t at   = 8U + static_cast<std::size_t>(detail::be32(song_.file + 4));
      std::size_t from = 0U;
      std::size_t to   = 0U;
      while ((tracks_ < most) && detail::next_track(song_, at, from, to)) {
        cursor_type& t = track_[tracks_];
        t.pos    = from;
        t.end    = to;
        t.status = 0U;
        t.done   = false;
        t.due    = varlen(t);     // the time to its first event; a track without one is done
        ++tracks_;
      }
    }
    tick_  = 0U;
    at_    = 0U;
    tempo_ = tempo_default;
    rest_  = 0U;
    moved_ = false;
  }


  // the next piece of the song: the events that are due and the frames up to the next ones, or 10 ms of the
  // fading end; \return false when the song has ended
  bool next()
  {
    for (;;) {
      if (last_) {
        // the last notes end and fade
        if (tail_ == 0U) {
          synth_.all_off();
        }
        if (synth_.silent() || (tail_ >= SID_MIDI_TAIL_MS)) {
          done_ = true;
          return false;
        }
        tail_ += 10U;
        left_  = synth_.rate() / 100U;
        return true;
      }

      // the tick of the event that comes next, of all tracks
      bool          any = false;
      std::uint32_t due = 0U;
      for (std::uint32_t i = 0U; i < tracks_; ++i) {
        if (!track_[i].done && (!any || (track_[i].due < due))) {
          any = true;
          due = track_[i].due;
        }
      }
      if (!any) {
        // all tracks are played: the end, or the next round. A round without a frame is the end as well
        if (!moved_ || ((loops_ != 0U) && (--loops_ == 0U))) {
          last_ = true;
        }
        else {
          rewind();
        }
        continue;
      }

      if (due > tick_) {
        // the time up to it: ticks * tempo / division [us]. What is left of a frame is carried, so a song is
        // as long as its ticks say
        const std::uint32_t span   = ((due - tick_) > span_max) ? static_cast<std::uint32_t>(span_max) : (due - tick_);
        const std::uint64_t total  = (static_cast<std::uint64_t>(span) * tempo_ * synth_.rate()) + rest_;
        const std::uint64_t frames = total / unit_;
        rest_  = total - (frames * unit_);
        tick_ += span;
        if (frames != 0U) {
          left_  = (frames > 0xFFFFFFFFULL) ? 0xFFFFFFFFUL : static_cast<std::uint32_t>(frames);
          moved_ = true;
          return true;
        }
        continue;
      }

      // the events of this tick, track by track
      at_ = tick_;
      for (std::uint32_t i = 0U; i < tracks_; ++i) {
        cursor_type& t = track_[i];
        while (!t.done && (t.due <= tick_)) {
          event(t);
          if (!t.done) {
            const std::uint32_t delta = varlen(t);      // the time to its next event; without one it is done
            t.due = (delta > (0xFFFFFFFFUL - t.due)) ? 0xFFFFFFFFUL : (t.due + delta);
          }
        }
      }
    }
  }


  // the next event of a track
  void event(cursor_type& t)
  {
    std::uint32_t status = byte(t);
    if (t.done) {
      return;
    }
    if (status < 0x80U) {
      // no status: this is the first data byte of one more event of the kind before
      status = t.status;
      --t.pos;
    }
    if (status < 0x80U) {
      t.done = true;      // there is no event before: broken
      return;
    }

    if (status == 0xFFU) {
      // a meta event: its type, its length, its data. The tempo and the end of the track are taken
      const std::uint32_t type   = byte(t);
      const std::uint32_t length = varlen(t);
      if (t.done || (type == 0x2FU)) {
        t.done = true;
        return;
      }
      if ((type == 0x51U) && (length >= 3U) && ((t.end - t.pos) >= 3U)) {
        const std::uint8_t* const p     = song_.file + t.pos;
        const std::uint32_t       tempo = (static_cast<std::uint32_t>(p[0]) << 16U) | detail::be16(p + 1);
        tempo_ = (tempo != 0U) ? tempo : tempo_;
      }
      skip(t, length);
      return;
    }
    if (status >= 0xF0U) {
      // a system exclusive message is left out; other system messages are not in a file
      if ((status == 0xF0U) || (status == 0xF7U)) {
        skip(t, varlen(t));
      }
      else {
        t.done = true;
      }
      return;
    }

    // an event of a channel: one data byte (program, pressure of the channel) or two
    t.status = static_cast<std::uint8_t>(status);
    const std::uint32_t ch     = status & 0x0FU;
    const std::uint32_t first  = byte(t) & 0x7FU;
    const std::uint32_t second = ((status & 0xE0U) == 0xC0U) ? 0U : (byte(t) & 0x7FU);
    if (t.done) {
      return;     // cut off within the event
    }
    switch (status & 0xF0U) {
      case 0x80U :
        note_off(ch, first);
        break;
      case 0x90U :
        if (second != 0U) {
          note_on(ch, first, second);
        }
        else {
          note_off(ch, first);      // a velocity of 0 is the end of the note
        }
        break;
      case 0xB0U :
        control(ch, first, second);
        break;
      case 0xC0U :
        channel_[ch].program = static_cast<std::uint8_t>(first);
        break;
      case 0xE0U :
        if (ch != drum_channel) {
          channel_[ch].bend = static_cast<std::int16_t>(static_cast<std::int32_t>((second << 7U) | first) - 8192);
          voices(ch, action_bend);
        }
        break;
      default :
        break;      // aftertouch
    }
  }


  // a key goes down: a note starts
  void note_on(std::uint32_t ch, std::uint32_t number, std::uint32_t velocity)
  {
    const bool    drums = (ch == drum_channel);
    const patch*  sound = nullptr;
    std::uint32_t pitch = number;
    if (drums) {
      // the drum of the key, at the key of the drum
      if ((bank_.drums != nullptr) && (bank_.kit != nullptr) && (number >= bank_.kit_first) &&
          ((number - bank_.kit_first) < bank_.kit_count)) {
        const drum& hit = bank_.kit[number - bank_.kit_first];
        if (hit.sound != no_drum) {
          sound = &bank_.drums[hit.sound];
          pitch = hit.key;
        }
      }
    }
    else if ((bank_.programs != nullptr) && (bank_.count != 0U)) {
      sound = &bank_.programs[(static_cast<std::uint32_t>(channel_[ch].program) * bank_.count) / 128U];
    }
    if (sound == nullptr) {
      return;
    }

    const std::size_t index = voice_for(ch, number);
    voice_type& v = voice_[index];
    v.base     = sound;
    v.stamp    = ++count_;
    v.channel  = static_cast<std::uint8_t>(ch);
    v.number   = static_cast<std::uint8_t>(number);
    v.velocity = static_cast<std::uint8_t>(velocity);
    v.held     = !drums;        // a drum ends by itself: its voice is free for the next note at once
    v.pedaled  = false;
    sound_[index] = *sound;
    shape(index);
    synth_.bend(index, drums ? 0 : bend_of(ch));
    synth_.note_on(index, sound_[index], pitch);
  }


  // a key goes up: its note ends, or the pedal holds it
  void note_off(std::uint32_t ch, std::uint32_t number)
  {
    for (std::size_t i = 0U; i < SID_VOICES; ++i) {
      voice_type& v = voice_[i];
      if (v.held && !v.pedaled && (v.channel == ch) && (v.number == number)) {
        if (channel_[ch].pedal) {
          v.pedaled = true;
        }
        else {
          release(i);
        }
        return;
      }
    }
  }


  // a controller of a channel
  void control(std::uint32_t ch, std::uint32_t number, std::uint32_t value)
  {
    channel_type& c = channel_[ch];
    switch (number) {
      case 1U :       // modulation wheel
        c.wheel = static_cast<std::uint8_t>(value);
        voices(ch, action_shape);
        break;
      case 6U :       // data entry: the range of the pitch bend [semitones], if that is the parameter chosen
        if ((c.rpn_high == 0U) && (c.rpn_low == 0U)) {
          c.range = static_cast<std::uint8_t>((value > range_max) ? static_cast<std::uint32_t>(range_max) : value);
          voices(ch, action_bend);
        }
        break;
      case 7U :       // volume
        c.volume = static_cast<std::uint8_t>(value);
        voices(ch, action_shape);
        break;
      case 11U :      // expression
        c.expression = static_cast<std::uint8_t>(value);
        voices(ch, action_shape);
        break;
      case 64U :      // the pedal that holds notes
        c.pedal = (value >= 64U);
        if (!c.pedal) {
          voices(ch, action_lift);
        }
        break;
      case 100U :     // the parameter the data entry sets
        c.rpn_low = static_cast<std::uint8_t>(value);
        break;
      case 101U :
        c.rpn_high = static_cast<std::uint8_t>(value);
        break;
      case 120U :     // all sound off, all notes off
      case 123U :
        voices(ch, action_end);
        break;
      case 121U :     // reset of the controllers; volume and program stay
        c.bend       = 0;
        c.expression = 127U;
        c.wheel      = 0U;
        c.rpn_high   = 127U;
        c.rpn_low    = 127U;
        c.pedal      = false;
        voices(ch, action_lift);
        voices(ch, action_shape);
        voices(ch, action_bend);
        break;
      default :
        break;
    }
  }


  // do something to all voices of a channel, also to those whose note fades
  void voices(std::uint32_t ch, action_type action)
  {
    for (std::size_t i = 0U; i < SID_VOICES; ++i) {
      const voice_type& v = voice_[i];
      if ((v.base == nullptr) || (v.channel != ch)) {
        continue;
      }
      switch (action) {
        case action_shape :
          shape(i);
          break;
        case action_bend :
          if (ch != drum_channel) {
            synth_.bend(i, bend_of(ch));
          }
          break;
        case action_lift :
          if (v.pedaled) {
            release(i);
          }
          break;
        default :
          if (v.held) {
            release(i);
          }
          break;
      }
    }
  }


  // the voice for a new note: the one that plays this key of the channel, else the one whose note has ended the
  // longest time ago (a voice that has not played is first), else the one of the oldest note
  std::size_t voice_for(std::uint32_t ch, std::uint32_t number) const
  {
    std::size_t best = 0U;
    for (std::size_t i = 0U; i < SID_VOICES; ++i) {
      const voice_type& v = voice_[i];
      const voice_type& b = voice_[best];
      if (v.held && (v.channel == ch) && (v.number == number)) {
        return i;
      }
      if ((v.held != b.held) ? b.held : ((count_ - v.stamp) > (count_ - b.stamp))) {
        best = i;
      }
    }
    return best;
  }


  // the note of a voice ends: it goes into its release
  void release(std::size_t index)
  {
    voice_type& v = voice_[index];
    synth_.note_off(index);
    v.held    = false;
    v.pedaled = false;
    v.stamp   = ++count_;
  }


  // the pitch bend of a channel [1 / 256 semitone]
  std::int32_t bend_of(std::uint32_t ch) const
  {
    return (static_cast<std::int32_t>(channel_[ch].bend) * static_cast<std::int32_t>(channel_[ch].range)) / 32;     // * 256 / 8192
  }


  // the loudness and the vibrato of the note of a voice, the way its channel is set. The synth takes them
  // within a ms, so they also move a note that sounds
  void shape(std::size_t index)
  {
    const voice_type& v = voice_[index];
    if (v.base == nullptr) {
      return;
    }
    const channel_type& c = channel_[v.channel];
    // General MIDI: the loudness goes by the square of the velocity, of the volume and of the expression
    const std::uint32_t touch = static_cast<std::uint32_t>(v.velocity) * v.velocity;
    const std::uint32_t fader = static_cast<std::uint32_t>(c.volume) * c.expression;
    const std::uint32_t gain  = (touch * ((fader * fader) / full)) / full;      // 0 .. full
    sound_[index].level = static_cast<std::uint8_t>(((static_cast<std::uint32_t>(v.base->level) * gain) + (full / 2U)) / full);

    // the wheel adds vibrato, up to half a semitone; a sound without an LFO gets one of 5.5 Hz
    const bool wheel = (c.wheel != 0U) && (v.channel != drum_channel);
    sound_[index].vibrato  = static_cast<std::uint16_t>(v.base->vibrato + (wheel ? ((static_cast<std::uint32_t>(c.wheel) * 50U) / 127U) : 0U));
    sound_[index].lfo_rate = (wheel && (v.base->lfo_rate == 0U)) ? static_cast<std::uint8_t>(55U) : v.base->lfo_rate;
  }
};

} // namespace midi


/**
 * Play a MIDI file on an open output; returns when it is queued
 * \param out The output, open with the sample rate to play at
 * \param file The MIDI file
 * \param size Size of the file [bytes]
 * \param loops Times the song plays (0 = for ever: never returns)
 * \return False if the output is not open, the file is no MIDI file this player takes, or the device failed
 */
inline bool play_midi(output& out, const std::uint8_t* file, std::size_t size, std::uint32_t loops = 1U)
{
  midi::info tune;
  if ((out.rate() == 0U) || !midi::parse(file, size, tune)) {
    return false;
  }
  midi::player music(out.rate(), tune, loops);
  return out.play(music);
}

} // namespace sid

#endif  // _SID_EXT_MIDI_H_
