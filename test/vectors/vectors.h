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
// \brief sid tests: the MP3 bit streams of test/vectors and what the decoder makes of them
//        The size of each file and what mp3mote::decoder gives for it: sample rate and channels of its last
//        frame, the stereo frames, and the CRC-32 of these frames (the samples as two bytes, the low one
//        first). The decoder computes the same on every processor, so this is the sound of a microcontroller
//        as well; every sample is within one step of the reference decoder of the standard. This table is
//        written by tools/mp3_conformance.py, which compares every sample with the reference first: do not
//        edit it by hand.
//
///////////////////////////////////////////////////////////////////////////////

#ifndef _SID_TEST_VECTORS_H_
#define _SID_TEST_VECTORS_H_

#include <cstddef>
#include <cstdint>


namespace vectors {

typedef struct tag_vector_type {
  const char*     name;           // the file is <name>.bit
  std::uint32_t   bytes;          // its size
  std::uint32_t   rate;           // sample rate [Hz]; 0: this is no layer III stream of the table, no sound comes out
  std::uint32_t   channels;
  std::uint32_t   frames;         // stereo frames the decoder gives
  std::uint32_t   crc;            // CRC-32 of the frames
} vector_type;

static const vector_type list[] = {
  // vectors: begin
  { "l3-compl",               41495U, 48000U, 1U, 248832U, 0x830BBF66U },
  { "l3-he_32khz",            95760U, 32000U, 1U, 172800U, 0xC7F3B40EU },
  { "l3-he_44khz",           166661U, 44100U, 1U, 472320U, 0x739CCB10U },
  { "l3-he_48khz",            63840U, 48000U, 1U, 172800U, 0xC7F3B40EU },
  { "l3-he_free",             26645U,     0U, 0U,      0U, 0x00000000U },
  { "l3-he_mode",             53498U, 44100U, 1U, 147456U, 0x708E515EU },
  { "l3-hecommon",            12538U, 44100U, 2U,  34560U, 0x0E779988U },
  { "l3-si",                  24659U, 44100U, 1U, 135936U, 0x6135A41BU },
  { "l3-si_block",            13374U, 44100U, 1U,  73728U, 0xC7CD44EDU },
  { "l3-si_huff",             15673U, 44100U, 1U,  86400U, 0xAB8C329CU },
  { "l3-sin1k0db",           133120U, 44100U, 2U, 362880U, 0x0ADD92D6U },
  { "l3-test45",             391105U, 22050U, 2U, 473472U, 0xC1F426D1U },
  { "l3-test46",             130613U, 22050U, 2U, 144000U, 0xC1A9909EU },
  { "M2L3_bitrate_16_all",   154224U, 16000U, 1U, 274176U, 0x809FBC71U },
  { "M2L3_bitrate_22_all",   111908U, 22050U, 1U, 274176U, 0xE5A8ABC6U },
  { "M2L3_bitrate_24_all",   102816U, 24000U, 1U, 274176U, 0x0ECF928DU },
  { "M2L3_compl24",           81408U, 24000U, 1U, 122112U, 0x6484FA14U },
  { "M2L3_noise",            120999U, 22050U, 2U, 222336U, 0x54B50EFFU },
  { "ILL4_ext_id1",            1152U,     0U, 0U,      0U, 0x00000000U },
  { "ILL4_sync",               1152U,     0U, 0U,      0U, 0x00000000U },
  { "ILL4_wrong_length1",      1152U,     0U, 0U,      0U, 0x00000000U },
  { "ILL4_wrong_length2",      1152U,     0U, 0U,      0U, 0x00000000U },
  { "ILL4_wrongcrc",           1152U,     0U, 0U,      0U, 0x00000000U },
  // vectors: end
};

static const std::size_t count = sizeof(list) / sizeof(list[0]);

} // namespace vectors

#endif  // _SID_TEST_VECTORS_H_
