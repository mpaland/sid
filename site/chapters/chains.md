# Chains of modules

Everything that makes sound in sid is a [source](../../readme.md#sources-and-the-output), and a module that changes or measures sound - the equalizer, an effect, a level meter - is a source around another source. So modules are chained by making each one with the one before it, and the output plays the last one. This chapter shows a chain of four, how it works, what can be a link, in which order, and what a chain costs.

<!-- player: 25_equalizer -->

[Example 25](../../examples/25_equalizer.cpp): an MP3 jingle through an equalizer, a reverb and a level meter. Every round has another profile of the equalizer - flat, rock, jazz, vocal, small speaker, piezo - and in the last one a lifted band wanders from 63 Hz up to 8 kHz.

## A chain of four

```
MP3 player  ->  equalizer  ->  reverb  ->  level meter  ->  output
```

In the program the chain is four lines. Each module gets the one before it, and the last one is what the output plays:

```cpp
#include "sid/src/ext/equalizer.h"
#include "sid/src/ext/fx.h"
#include "sid/src/ext/meter.h"
#include "sid/src/ext/mp3mote.h"

static std::uint8_t ram[sid::mp3mote::ram_size];              // working memory of the MP3 decoder

sid::mp3mote::info clip;
if (sid::mp3mote::parse(jingle, sizeof(jingle), clip) && out.open(clip.rate)) {
  sid::mp3mote::player music(ram, sizeof(ram), clip, 0U);     // the jingle, for ever
  sid::equalizer       tone(out.rate(), music);               // plays the player
  sid::reverb<>        room(out.rate(), tone);                // plays the equalizer
  sid::meter           vu(out.rate(), room);                  // plays the reverb: the end of the chain

  tone.set(sid::eq::rock);                                    // every module keeps its own settings
  room.set_mix(255U, 48U);
  for (;;) {
    out.play(vu, 50U);                                        // the last one is played
    show_bar((vu.level() * 10U) / 255U);                      // and each one is still there to ask
    if (button()) {
      tone.set(sid::eq::jazz);                                // or to change, while the sound plays
    }
  }
}
```

| Link | Module                                                        | What it does here                              | RAM                                 |
| ---- | ------------------------------------------------------------- | ---------------------------------------------- | ----------------------------------- |
| 1    | [`sid::mp3mote::player`](../../readme.md#mp3-decoder-extension) | decodes the jingle from the flash, in a loop   | 28 bytes and its buffer of 13.4 KB  |
| 2    | [`sid::equalizer`](../../readme.md#equalizer-extension)         | lifts and lowers eight bands after a profile   | 384 bytes                           |
| 3    | [`sid::reverb<>`](../../readme.md#effects-extension)            | puts the sound into a room                     | 1184 bytes                          |
| 4    | [`sid::meter`](../../readme.md#level-meter-extension)           | measures what goes to the output               | 72 bytes                            |

## How a chain works

- **The sound is pulled.** The output asks the last module for frames, 64 at a time (`SID_CHUNK_FRAMES`). That module asks the one before it, and so on up to the one that makes the sound. On the way back every module changes the frames in the buffer they came in: there is no buffer between two links and nothing is copied.
- **The last module is played.** `out.play(vu)` plays the whole chain. `out.play(tone)` would play the player and the equalizer, without the room and without a level: a chain ends where it is played.
- **Every module stays itself.** A link is an object with a name. Its settings are changed and its values are read between two calls of `play()`, so a chain that is watched or steered is played in slices: `out.play(vu, 50U)`.
- **The end goes down the chain.** A module ends when its source has ended. An effect plays on until it has faded, then it ends too, so nothing is cut off. A chain around a source that never ends - a player in a loop, the synthesizer - never ends: it is played for a time.
- **Nobody owns anybody.** A module keeps a reference to its source, nothing more. All links are objects of the application and stay valid while the chain plays: static, on the stack or members of a class, declared in the order of the chain.
- **One sample rate.** Every link is made for the sample rate of the output, `out.rate()`; nothing is resampled. With an MP3 file the file says the rate: the output is opened with `clip.rate` first, then the chain is made.
- **One task.** A chain is called from the task that plays it, and so are the functions of its links.

## The order of the links

The links are computed in the order of the chain, and each one hears only what the ones before it made.

- **Equalizer before reverb**: the room gets the sound as the profile made it. After the reverb the equalizer would change the room as well - which is right for the profiles of the hardware: `sid::eq::small_speaker` and `sid::eq::piezo` correct what the board drives, so they belong at the end, behind everything that is to be heard through that speaker.
- **The level meter where the level is asked for**: at the end it shows what goes to the device, with `clipped()` for sound that hit full scale. Right behind the player it would show the level of the music, whatever the equalizer does to it. A chain can have two.
- **Room for what is added**: a link that lifts or adds makes the sound louder, and the sum is clipped at full scale. The preamp of the equalizer and the mix of an effect (`set_mix(dry, wet)`) make the room. In the example the reverb adds a fifth of the room to the sound of the equalizer, and the profiles bring their own preamp.
- **Stereo**: equalizer and meters keep the two channels apart. Chorus, delay and reverb take the mean of both as their input and add a stereo effect to the sound, which stays as it was.

## What can be a link

| Kind                                   | Modules                                                                                                                                                                             |
| -------------------------------------- | ----------------------------------------------------------------------------------------------------------------------------------------------------------------------------------- |
| the begin: makes sound                 | `sid::tone`, `sid::melody`, `sid::pcm`, `sid::synth`, `sid::sequencer`, `sid::jam`, `sid::mod::player`, `sid::midi::player`, `sid::mp3mote::player`, `sid::rtttl::player`, `sid::sfx::player` |
| a link: plays one source               | `sid::equalizer`, `sid::chorus<>`, `sid::delay<>`, `sid::reverb<>`, `sid::meter`, `sid::spectrum_meter<>`                                                                                       |
| a joint: plays several sources at once | `sid::mixer<N>`                                                                                                                                                                                 |

A [mixer](../../readme.md#mixer-extension) joins chains: each of its inputs can be the end of a chain, and the mixer itself can be the begin of the next one. It is the one module with a buffer of its own, 256 bytes on the stack, for the input it adds to the sum. Music with its profile, a beep of the application that does not go through the equalizer, and one level meter for both:

```cpp
sid::equalizer tone(out.rate(), music);         // the music with its profile
sid::tone      beep(out.rate());
sid::mixer<2>  mix(true);                       // never ends
mix.add(tone, 200U);                            // a chain as an input
sid::meter     vu(out.rate(), mix);             // the mixer as the begin of the next chain
for (;;) {
  if (button()) {
    beep.set(880U, 100U);
    mix.add(beep);                              // beside the music, as it is
  }
  out.play(vu, 20U);
}
```

## A link of your own

A link is a class with one function: it asks its source for the frames and changes them. This one swaps left and right:

```cpp
class swap : public sid::source
{
private:
  sid::source& src_;

public:
  explicit swap(sid::source& src)
    : src_(src)
  { }

  virtual std::size_t render(std::int16_t* stereo, std::size_t frames)
  {
    const std::size_t got = src_.render(stereo, frames);      // the frames of the link before
    for (std::size_t n = 0U; n < got; ++n) {
      const std::int16_t left = stereo[n * 2U];
      stereo[n * 2U]        = stereo[(n * 2U) + 1U];
      stereo[(n * 2U) + 1U] = left;
    }
    return got;                                               // fewer than asked for: the source has ended
  }
};

swap        turned(music);
sid::meter  vu(out.rate(), turned);
```

[Example 04](../../examples/04_custom_source.cpp) has a generator and an echo made this way.

## Sound that no source plays

A radio does not play a source: the bytes of the stream come from the network, the decoder gives blocks of sound, and the application writes them to its output. The modules that measure or shape have a second form for that, without a source, and the chain is the order of the calls:

```cpp
sid::mp3mote::decoder mp3(ram, sizeof(ram));
std::int16_t          block[sid::mp3mote::frames_max * 2U];
sid::equalizer        tone(44100U);             // no source
sid::meter            vu(44100U);               // no source
tone.set(sid::eq::small_speaker);
for (;;) {
  const std::size_t frames = mp3.read(block, sid::mp3mote::frames_max);
  if (frames != 0U) {
    if (mp3.rate() != tone.rate()) {
      tone.set_rate(mp3.rate());                // the stream says its rate
    }
    tone.process(block, frames);                // the frames, changed in place
    vu.add(block, frames);                      // measured
    dac.write(block, frames);
  }
  else {
    have -= mp3.write(bytes, have);             // the decoder wants more of the stream
  }
}
```

`sid::equalizer::process()`, `sid::meter::add()` and `sid::spectrum_meter<>::add()` take frames this way. The effects are sources only. A stream that is to go through a reverb, or through an output of sid, is made a source of its own, a class of twenty lines around the decoder: `file_source` of [example 24](../../examples/24_mp3.cpp) is one. After that it is the begin of a chain like any other.

## What a chain costs

- **RAM**: the sum of its links, and nothing for the chain itself. The four of the example are 1668 bytes and the buffer of the MP3 decoder, 15.0 KB together.
- **Computing**: the sum of its links too. A link adds one call per 64 frames, which is nothing beside its work.
- **Stack**: the calls nest, one in the other, but their frames are small: 24 to 96 bytes per link on a Cortex-M4. A link does its work when the one before it has returned, so the large ones - the 0.8 KB of the MP3 decoder, the 0.7 KB of the equalizer - are not on the stack at the same time.
- **Code**: only what is used. A module that is not in the chain is not in the program.
