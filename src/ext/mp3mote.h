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
// \brief sid extension: mp3mote, a small MP3 decoder for streams and for clips
//        Layer III of MPEG-1, MPEG-2 and MPEG-2.5: all sample rates from 8000 to 48000 Hz, all bit rates of the
//        table, constant and variable, mono, stereo and joint stereo. Not decoded: layer I and II, and the free
//        format (a bit rate that is not in the table).
//        Integer only, no heap: the decoder computes in 32 bit integers (one product of 64 bit) and keeps all it
//        needs in a buffer of mp3mote::ram_size bytes (13.4 KB) the application gives it; it takes less than 1 KB
//        of the stack. The buffer is free again when the decoder is not used.
//          mp3mote::decoder(ram, size)       bytes in, frames out: for a stream (a radio station) or a file
//            write(data, size)               takes bytes until it has a frame of the stream: returns how many
//            read(stereo, frames)            gives the sound of that frame, in parts of any size; 0: write() again
//            end()                           no more bytes will come: the last frame counts; what comes later is a
//                                            new stream
//            rate(), channels(), kbps()      of the sound that read() gave last
//          mp3mote::parse(file, size, clip)  checks a file in memory: sample rate, channels, length
//          mp3mote::player(ram, size, clip)  a file in memory (flash or RAM) as a source: nothing is copied
//          sid::play_mp3(out, ram, size, file, file_size)    opens the output with the rate of the file, plays it
//        The decoder finds the frames by itself: it passes over an ID3 tag at the begin (up to 1 MB), over the
//        frame with the name of the encoder (Xing, Info) and over anything that is no frame, and it starts again
//        behind damage. A frame with a wrong check sum (CRC) is not played. What comes out is always stereo, a mono
//        stream has the same sound left and right. The sound is 529 frames late (the delay of the decoder);
//        what an encoder adds at the begin and the end of a file is played as it is.
//        Checked with the bit streams of the standard (ISO/IEC 11172-4), see test/vectors: every sample is
//        within one step of the reference decoder.
//        The arithmetic is the same on every processor - integers of 32 bits, products of 64 bits - and gives
//        the same samples with every compiler: a test on a PC tests what a microcontroller computes.
//        One task: write(), read() and end() are called from the same task.
//
//          static std::uint8_t   ram[sid::mp3mote::ram_size];
//          sid::mp3mote::decoder mp3(ram, sizeof(ram));
//          std::int16_t          block[256U * 2U];
//          for (;;) {
//            const std::size_t frames = mp3.read(block, 256U);
//            if (frames != 0U) {
//              play(block, frames, mp3.rate());                // the sound
//            }
//            else {
//              have -= mp3.write(bytes, have);                 // more of the stream (and move the rest up)
//            }
//          }
//
//          sid::play_mp3(out, ram, sizeof(ram), jingle, sizeof(jingle));     // a clip in the flash
//
///////////////////////////////////////////////////////////////////////////////

#ifndef _SID_EXT_MP3MOTE_H_
#define _SID_EXT_MP3MOTE_H_

#include <cstring>
#include <new>

#include "../source.h"


namespace sid {
namespace mp3mote {

namespace detail {

// tables: made by tools/mp3_tables.py, do not edit

// single values
struct number
{
  static const std::int32_t  first       = 5;               // bits of the first step of the Huffman lookup
  static const std::int32_t  count1_b    = 28;              // where table B of the quadruples begins
  static const std::int32_t  gain_0      = 1073741824;      // 2^(0/4) .. 2^(3/4), Q30
  static const std::int32_t  gain_1      = 1276901417;
  static const std::int32_t  gain_2      = 1518500250;
  static const std::int32_t  gain_3      = 1805811301;
  static const std::int32_t  four_thirds = 1431655765;      // 4/3 and 2/9, Q30: (1 + f)^(4/3) is 1 + f (4/3 + f 2/9)
  static const std::int32_t  two_ninths  = 238609294;
  static const std::uint32_t cos_10      = 4229717092U;     // cosines of the transform of 9 values [degrees], Q32
  static const std::uint32_t cos_20      = 4035949075U;
  static const std::uint32_t cos_30      = 3719550787U;
  static const std::uint32_t cos_40      = 3290135830U;
  static const std::uint32_t cos_50      = 2760751762U;
  static const std::uint32_t cos_70      = 1468965330U;
  static const std::uint32_t cos_80      = 745813244U;
  static const std::uint32_t cos_45      = 3037000500U;     // of the transform of 8 values, Q32
  static const std::uint32_t tan_11      = 854322113U;
  static const std::uint32_t sin_22      = 1643612827U;
  static const std::uint32_t sec_1       = 2189555340U;     // 1 / (2 cos(n pi / 16)), Q32; sec_6 less 1.0, sec_7 an 8th of it
  static const std::uint32_t sec_2       = 2324419551U;
  static const std::uint32_t sec_3       = 2582756623U;
  static const std::uint32_t sec_5       = 3865368446U;
  static const std::uint32_t sec_6       = 1316677908U;
  static const std::uint32_t sec_7       = 1375954754U;
};


// Huffman code books: an entry is a pair of values (bits 0 .. 3 the first, 4 .. 7 the second) with the
// bits of its code in this step (bits 8 .. 11), or with bit 15 the next step: its bits (0 .. 2) and its place
inline const std::uint16_t* table_huffman()
{
  static const std::uint16_t data[2108] = {
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0, 0,
    785, 785, 785, 785, 784, 784, 784, 784, 513, 513, 513, 513, 513, 513, 513, 513,
    256, 256, 256, 256, 256, 256, 256, 256, 256, 256, 256, 256, 256, 256, 256, 256,
    33025, 1313, 1298, 1282, 785, 785, 785, 785, 784, 784, 784, 784, 769, 769, 769, 769,
    256, 256, 256, 256, 256, 256, 256, 256, 256, 256, 256, 256, 256, 256, 256, 256,
    290, 288, 33025, 1313, 1298, 1282, 769, 769, 769, 769, 529, 529, 529, 529, 529, 529,
    529, 529, 528, 528, 528, 528, 528, 528, 528, 528, 512, 512, 512, 512, 512, 512,
    512, 512, 290, 288, 33025, 33074, 33105, 33121, 785, 785, 785, 785, 784, 784, 784, 784,
    769, 769, 769, 769, 256, 256, 256, 256, 256, 256, 256, 256, 256, 256, 256, 256,
    256, 256, 256, 256, 33041, 275, 33057, 291, 307, 306, 561, 560, 515, 546, 289, 274,
    288, 258, 33025, 33057, 1329, 1299, 1314, 1312, 1057, 1057, 1042, 1042, 1026, 1026, 784, 784,
    784, 784, 529, 529, 529, 529, 529, 529, 529, 529, 769, 769, 769, 769, 768, 768,
    768, 768, 33041, 306, 307, 304, 291, 259, 33027, 33186, 33233, 33297, 1298, 33329, 1041, 1041,
    784, 784, 784, 784, 769, 769, 769, 769, 256, 256, 256, 256, 256, 256, 256, 256,
    256, 256, 256, 256, 256, 256, 256, 256, 33090, 33121, 33137, 849, 789, 33153, 773, 33169,
    597, 596, 581, 565, 339, 324, 338, 293, 336, 323, 308, 307, 33217, 577, 532, 516,
    322, 292, 33250, 33281, 576, 562, 547, 560, 305, 275, 33313, 289, 259, 290, 288, 258,
    33028, 33203, 33265, 33313, 1057, 1057, 1042, 1042, 529, 529, 529, 529, 529, 529, 529, 529,
    784, 784, 784, 784, 769, 769, 769, 769, 512, 512, 512, 512, 512, 512, 512, 512,
    33153, 1077, 33185, 1106, 1061, 1104, 849, 849, 789, 789, 1091, 1076, 1029, 1075, 834, 834,
    33169, 340, 341, 325, 339, 324, 804, 833, 532, 532, 832, 772, 818, 803, 33282, 290,
    561, 531, 560, 515, 288, 258, 33027, 33122, 33170, 33201, 33217, 1329, 1299, 33233, 1314, 1312,
    1057, 1057, 1042, 1042, 1026, 1026, 785, 785, 785, 785, 784, 784, 784, 784, 769, 769,
    769, 769, 768, 768, 768, 768, 33089, 851, 821, 33105, 836, 850, 805, 849, 341, 340,
    325, 336, 533, 579, 564, 33153, 261, 320, 578, 548, 563, 516, 321, 276, 306, 291,
    304, 259, 33025, 33345, 33507, 33602, 33633, 33649, 1041, 1041, 784, 784, 784, 784, 769, 769,
    769, 769, 256, 256, 256, 256, 256, 256, 256, 256, 256, 256, 256, 256, 256, 256,
    256, 256, 33042, 33235, 33075, 33138, 33170, 33217, 887, 886, 871, 885, 855, 870, 628, 628,
    583, 613, 598, 627, 567, 612, 33201, 566, 341, 325, 370, 295, 33297, 775, 806, 33313,
    864, 33329, 625, 625, 326, 368, 340, 339, 309, 324, 33363, 33458, 535, 535, 867, 866,
    33425, 849, 789, 33441, 338, 293, 323, 308, 609, 534, 518, 33489, 336, 261, 33569, 33585,
    833, 788, 772, 818, 803, 816, 322, 292, 307, 320, 561, 531, 515, 546, 289, 274,
    288, 258, 33025, 33267, 33346, 33427, 33505, 33569, 33585, 1298, 1057, 1057, 1312, 1282, 785, 785,
    785, 785, 784, 784, 784, 784, 769, 769, 769, 769, 512, 512, 512, 512, 512, 512,
    512, 512, 33041, 33186, 33059, 33138, 887, 886, 871, 855, 870, 884, 839, 33121, 373, 341,
    33169, 627, 567, 612, 357, 342, 33218, 626, 551, 33249, 596, 581, 595, 565, 326, 368,
    535, 535, 881, 775, 867, 822, 774, 33329, 324, 338, 33377, 550, 33409, 609, 33393, 337,
    293, 336, 354, 352, 534, 534, 789, 835, 773, 33489, 834, 804, 308, 307, 33522, 33553,
    577, 532, 576, 516, 306, 291, 305, 275, 33601, 290, 304, 259, 33025, 33171, 33249, 33331,
    33394, 33426, 33473, 33489, 33505, 1329, 1299, 1314, 1057, 1057, 1042, 1042, 1312, 1282, 1024, 1024,
    785, 785, 785, 785, 784, 784, 784, 784, 769, 769, 769, 769, 33043, 33122, 33105, 871,
    885, 855, 870, 884, 839, 854, 375, 374, 613, 627, 33153, 626, 311, 341, 807, 868,
    838, 881, 791, 33233, 867, 822, 368, 263, 33266, 33313, 596, 581, 580, 33297, 352, 336,
    354, 294, 534, 534, 865, 774, 851, 821, 850, 805, 593, 533, 579, 564, 33457, 578,
    548, 577, 261, 320, 307, 276, 306, 291, 33521, 259, 260, 304, 33025, 34849, 35249, 35460,
    35602, 35666, 35697, 35713, 1041, 1041, 1040, 1040, 769, 769, 769, 769, 256, 256, 256, 256,
    256, 256, 256, 256, 256, 256, 256, 256, 256, 256, 256, 256, 33042, 34485, 33073, 33925,
    34180, 34371, 33089, 33716, 33105, 33572, 33121, 33412, 33140, 33331, 33265, 1279, 1278, 1277, 1262, 1276,
    1261, 1275, 1215, 1260, 1229, 33313, 974, 974, 989, 989, 33281, 478, 33297, 479, 495, 463,
    506, 414, 33393, 1003, 958, 1017, 927, 942, 987, 957, 431, 476, 1272, 1167, 1228, 33537,
    1256, 33553, 895, 895, 941, 941, 1242, 1227, 1212, 1135, 1014, 1014, 490, 489, 503, 487,
    1166, 1269, 1241, 1181, 1119, 1150, 1226, 1211, 1268, 1103, 33697, 1087, 1011, 1011, 1240, 1165,
    428, 366, 1266, 1071, 33841, 1264, 33857, 1210, 33873, 1252, 33889, 1251, 1179, 33905, 1009, 1009,
    799, 799, 486, 457, 412, 485, 471, 381, 396, 365, 441, 426, 1039, 1039, 1451, 1374,
    1358, 1480, 1494, 1342, 1070, 1070, 1506, 1504, 1249, 1249, 1054, 1054, 1294, 1493, 1373, 1479,
    1404, 1492, 1464, 1419, 1357, 1449, 1434, 1478, 1132, 1132, 1235, 1235, 34305, 1234, 1069, 1233,
    1147, 34321, 34337, 1084, 34353, 1204, 797, 797, 1232, 1037, 1192, 1162, 317, 439, 453, 348,
    409, 423, 378, 377, 34433, 34449, 963, 962, 812, 949, 34465, 961, 452, 332, 438, 363,
    347, 408, 1308, 34737, 1292, 34753, 34769, 1459, 1339, 34785, 1458, 34801, 1354, 34817, 1353, 34833,
    1067, 1067, 1201, 1201, 1051, 1051, 1456, 1291, 1385, 1444, 1443, 1338, 1429, 1369, 1186, 1186,
    1066, 1066, 393, 448, 331, 422, 362, 407, 392, 421, 346, 406, 391, 376, 375, 359,
    34866, 35123, 34898, 34947, 35010, 35059, 673, 538, 34929, 522, 416, 390, 872, 916, 569, 569,
    915, 901, 856, 886, 658, 553, 35041, 643, 373, 343, 568, 568, 870, 884, 839, 869,
    854, 823, 913, 793, 35185, 35201, 35217, 898, 808, 897, 400, 265, 388, 328, 295, 35233,
    356, 326, 35268, 35395, 1139, 1138, 881, 881, 791, 791, 1109, 1136, 1031, 1123, 1078, 1108,
    1093, 1122, 1062, 1107, 536, 536, 896, 776, 865, 790, 864, 774, 35585, 1106, 1061, 1104,
    849, 849, 789, 789, 1091, 1076, 1029, 1090, 1060, 1075, 833, 833, 309, 324, 532, 35633,
    35649, 561, 320, 260, 306, 291, 531, 560, 515, 546, 289, 274, 288, 258, 33025, 33893,
    34293, 34548, 34708, 34833, 34947, 35027, 35106, 35154, 35202, 35233, 35265, 35281, 35313, 1314, 1313, 1298,
    1312, 1282, 785, 785, 785, 785, 1040, 1040, 1025, 1025, 768, 768, 768, 768, 33041, 33605,
    33057, 33428, 33073, 33284, 33092, 33219, 1279, 1278, 1263, 1277, 1006, 1006, 1247, 1276, 1231, 1261,
    1246, 1275, 959, 959, 1260, 1230, 989, 1018, 943, 1003, 958, 988, 973, 1017, 1183, 1198,
    1243, 1213, 1272, 1167, 1228, 1257, 1182, 1271, 1151, 1242, 1197, 1227, 1270, 33409, 490, 496,
    1212, 1135, 33553, 33569, 1119, 1255, 1150, 1226, 1196, 1211, 33585, 1268, 1103, 1267, 1087, 1165,
    488, 398, 501, 473, 413, 472, 1390, 1522, 1327, 33857, 1521, 1311, 1481, 1436, 1509, 1466,
    1451, 1374, 1495, 1405, 1508, 1358, 1480, 1420, 1507, 1494, 1389, 1342, 1465, 1435, 1506, 1450,
    1326, 1505, 1310, 33873, 1493, 1373, 486, 271, 480, 270, 34145, 34161, 1357, 34177, 34193, 34209,
    1341, 1325, 34225, 1489, 1463, 1403, 1309, 34241, 1372, 1448, 1418, 1476, 1356, 1462, 1387, 34257,
    1475, 1340, 1447, 1402, 1386, 34273, 1068, 1068, 1474, 1461, 455, 380, 468, 440, 395, 425,
    410, 454, 364, 467, 466, 464, 453, 269, 409, 448, 268, 432, 1371, 1473, 1432, 1417,
    1308, 1460, 1355, 1446, 1459, 1431, 1083, 1083, 1401, 1416, 1458, 1445, 1067, 1067, 1370, 1457,
    1051, 1051, 1291, 1430, 1385, 1444, 1354, 1415, 1400, 1443, 1082, 1082, 1173, 1113, 1186, 1066,
    1185, 1050, 34673, 1158, 1128, 1172, 1097, 1171, 1081, 34689, 1157, 1112, 416, 266, 375, 400,
    1170, 1142, 1127, 1065, 793, 793, 1169, 1033, 1156, 1096, 1141, 1111, 1155, 1080, 1126, 1140,
    34850, 34883, 642, 552, 641, 536, 839, 896, 776, 869, 854, 883, 823, 868, 882, 807,
    838, 881, 853, 791, 35009, 867, 368, 263, 822, 852, 837, 866, 806, 865, 35089, 851,
    352, 262, 534, 35137, 594, 549, 309, 324, 593, 533, 35185, 579, 336, 261, 564, 578,
    548, 563, 276, 35249, 321, 320, 306, 291, 35297, 305, 260, 304, 275, 259, 33025, 33617,
    34785, 35316, 35521, 35650, 35697, 35713, 1041, 1041, 1040, 1040, 769, 769, 769, 769, 256, 256,
    256, 256, 256, 256, 256, 256, 256, 256, 256, 256, 256, 256, 256, 256, 33041, 33235,
    33060, 33185, 1278, 1263, 1277, 1247, 1276, 1231, 1275, 1215, 1018, 1018, 1199, 1273, 1183, 1167,
    1016, 1016, 33202, 511, 759, 639, 758, 623, 33297, 1012, 847, 831, 783, 33313, 559, 559,
    501, 351, 499, 33332, 33457, 33505, 1262, 33537, 1259, 1244, 33553, 1258, 1228, 33569, 33585, 1196,
    33601, 1253, 987, 987, 33473, 493, 492, 33489, 462, 477, 414, 33521, 430, 413, 478, 446,
    461, 445, 474, 429, 487, 458, 412, 471, 33634, 34134, 33665, 753, 543, 33681, 498, 496,
    33701, 33956, 1257, 1257, 1483, 1468, 1512, 1422, 1497, 1406, 1467, 1496, 1421, 1510, 1134, 1134,
    1225, 1225, 1466, 1451, 1374, 1405, 1252, 1252, 1358, 1480, 1164, 1164, 1251, 1251, 1238, 1238,
    1389, 1465, 34081, 1054, 1101, 34097, 1207, 34113, 830, 830, 1248, 1038, 1237, 1117, 1223, 1148,
    1236, 1208, 411, 426, 395, 410, 379, 269, 34641, 34657, 34673, 1744, 34689, 34705, 34721, 1731,
    34737, 1729, 1548, 34753, 1326, 1326, 1762, 1761, 1597, 1746, 1581, 1565, 1715, 34769, 1489, 1489,
    1612, 1718, 1596, 1658, 1474, 1474, 1580, 1627, 1564, 1728, 1716, 1611, 1702, 1642, 1339, 1339,
    1701, 1626, 1458, 1458, 1323, 1323, 1457, 1457, 1307, 1307, 1712, 1547, 1686, 1641, 1700, 1610,
    1671, 1656, 1338, 1338, 1699, 1685, 1442, 1442, 425, 454, 364, 467, 453, 348, 424, 394,
    409, 452, 363, 423, 437, 408, 393, 407, 377, 392, 34805, 35108, 35057, 1306, 35073, 1353,
    35089, 1398, 1066, 1066, 1185, 1185, 1440, 1290, 1427, 1337, 1413, 1368, 1170, 1170, 1065, 1065,
    1383, 1424, 1169, 1169, 1049, 1049, 1289, 1412, 1352, 1367, 1411, 1336, 345, 390, 360, 375,
    404, 373, 35233, 1064, 35249, 1153, 1048, 1032, 35265, 1139, 1079, 35281, 1138, 1063, 35297, 1136,
    881, 881, 358, 386, 372, 327, 384, 357, 342, 356, 326, 341, 1047, 35441, 35457, 35473,
    1062, 1121, 1046, 35489, 1077, 35505, 1106, 1061, 789, 789, 1105, 1104, 263, 355, 310, 340,
    325, 354, 352, 262, 339, 324, 35539, 35602, 835, 820, 773, 834, 804, 819, 577, 577,
    532, 35633, 562, 547, 320, 260, 561, 531, 35681, 546, 304, 259, 289, 274, 288, 258,
    33027, 33090, 33138, 33186, 33218, 33249, 1279, 1279, 33557, 33925, 34193, 34500, 34644, 34772, 34931, 34995,
    35075, 35154, 35186, 35233, 35249, 1313, 1298, 35281, 1041, 1041, 1040, 1040, 1025, 1025, 1024, 1024,
    1022, 1007, 1021, 991, 1020, 975, 1019, 959, 687, 33121, 671, 655, 506, 505, 33169, 639,
    758, 623, 504, 503, 757, 607, 756, 591, 755, 575, 754, 559, 33265, 33301, 287, 33281,
    497, 271, 1008, 1008, 1008, 1008, 1518, 1517, 1502, 1516, 1486, 1501, 1515, 1470, 1500, 1485,
    1514, 1454, 1499, 1469, 1484, 1513, 1438, 1498, 1453, 1483, 1468, 1512, 1422, 1497, 1437, 1511,
    1406, 1482, 33809, 33825, 33841, 1390, 33873, 1436, 1509, 1451, 1374, 33889, 1405, 1358, 1480, 1420,
    33905, 1507, 1494, 1389, 1342, 1465, 1435, 1450, 1326, 1505, 1310, 1493, 1373, 1479, 1404, 1492,
    1464, 1419, 428, 443, 472, 397, 33857, 464, 480, 270, 486, 457, 442, 471, 484, 482,
    1357, 1449, 1434, 1478, 1388, 1491, 1341, 1490, 1325, 1489, 1463, 1403, 1309, 1477, 1372, 1448,
    1418, 1433, 1476, 1356, 1462, 1387, 34177, 1475, 1340, 1447, 1402, 1474, 1324, 1461, 1371, 1473,
    269, 448, 34212, 34387, 1176, 1161, 1052, 1204, 34337, 1203, 34353, 1185, 843, 843, 1190, 1130,
    1175, 1145, 34369, 1033, 268, 432, 267, 416, 266, 400, 827, 904, 34449, 811, 34465, 34481,
    873, 842, 434, 421, 346, 433, 283, 406, 34625, 1144, 1187, 1082, 1173, 1113, 1186, 1066,
    1050, 1158, 1128, 1143, 1172, 1097, 1171, 1081, 420, 391, 1157, 1112, 1170, 1142, 1127, 1065,
    1169, 1049, 1156, 1096, 1141, 1111, 1155, 1080, 1126, 1154, 1064, 1153, 1140, 1095, 1048, 34897,
    1125, 1110, 1137, 34913, 823, 823, 1139, 1138, 807, 807, 384, 264, 368, 263, 868, 838,
    853, 791, 867, 822, 852, 837, 866, 806, 865, 790, 35057, 851, 821, 836, 352, 262,
    850, 805, 849, 35137, 533, 533, 835, 820, 336, 261, 578, 548, 563, 577, 532, 35217,
    562, 547, 320, 260, 305, 275, 35265, 290, 304, 259, 288, 258
  };
  return data;
}


// where the code books 0 .. 15, 16 .. 23 and 24 .. 31 begin
inline const std::uint16_t* table_books()
{
  static const std::uint16_t data[18] = {
    0, 32, 64, 98, 0, 132, 178, 216, 288, 358, 418, 530, 636, 732, 0, 1102, 1422, 1792
  };
  return data;
}


// bits of the long values of the code books 16 .. 31
inline const std::uint8_t* table_linbits()
{
  static const std::uint8_t data[16] = {
    1, 2, 3, 4, 6, 8, 10, 13, 4, 5, 6, 7, 8, 9, 11, 13
  };
  return data;
}


// quadruples of the values 0 and 1: table A by 4 bits and a second step, then table B
inline const std::uint8_t* table_quads()
{
  static const std::uint8_t data[44] = {
    130, 162, 193, 209, 44, 28, 76, 140, 9, 9, 9, 9, 9, 9, 9, 9,
    190, 254, 222, 238, 126, 94, 157, 157, 109, 61, 173, 205, 252, 236, 220, 204,
    188, 172, 156, 140, 124, 108, 92, 76, 60, 44, 28, 12
  };
  return data;
}


// x^(4/3) for 0 .. 128, Q21
inline const std::uint32_t* table_power()
{
  static const std::uint32_t data[129] = {
    0, 2097152, 5284492, 9073850, 13316085, 17930397, 22864669, 28081952, 33554432, 39260268,
    45181770, 51304267, 57615354, 64104381, 70762085, 77580324, 84551870, 91670262, 98929675, 106324833,
    113850927, 121503550, 129278652, 137172490, 145181595, 153302741, 161532918, 169869312, 178309282, 186850346,
    195490166, 204226534, 213057363, 221980672, 230994585, 240097314, 249287160, 258562502, 267921791, 277363549,
    286886358, 296488863, 306169762, 315927805, 325761791, 335670566, 345653016, 355708071, 365834696, 376031894,
    386298701, 396634186, 407037448, 417507616, 428043844, 438645315, 449311235, 460040835, 470833368, 481688108,
    492604350, 503581409, 514618619, 525715330, 536870912, 548084749, 559356243, 570684809, 582069879, 593510896,
    605007320, 616558620, 628164281, 639823797, 651536677, 663302438, 675120609, 686990728, 698912347, 710885022,
    722908323, 734981827, 747105119, 759277794, 771499455, 783769712, 796088183, 808454493, 820868276, 833329170,
    845836823, 858390888, 870991023, 883636894, 896328173, 909064537, 921845669, 934671258, 947540998, 960454587,
    973411731, 986412137, 999455521, 1012541600, 1025670099, 1038840743, 1052053267, 1065307405, 1078602898, 1091939491,
    1105316931, 1118734971, 1132193366, 1145691876, 1159230264, 1172808296, 1186425743, 1200082376, 1213777973, 1227512314,
    1241285180, 1255096358, 1268945636, 1282832806, 1296757661, 1310720000, 1324719622, 1338756329, 1352829926
  };
  return data;
}


// x^(4/3) for 0 .. 15, Q26
inline const std::uint32_t* table_small()
{
  static const std::uint32_t data[16] = {
    0U, 67108864U, 169103741U, 290363191U, 426114725U, 573772716U, 731669392U, 898622470U,
    1073741824U, 1256328562U, 1445816646U, 1641736552U, 1843691338U, 2051340197U, 2264386732U, 2482570360U
  };
  return data;
}


// widths of the scale factor bands of long blocks, by version (MPEG-2.5, 2, 1) and sample rate
inline const std::uint8_t* table_long()
{
  static const std::uint8_t data[198] = {
    6, 6, 6, 6, 6, 6, 8, 10, 12, 14, 16, 20, 24, 28, 32, 38, 46, 52, 60, 68, 58, 54,
    6, 6, 6, 6, 6, 6, 8, 10, 12, 14, 16, 20, 24, 28, 32, 38, 46, 52, 60, 68, 58, 54,
    12, 12, 12, 12, 12, 12, 16, 20, 24, 28, 32, 40, 48, 56, 64, 76, 90, 2, 2, 2, 2, 2,
    6, 6, 6, 6, 6, 6, 8, 10, 12, 14, 16, 20, 24, 28, 32, 38, 46, 52, 60, 68, 58, 54,
    6, 6, 6, 6, 6, 6, 8, 10, 12, 14, 16, 18, 22, 26, 32, 38, 46, 54, 62, 70, 76, 36,
    6, 6, 6, 6, 6, 6, 8, 10, 12, 14, 16, 20, 24, 28, 32, 38, 46, 52, 60, 68, 58, 54,
    4, 4, 4, 4, 4, 4, 6, 6, 8, 8, 10, 12, 16, 20, 24, 28, 34, 42, 50, 54, 76, 158,
    4, 4, 4, 4, 4, 4, 6, 6, 6, 8, 10, 12, 16, 18, 22, 28, 34, 40, 46, 54, 54, 192,
    4, 4, 4, 4, 4, 4, 6, 6, 8, 10, 12, 16, 20, 24, 30, 38, 46, 56, 68, 84, 102, 26
  };
  return data;
}


// the same for short blocks, per window
inline const std::uint8_t* table_short()
{
  static const std::uint8_t data[117] = {
    4, 4, 4, 6, 8, 10, 12, 14, 18, 24, 30, 40, 18,
    4, 4, 4, 6, 8, 10, 12, 14, 18, 24, 30, 40, 18,
    8, 8, 8, 12, 16, 20, 24, 28, 36, 2, 2, 2, 26,
    4, 4, 4, 6, 6, 8, 10, 14, 18, 26, 32, 42, 18,
    4, 4, 4, 6, 8, 10, 12, 14, 18, 24, 32, 44, 12,
    4, 4, 4, 6, 8, 10, 12, 14, 18, 24, 30, 40, 18,
    4, 4, 4, 4, 6, 8, 10, 12, 14, 18, 22, 30, 56,
    4, 4, 4, 4, 6, 6, 10, 12, 14, 16, 20, 26, 66,
    4, 4, 4, 4, 6, 8, 12, 16, 20, 26, 34, 42, 12
  };
  return data;
}


// scale factors: bands per partition, for long, mixed and short blocks; 4 for MPEG-1, then 6 times 4 for MPEG-2 and 2.5
inline const std::uint8_t* table_partitions()
{
  static const std::uint8_t data[84] = {
    6, 5, 5, 5, 6, 5, 5, 5, 6, 5, 7, 3, 11, 10, 0, 0, 7, 7, 7, 0, 6, 6, 6, 3, 8, 8, 5, 0,
    8, 9, 6, 12, 6, 9, 9, 9, 6, 9, 12, 6, 15, 18, 0, 0, 6, 15, 12, 0, 6, 12, 9, 6, 6, 18, 9, 0,
    9, 9, 6, 12, 9, 9, 9, 9, 9, 9, 12, 6, 18, 18, 0, 0, 12, 12, 12, 0, 12, 9, 9, 6, 15, 12, 9, 0
  };
  return data;
}


// alias reduction between two subbands, a rotation: tangents of the half angles, sines, Q32
inline const std::uint32_t* table_alias()
{
  static const std::uint32_t data[16] = {
    1189637071U, 1076700940U, 690360145U, 393942164U, 203552712U, 88009859U, 30492731U, 7945662U,
    2209742443U, 2026073377U, 1345945917U, 781311243U, 406193064U, 175945839U, 60982388U, 15891270U
  };
  return data;
}


// intensity stereo of MPEG-1: the shares of left and right, Q30
inline const std::int32_t* table_pan()
{
  static const std::int32_t data[14] = {
    0, 1073741824,
    226908346, 846833478,
    393016785, 680725039,
    536870912, 536870912,
    680725039, 393016785,
    846833478, 226908346,
    1073741824, 0
  };
  return data;
}


// the last rotation of the IMDCT and its window, by (17 - 2 i) pi / 72: tangents of the half angles, sines, Q32
inline const std::uint32_t* table_twiddles()
{
  static const std::uint32_t data[18] = {
    1670221435U, 1457944940U, 1251868805U, 1050971811U, 854322113U, 661058693U, 470375420U, 281507029U, 93716520U,
    2901637847U, 2614610429U, 2307684246U, 1983195193U, 1643612827U, 1291521575U, 929601063U, 560605727U, 187343842U
  };
  return data;
}


// 1 / (2 cos) of the first steps of the transform of 32 values, three per step, Q32. The first and the third
// one are halved until they are below 1.0: their last 5 bits say how often
inline const std::uint32_t* table_secants()
{
  static const std::uint32_t data[24] = {
    2735359460U, 2150073506U, 2157874400U,
    3658891650U, 2170981242U, 2244114432U,
    2209525506U, 2213829339U, 2435006080U,
    3187219233U, 2280810562U, 2778078400U,
    2511353121U, 2375563145U, 3385098304U,
    4177148768U, 2503686624U, 2277787969U,
    3604979264U, 2673634850U, 3698926977U,
    3197758912U, 2898279758U, 2738658307U
  };
  return data;
}


// window of the filter bank, Q30. Output 0: 8 taps for the even and 8 for the odd slots. Outputs m = 1 .. 15,
// each with output 32 - m: 8 pairs, (tap of an even slot j for m, tap of the odd slot 7 - j for m), which are
// the taps for 32 - m the other way round. Then the 8 taps of output 16. Every 8 are there twice
inline const std::int32_t* table_window()
{
  static const std::int32_t data[528] = {
    0, 3489792, 33374208, 107708416, 1229422592, 107708416, 33374208, 3489792,
    0, 3489792, 33374208, 107708416, 1229422592, 107708416, 33374208, 3489792,
    -475136, -7520256, -84426752, -614219776, 614219776, 84426752, 7520256, 475136,
    -475136, -7520256, -84426752, -614219776, 614219776, 84426752, 7520256, 475136,
    -16384, 425984, 3571712, 6569984, 32768000, 78446592, 97632256, 583925760,
    1228668928, -644481024, 116883456, -90390528, 33800192, -8503296, 3407872, -507904,
    -16384, 425984, 3571712, 6569984, 32768000, 78446592, 97632256, 583925760,
    1228668928, -644481024, 116883456, -90390528, 33800192, -8503296, 3407872, -507904,
    -16384, 393216, 3637248, 5685248, 31981568, 72499200, 86638592, 553631744,
    1226440704, -674627584, 125173760, -96321536, 34078720, -9519104, 3309568, -573440,
    -16384, 393216, 3637248, 5685248, 31981568, 72499200, 86638592, 553631744,
    1226440704, -674627584, 125173760, -96321536, 34078720, -9519104, 3309568, -573440,
    -16384, 344064, 3686400, 4816896, 31014912, 66568192, 74727424, 523419648,
    1222737920, -704610304, 132579328, -102187008, 34193408, -10567680, 3211264, -622592,
    -16384, 344064, 3686400, 4816896, 31014912, 66568192, 74727424, 523419648,
    1222737920, -704610304, 132579328, -102187008, 34193408, -10567680, 3211264, -622592,
    -16384, 311296, 3719168, 3997696, 29851648, 60702720, 61865984, 493355008,
    1217544192, -734347264, 139132928, -107954176, 34160640, -11649024, 3112960, -671744,
    -16384, 311296, 3719168, 3997696, 29851648, 60702720, 61865984, 493355008,
    1217544192, -734347264, 139132928, -107954176, 34160640, -11649024, 3112960, -671744,
    -16384, 278528, 3735552, 3227648, 28491776, 54902784, 48087040, 463486976,
    1210908672, -763772928, 144834560, -113623040, 33996800, -12763136, 2998272, -737280,
    -16384, 278528, 3735552, 3227648, 28491776, 54902784, 48087040, 463486976,
    1210908672, -763772928, 144834560, -113623040, 33996800, -12763136, 2998272, -737280,
    -16384, 262144, 3735552, 2506752, 26935296, 49217536, 33374208, 433881088,
    1202831360, -792821760, 149733376, -119128064, 33701888, -13893632, 2883584, -802816,
    -16384, 262144, 3735552, 2506752, 26935296, 49217536, 33374208, 433881088,
    1202831360, -792821760, 149733376, -119128064, 33701888, -13893632, 2883584, -802816,
    -32768, 229376, 3719168, 1818624, 25149440, 43630592, 17727488, 404586496,
    1193328640, -821444608, 153829376, -124469248, 33292288, -15056896, 2768896, -868352,
    -32768, 229376, 3719168, 1818624, 25149440, 43630592, 17727488, 404586496,
    1193328640, -821444608, 153829376, -124469248, 33292288, -15056896, 2768896, -868352,
    -32768, 212992, 3670016, 1179648, 23166976, 38174720, 1146880, 375668736,
    1182416896, -849559552, 157155328, -129597440, 32784384, -16236544, 2637824, -950272,
    -32768, 212992, 3670016, 1179648, 23166976, 38174720, 1146880, 375668736,
    1182416896, -849559552, 157155328, -129597440, 32784384, -16236544, 2637824, -950272,
    -32768, 180224, 3620864, 589824, 20971520, 32866304, -16351232, 347160576,
    1170145280, -877101056, 159744000, -134496256, 32145408, -17432576, 2523136, -1032192,
    -32768, 180224, 3620864, 589824, 20971520, 32866304, -16351232, 347160576,
    1170145280, -877101056, 159744000, -134496256, 32145408, -17432576, 2523136, -1032192,
    -32768, 163840, 3522560, 32768, 18530304, 27721728, -34766848, 319127552,
    1156546560, -904036352, 161595392, -139116544, 31440896, -18628608, 2408448, -1114112,
    -32768, 163840, 3522560, 32768, 18530304, 27721728, -34766848, 319127552,
    1156546560, -904036352, 161595392, -139116544, 31440896, -18628608, 2408448, -1114112,
    -49152, 147456, 3407872, -475136, 15892480, 22740992, -54067200, 291618816,
    1141620736, -930250752, 162775040, -143441920, 30638080, -19824640, 2277376, -1196032,
    -49152, 147456, 3407872, -475136, 15892480, 22740992, -54067200, 291618816,
    1141620736, -930250752, 162775040, -143441920, 30638080, -19824640, 2277376, -1196032,
    -49152, 131072, 3276800, -933888, 13008896, 17940480, -74268672, 264683520,
    1125449728, -955727872, 163282944, -147423232, 29769728, -21020672, 2162688, -1294336,
    -49152, 131072, 3276800, -933888, 13008896, 17940480, -74268672, 264683520,
    1125449728, -955727872, 163282944, -147423232, 29769728, -21020672, 2162688, -1294336,
    -65536, 114688, 3096576, -1359872, 9912320, 13336576, -95322112, 238354432,
    1108033536, -980385792, 163168256, -151044096, 28819456, -22216704, 2048000, -1392640,
    -65536, 114688, 3096576, -1359872, 9912320, 13336576, -95322112, 238354432,
    1108033536, -980385792, 163168256, -151044096, 28819456, -22216704, 2048000, -1392640,
    -65536, 114688, 2899968, -1736704, 6586368, 8929280, -117211136, 212664320,
    1089437696, -1004158976, 162463744, -154271744, 27820032, -23396352, 1916928, -1490944,
    -65536, 114688, 2899968, -1736704, 6586368, 8929280, -117211136, 212664320,
    1089437696, -1004158976, 162463744, -154271744, 27820032, -23396352, 1916928, -1490944,
    -81920, 98304, 2670592, -2080768, 3031040, 4718592, -139919360, 187678720,
    1069711360, -1027014656, 161185792, -157040640, 26771456, -24543232, 1818624, -1589248,
    -81920, 98304, 2670592, -2080768, 3031040, 4718592, -139919360, 187678720,
    1069711360, -1027014656, 161185792, -157040640, 26771456, -24543232, 1818624, -1589248,
    -1703936, -25673728, -159367168, -1048887296, 163430400, 737280, -2392064, 81920,
    -1703936, -25673728, -159367168, -1048887296, 163430400, 737280, -2392064, 81920
  };
  return data;
}

// end of the tables


// a number with 26 bits behind the point, where 1.0 is the full scale of the sound. Unsigned, so a sum that is too
// large for it wraps around instead of being an error of the language: only a broken stream gets that far
typedef std::uint32_t q26;

// the largest number a spectral line gets: 16.0
const q26 line_max = 0x3FFFFFFFUL;

// an ID3 tag is passed over up to this size [bytes]; a larger one is no tag (its size can be 256 MB, and a wrong
// one would make a stream silent that long): it is searched for frames
const std::uint32_t tag_max = 1048576UL;

// bytes of a frame that can be sound: the largest frame without its head, and what frames before it left
const std::size_t reservoir_max = 511U;
const std::size_t main_size     = reservoir_max + 1428U + 16U;


// a * c, c with 'bits' bits behind the point
inline q26 mul(q26 a, std::int32_t c, std::uint32_t bits = 30U)
{ return static_cast<q26>((static_cast<std::int64_t>(static_cast<std::int32_t>(a)) * c) >> bits); }


// a * c, c below 0.5 and with 32 bits behind the point: the upper half of the product, one instruction of most
// processors
inline q26 scale_low(q26 a, std::uint32_t c)
{ return static_cast<q26>((static_cast<std::int64_t>(static_cast<std::int32_t>(a)) * static_cast<std::int32_t>(c)) >> 32U); }


// a * c, c below 1.0 and with 32 bits behind the point, for a c the compiler knows: a c of 0.5 and more is
// negative as a number with a sign, 1.0 too small, and a is added. The result is that of scale_any()
inline q26 scale(q26 a, std::uint32_t c)
{ return (c >= 0x80000000UL) ? (scale_low(a, c) + a) : scale_low(a, c); }


// a * c, c below 1.0 and with 32 bits behind the point, for a c of a table: the upper half of the product of a
// number with a sign and one without (one instruction of RISC-V)
inline q26 scale_any(q26 a, std::uint32_t c)
{ return static_cast<q26>((static_cast<std::int64_t>(static_cast<std::int32_t>(a)) * static_cast<std::int64_t>(c)) >> 32U); }


// a / 2
inline q26 half(q26 a)
{ return static_cast<q26>(static_cast<std::int32_t>(a) >> 1U); }


// a subband sample for the filter bank: with 25 bits behind the point
inline q26 less(q26 a)
{ return static_cast<q26>(static_cast<std::int32_t>(a) >> 1U); }


// turn the pair (x, y) by an angle of less than 90 degrees: x cos - y sin and x sin + y cos. Three products:
// 'slope' is the tangent of half the angle (below 0.5), 'sine' its sine
inline void turn(q26& x, q26& y, std::uint32_t slope, std::uint32_t sine)
{
  x -= scale_low(y, slope);
  y += scale_any(x, sine);
  x -= scale_low(y, slope);
}


// what a granule of a channel says about itself (side info)
typedef struct tag_granule_info {
  std::uint16_t part23;             // bits of its scale factors and its Huffman data
  std::uint16_t big_values;         // pairs of large values
  std::uint16_t compress;           // how the scale factors are packed
  std::uint8_t  global_gain;
  std::uint8_t  block_type;         // 0 = long, 1 = start, 2 = three short blocks, 3 = stop
  std::uint8_t  mixed;              // the lowest subbands are long blocks
  std::uint8_t  n_long;             // scale factor bands of long blocks
  std::uint8_t  n_short;            // and of short ones, counted per window
  std::uint8_t  book[3];            // Huffman code book of each region
  std::uint8_t  region[3];          // bands of each region - 1
  std::uint8_t  subblock_gain[3];
  std::uint8_t  preflag;
  std::uint8_t  scale;              // step of the scale factors: 0 = sqrt(2), 1 = 2
  std::uint8_t  quads;              // table of the quadruples: 0 = A, 1 = B
  std::uint8_t  scfsi;              // partitions of scale factors that are those of the granule before
} granule_info;


// where the decoder is in the stream
enum {
  phase_tag = 0,    // the first bytes: an ID3 tag?
  phase_skip,       // inside the ID3 tag
  phase_sync,       // looks for the head of a frame
  phase_side,       // takes the side info of a frame
  phase_body,       // takes the rest of the frame
  phase_head,       // takes the head of the next frame
  phase_ready       // has a frame, read() gives its sound
};


// all a decoder keeps: this is what is in the buffer of the application
typedef struct tag_state {
  q26           granule[2][576];    // the lines of a granule, then its subband samples: [subband * 18 + time]
  q26           overlap[2][288];    // the half of each block that sounds in the next granule, 9 values per subband
  q26           ring[1024];         // filter bank: the transforms of the last 16 time slots, 32 values each, for both
                                    // channels: [(number of the transform * 16 + slot) * 2 + channel]
  std::uint32_t fill;               // bytes in main
  std::uint32_t fresh;              // where the bytes of the frame begin in main
  std::uint32_t bit;                // where the next granule begins in main [bits]
  std::uint32_t frame;              // bytes of the frame
  std::uint32_t need;               // bytes the phase needs
  std::uint32_t have;               // bytes the phase has
  std::uint32_t skip;               // bytes of an ID3 tag to pass over
  std::uint32_t skipped;            // bytes that were no part of a frame
  std::uint32_t window;             // the last 4 bytes
  std::uint32_t rate;               // of the frame read() gives [Hz]
  std::uint16_t kbps;
  std::uint16_t begin;              // where the sound of the frame begins in main, bytes before 'fresh'
  std::int16_t  carry[64];          // a slot of sound read() could not give in one piece
  granule_info  info[4];            // [granule * channels + channel]
  std::uint8_t  main[main_size];    // the bit reservoir: sound bytes of the frames, the last 511 are kept
  std::uint8_t  scf[2][40];         // scale factors of a channel (the next granule can take them over)
  std::uint8_t  side[34];           // check sum and side info of the frame
  std::uint8_t  header[4];          // of the frame
  std::uint8_t  next[4];            // of the frame behind it
  std::uint8_t  phase;
  std::uint8_t  locked;             // the frames follow one another: a head is where it is expected
  std::uint8_t  held;               // the frame waits for the head behind it
  std::uint8_t  pending;            // next is the head of the frame that comes
  std::uint8_t  tail;               // next is no head: it is looked at again
  std::uint8_t  first;              // no frame of the stream was decoded yet
  std::uint8_t  bad;                // the frame is not decoded
  std::uint8_t  over;               // end() was called: what comes behind the frame is a new stream
  std::uint8_t  channels;           // of the frame read() gives
  std::uint8_t  at;                 // the granule that comes
  std::uint8_t  slot;               // the time slot of the granule that comes: 0 .. 17, 18 = none left
  std::uint8_t  newest;             // the newest slot of the ring
  std::uint8_t  active[2];          // subbands of a channel that have sound from the granule before (overlap)
  std::uint8_t  carry_left;         // frames of carry that are not given yet: its last ones
} state;


// ----- the head of a frame -----

// 0 = MPEG-2.5, 1 = MPEG-2, 2 = MPEG-1
inline std::uint32_t header_version(const std::uint8_t* h)
{ return ((h[1] >> 3U) & 1U) + ((h[1] >> 4U) & 1U); }


inline bool header_mono(const std::uint8_t* h)
{ return (h[3] & 0xC0U) == 0xC0U; }


// layer III of MPEG-1, 2 or 2.5 with a bit rate and a sample rate of the table
inline bool header_valid(const std::uint8_t* h)
{
  return (h[0] == 0xFFU) && ((h[1] & 0xE6U) == 0xE2U) && ((h[1] & 0x18U) != 0x08U) &&
         ((h[2] & 0xF0U) != 0xF0U) && ((h[2] & 0xF0U) != 0U) && ((h[2] & 0x0CU) != 0x0CU);
}


// the same kind of stream: version, layer and sample rate
inline bool header_same(const std::uint8_t* a, const std::uint8_t* b)
{ return (((a[1] ^ b[1]) & 0xFEU) == 0U) && (((a[2] ^ b[2]) & 0x0CU) == 0U); }


inline std::uint32_t header_rate(const std::uint8_t* h)
{
  static const std::uint16_t hz[3] = { 44100U, 48000U, 32000U };
  return static_cast<std::uint32_t>(hz[(h[2] >> 2U) & 3U]) >> (2U - header_version(h));
}


inline std::uint32_t header_kbps(const std::uint8_t* h)
{
  static const std::uint8_t eighth[2][15] = {
    { 0U, 1U, 2U, 3U, 4U, 5U, 6U, 7U, 8U, 10U, 12U, 14U, 16U, 18U, 20U },
    { 0U, 4U, 5U, 6U, 7U, 8U, 10U, 12U, 14U, 16U, 20U, 24U, 28U, 32U, 40U }
  };
  return 8U * eighth[(header_version(h) == 2U) ? 1U : 0U][h[2] >> 4U];
}


// frames of sound in a frame of the stream
inline std::uint32_t header_samples(const std::uint8_t* h)
{ return (header_version(h) == 2U) ? 1152U : 576U; }


// bytes of the frame, its head included
inline std::uint32_t header_bytes(const std::uint8_t* h)
{ return ((header_samples(h) * header_kbps(h) * 125U) / header_rate(h)) + ((h[2] >> 1U) & 1U); }


// bytes of the side info
inline std::uint32_t header_side(const std::uint8_t* h)
{ return (header_version(h) == 2U) ? (header_mono(h) ? 17U : 32U) : (header_mono(h) ? 9U : 17U); }


// check sum of the head and the side info: CRC-16, x^16 + x^15 + x^2 + 1
inline std::uint32_t crc16(std::uint32_t crc, const std::uint8_t* data, std::size_t size)
{
  for (std::size_t i = 0U; i < size; ++i) {
    crc ^= static_cast<std::uint32_t>(data[i]) << 8U;
    for (std::uint32_t b = 0U; b < 8U; ++b) {
      crc = ((crc & 0x8000U) != 0U) ? ((crc << 1U) ^ 0x8005U) : (crc << 1U);
    }
  }
  return crc & 0xFFFFU;
}


// ----- bits -----

// reads bits of a buffer
typedef struct tag_reader {
  const std::uint8_t* data;
  std::uint32_t       pos;        // [bits]
  std::uint32_t       limit;      // [bits]
} reader;


// the next 'count' bits (1 .. 24); 0 behind the end
inline std::uint32_t get_bits(reader& r, std::uint32_t count)
{
  const std::uint32_t at = r.pos;
  r.pos += count;
  if ((r.pos > r.limit) || (count == 0U)) {
    return 0U;
  }
  const std::uint8_t* p = &r.data[at >> 3U];
  std::uint32_t value = 0U;
  std::uint32_t have  = 8U - (at & 7U);               // bits of *p that are not read yet
  std::uint32_t byte  = static_cast<std::uint32_t>(*p) & (0xFFU >> (at & 7U));
  while (count > have) {
    value  = (value << have) | byte;
    count -= have;
    have   = 8U;
    byte   = *++p;
  }
  return (value << count) | (byte >> (have - count));
}


// The Huffman codes are read through a register: it has the bits that come at its top, 'have' of them, and 'next'
// is the first byte that is not in it. With bits taken out, fill() makes it full again: after it the register has
// more than 24 bits. It reads up to 4 bytes behind the bits that are used.
typedef std::uint32_t bit_cache;

inline void fill(bit_cache& cache, std::uint32_t& have, const std::uint8_t*& next)
{
  while (have <= 24U) {
    cache |= static_cast<std::uint32_t>(*next++) << (24U - have);
    have  += 8U;
  }
}

// the bits of the register
const std::uint32_t cache_bits = static_cast<std::uint32_t>(sizeof(bit_cache) * 8U);


// ----- side info -----

/**
 * Read the side info of a frame
 * \param s The state: header and side are set
 * \param begin Out: bytes before the frame where its sound begins
 * \return False if it cannot be the side info of a frame
 */
inline bool side_info(state& s, std::uint32_t& begin)
{
  const std::uint8_t* h     = s.header;
  const bool          mpeg1 = header_version(h) == 2U;
  const std::uint32_t nch   = header_mono(h) ? 1U : 2U;
  const std::uint32_t skip  = ((h[1] & 1U) == 0U) ? 2U : 0U;      // the check sum
  reader bits = { &s.side[skip], 0U, header_side(h) * 8U };
  std::uint32_t share[2] = { 0U, 0U };

  if (mpeg1) {
    begin = get_bits(bits, 9U);
    (void)get_bits(bits, (nch == 1U) ? 5U : 3U);
    for (std::uint32_t ch = 0U; ch < nch; ++ch) {
      share[ch] = get_bits(bits, 4U);
    }
  }
  else {
    begin = get_bits(bits, 8U);
    (void)get_bits(bits, nch);
  }

  const std::uint32_t granules = mpeg1 ? 2U : 1U;
  for (std::uint32_t gr = 0U; gr < granules; ++gr) {
    for (std::uint32_t ch = 0U; ch < nch; ++ch) {
      granule_info& g = s.info[(gr * nch) + ch];
      g.part23      = static_cast<std::uint16_t>(get_bits(bits, 12U));
      g.big_values  = static_cast<std::uint16_t>(get_bits(bits, 9U));
      g.global_gain = static_cast<std::uint8_t>(get_bits(bits, 8U));
      g.compress    = static_cast<std::uint16_t>(get_bits(bits, mpeg1 ? 4U : 9U));
      g.n_long      = 22U;
      g.n_short     = 0U;
      g.mixed       = 0U;
      g.block_type  = 0U;
      if (g.big_values > 288U) {
        return false;
      }
      if (get_bits(bits, 1U) != 0U) {
        g.block_type = static_cast<std::uint8_t>(get_bits(bits, 2U));
        if (g.block_type == 0U) {
          return false;
        }
        g.mixed     = static_cast<std::uint8_t>(get_bits(bits, 1U));
        g.region[0] = 7U;
        g.region[1] = 255U;
        g.region[2] = 255U;
        if (g.block_type == 2U) {
          if (g.mixed == 0U) {
            g.region[0] = 8U;
            g.n_long    = 0U;
            g.n_short   = 39U;
          }
          else {
            g.n_long    = mpeg1 ? 8U : 6U;
            g.n_short   = 30U;
            g.region[0] = static_cast<std::uint8_t>(g.n_long - 1U);     // the long bands: 36 lines (72 at 8000 Hz)
          }
        }
        g.book[0] = static_cast<std::uint8_t>(get_bits(bits, 5U));
        g.book[1] = static_cast<std::uint8_t>(get_bits(bits, 5U));
        g.book[2] = 0U;
        for (std::uint32_t i = 0U; i < 3U; ++i) {
          g.subblock_gain[i] = static_cast<std::uint8_t>(get_bits(bits, 3U));
        }
      }
      else {
        for (std::uint32_t i = 0U; i < 3U; ++i) {
          g.book[i]          = static_cast<std::uint8_t>(get_bits(bits, 5U));
          g.subblock_gain[i] = 0U;
        }
        g.region[0] = static_cast<std::uint8_t>(get_bits(bits, 4U));
        g.region[1] = static_cast<std::uint8_t>(get_bits(bits, 3U));
        g.region[2] = 255U;
      }
      g.preflag = static_cast<std::uint8_t>(mpeg1 ? get_bits(bits, 1U) : ((g.compress >= 500U) ? 1U : 0U));
      g.scale   = static_cast<std::uint8_t>(get_bits(bits, 1U));
      g.quads   = static_cast<std::uint8_t>(get_bits(bits, 1U));
      g.scfsi   = 0U;
    }
  }
  if (mpeg1) {
    // the second granule can have the scale factors of the first one, but not with short blocks
    for (std::uint32_t ch = 0U; ch < nch; ++ch) {
      if ((s.info[ch].block_type != 2U) && (s.info[nch + ch].block_type != 2U)) {
        s.info[nch + ch].scfsi = static_cast<std::uint8_t>(share[ch]);
      }
    }
  }
  return bits.pos <= bits.limit;
}


// ----- scale factors -----

/**
 * The scale factor bands of a granule: their widths and where their lines are. The lines of long bands follow one
 * another; a short band has three windows, their lines are stored in turn (the order the IMDCT takes them), so
 * line i of window w of a band is at first + w + 3 i
 * \param h Header of the frame
 * \param g The granule
 * \param width Out: lines of each band (of a window for short ones), 0 behind the last; 40
 * \param first Out: the first line of each band; 40
 */
inline void bands(const std::uint8_t* h, const granule_info& g, std::uint8_t* width, std::uint16_t* first)
{
  const std::uint32_t  row  = (header_version(h) * 3U) + ((h[2] >> 2U) & 3U);
  const std::uint8_t*  wide = &table_long()[row * 22U];
  const std::uint8_t*  tiny = &table_short()[row * 13U];
  std::uint32_t n    = 0U;
  std::uint32_t line = 0U;
  for (std::uint32_t i = 0U; i < g.n_long; ++i) {
    width[n]   = wide[i];
    first[n++] = static_cast<std::uint16_t>(line);
    line      += wide[i];
  }
  for (std::uint32_t i = 13U - (g.n_short / 3U); i < 13U; ++i) {
    for (std::uint32_t w = 0U; w < 3U; ++w) {
      width[n]   = tiny[i];
      first[n++] = static_cast<std::uint16_t>(line + w);
    }
    line += 3U * tiny[i];
  }
  width[n] = 0U;
  first[n] = 0U;
}


/**
 * Read the scale factors of a granule of a channel
 * \param s The state
 * \param g The granule
 * \param ch Channel
 * \param intensity The frame has intensity stereo
 * \param bits The sound bytes
 * \param factor Out: per band how much quieter it is, in steps of 2^(1/4) (scale, subblock gain and preflag are
 *               in it); 40
 */
inline void scale_factors(state& s, const granule_info& g, std::uint32_t ch, bool intensity, reader& bits, std::uint8_t* factor)
{
  static const std::uint8_t length[16] = { 0U, 1U, 2U, 3U, 12U, 5U, 6U, 7U, 9U, 10U, 11U, 13U, 14U, 15U, 18U, 19U };
  static const std::uint8_t radix[24]  = { 5U, 5U, 4U, 4U, 5U, 5U, 4U, 1U, 4U, 3U, 1U, 1U, 5U, 6U, 6U, 1U, 4U, 4U, 4U, 1U, 4U, 3U, 1U, 1U };
  static const std::uint8_t preamp[10] = { 1U, 1U, 1U, 1U, 2U, 2U, 3U, 3U, 3U, 2U };

  const std::uint8_t* count = &table_partitions()[28U * (((g.n_short != 0U) ? 1U : 0U) + ((g.n_long == 0U) ? 1U : 0U))];
  const bool          mpeg1 = header_version(s.header) == 2U;
  std::uint8_t  size[4];
  std::uint32_t share = g.scfsi;        // bit 3: the first partition is that of the granule before

  if (mpeg1) {
    const std::uint32_t part = length[g.compress & 15U];
    size[0] = size[1] = static_cast<std::uint8_t>(part >> 2U);
    size[2] = size[3] = static_cast<std::uint8_t>(part & 3U);
  }
  else {
    // the lengths are the digits of one number, in a number system that depends on its range
    const std::uint32_t second = (intensity && (ch == 1U)) ? 1U : 0U;
    std::int32_t  sfc = static_cast<std::int32_t>(static_cast<std::uint32_t>(g.compress) >> second);
    std::uint32_t k   = second * 12U;
    for (;;) {
      std::int32_t product = 1;
      for (std::uint32_t i = 4U; i-- != 0U; ) {
        size[i]  = static_cast<std::uint8_t>((sfc / product) % radix[k + i]);
        product *= radix[k + i];
      }
      sfc -= product;
      k   += 4U;
      if ((sfc < 0) || (k >= ((second * 12U) + 12U))) {
        break;
      }
    }
    count += k;
    share  = 0U;
  }

  std::uint8_t* kept = s.scf[ch];
  std::uint8_t* to   = factor;
  std::uint32_t n    = 0U;
  for (std::uint32_t i = 0U; (i < 4U) && (count[i] != 0U); ++i, share <<= 1U) {
    const std::uint32_t bands_of = count[i];
    if ((share & 8U) != 0U) {
      for (std::uint32_t b = 0U; b < bands_of; ++b) {
        to[n + b] = kept[n + b];
      }
    }
    else {
      const std::uint32_t width = size[i];
      // MPEG-2: the largest number is no intensity position (the band is not intensity stereo)
      const std::uint32_t none = (!mpeg1 && (width != 0U)) ? ((1UL << width) - 1U) : 0xFFFFU;
      for (std::uint32_t b = 0U; b < bands_of; ++b) {
        const std::uint32_t value = (width != 0U) ? get_bits(bits, width) : 0U;
        kept[n + b] = static_cast<std::uint8_t>((value == none) ? 255U : value);
        to[n + b]   = static_cast<std::uint8_t>(value);
      }
    }
    n += bands_of;
  }
  for (; n < 40U; ++n) {
    to[n] = 0U;
  }

  const std::uint32_t step = g.scale + 1U;      // a scale factor is 2 or 4 steps of 2^(1/4)
  if (g.n_short != 0U) {
    for (std::uint32_t i = 0U; i < g.n_short; ++i) {
      to[g.n_long + i] = static_cast<std::uint8_t>(to[g.n_long + i] + (g.subblock_gain[i % 3U] << (3U - step)));
    }
  }
  else if ((g.preflag != 0U) && (mpeg1 || !intensity || (ch == 0U))) {
    // MPEG-2: not for the second channel of intensity stereo, its number means something else
    for (std::uint32_t i = 0U; i < 10U; ++i) {
      to[11U + i] = static_cast<std::uint8_t>(to[11U + i] + preamp[i]);
    }
  }
  for (std::uint32_t i = 0U; i < 40U; ++i) {
    to[i] = static_cast<std::uint8_t>(to[i] << step);
  }
}


// ----- the spectrum -----

/**
 * x^(4/3)
 * \param x 0 .. 8206
 * \param up Out: the result is 2^up times the value returned
 * \return With 21 bits behind the point
 */
inline std::uint32_t power43(std::uint32_t x, std::int32_t& up)
{
  up = 0;
  if (x < 129U) {
    return table_power()[x];
  }
  // (8 x)^(4/3) = 16 x^(4/3): the entry of the table that is near x / 8 or x / 64, and the way from there in a series
  up = 8;
  if (x < 1024U) {
    up  = 4;
    x <<= 3U;
  }
  const std::uint32_t round = (2U * x) & 64U;
  const std::uint32_t index = (x + round) >> 6U;                    // 16 .. 128
  const std::int32_t  away  = static_cast<std::int32_t>(x & 63U) - static_cast<std::int32_t>(round);       // -32 .. 31
  const std::int32_t  f     = (away * 16777216) / static_cast<std::int32_t>(index);      // away / (64 index), Q30
  const q26 series = mul(static_cast<q26>(f), static_cast<std::int32_t>(number::four_thirds + static_cast<std::int32_t>(mul(static_cast<q26>(f), number::two_ninths))));
  const std::uint32_t entry = table_power()[index];
  return entry + mul(entry, static_cast<std::int32_t>(series));
}


// a value of the stream as a spectral line: value * gain / 2^shift, not above line_max
inline q26 amplitude(std::uint32_t value, std::uint32_t gain, std::int32_t shift)
{
  if ((shift > 62) || (value == 0U)) {
    return 0U;
  }
  if (shift < 0) {
    return line_max;
  }
  const std::uint64_t line = (static_cast<std::uint64_t>(value) * gain) >> static_cast<std::uint32_t>(shift);
  return (line > line_max) ? line_max : static_cast<q26>(line);
}


/**
 * Read the spectral lines of a granule of a channel: Huffman codes, made larger by the power 4/3 and the gain of
 * their band
 * \param to The lines, all 0; 576
 * \param g The granule
 * \param main The sound bytes, with 16 bytes of 0 behind them
 * \param pos Where the Huffman codes begin [bits]
 * \param limit Where they end [bits]
 * \param width, first The bands (bands())
 * \param factor Per band how much quieter it is (scale_factors())
 * \param gain How loud the granule is, in steps of 2^(1/4)
 * \param top Out: per window the last band that has a value (the only window of long blocks: the last of the
 *            three), -1: none
 * \return Lines from the first one to the last that has a value
 */
inline std::uint32_t huffman(q26* to, const granule_info& g, const std::uint8_t* main, std::uint32_t pos, std::uint32_t limit,
                             const std::uint8_t* width, const std::uint16_t* first, const std::uint8_t* factor, std::int32_t gain, std::int8_t* top)
{
  static const std::int32_t quarter[4] = { number::gain_0, number::gain_1, number::gain_2, number::gain_3 };
  const std::uint32_t* small = table_small();

  std::uint32_t band  = 0U;           // the band that comes
  q26*          at    = to;           // the line that comes
  std::uint32_t step  = 1U;           // to the next line of the band
  std::uint32_t mant  = 0U;           // gain of the band: mant * 2^left / 2^right
  std::uint32_t left  = 0U;
  std::uint32_t right = 0U;
  std::uint32_t cap   = 0U;           // the largest value that can be shifted left
  std::int32_t  shift = 0;            // the same gain for large values: mant / 2^shift, for 21 bits behind the point
  q26           one   = 0U;           // the value 1 in the band
  std::uint32_t live  = 0U;           // not 0: the band has a value
  std::uint32_t lines = 0U;
  top[0] = top[1] = top[2] = -1;

// a value 1 .. 15 of the stream as a line of the band: x^(4/3) * gain
#define SID_MP3_LINE(x, line)                                                                                    \
  {                                                                                                              \
    const std::uint32_t t = static_cast<std::uint32_t>((static_cast<std::uint64_t>(small[x]) * mant) >> 32U);    \
    line = (((t < cap) ? t : cap) >> right) << left;                                                             \
  }

// the band is done
#define SID_MP3_BAND_END()                                                                \
  if (live != 0U) {                                                                       \
    top[(band - 1U) % 3U] = static_cast<std::int8_t>(band - 1U);                          \
    const std::uint32_t end = static_cast<std::uint32_t>(at - to);                        \
    lines = (end > lines) ? end : lines;                                                  \
    live  = 0U;                                                                           \
  }

// the next band: where it is and how loud
#define SID_MP3_BAND()                                                                    \
  {                                                                                       \
    SID_MP3_BAND_END()                                                                    \
    const std::uint32_t e = static_cast<std::uint32_t>(gain + 1024 - static_cast<std::int32_t>(factor[band]));   \
    const std::int32_t  k = static_cast<std::int32_t>(e >> 2U) - 254;                     \
    mant  = static_cast<std::uint32_t>(quarter[e & 3U]);                                  \
    shift = 27 - k;                                                                       \
    left  = (k > 0) ? static_cast<std::uint32_t>(k) : 0U;                                 \
    right = (k < 0) ? ((k < -31) ? 31U : static_cast<std::uint32_t>(-k)) : 0U;            \
    cap   = line_max >> left;                                                             \
    SID_MP3_LINE(1U, one)                                                                 \
    at    = &to[first[band]];                                                             \
    step  = (band < g.n_long) ? 1U : 3U;                                                  \
    ++band;                                                                               \
  }

  bit_cache           cache = 0U;
  std::uint32_t       have  = 0U;
  const std::uint8_t* next  = &main[pos >> 3U];
  fill(cache, have, next);
  cache <<= pos & 7U;
  have   -= pos & 7U;

// the bit that comes
#define SID_MP3_POS()   ((static_cast<std::uint32_t>(next - main) << 3U) - have)

// take bits out of the register
#define SID_MP3_TAKE(count)                                                               \
  {                                                                                       \
    const std::uint32_t taken = (count);                                                  \
    cache <<= taken;                                                                      \
    have   -= taken;                                                                      \
  }

  std::int32_t  big    = static_cast<std::int32_t>(g.big_values);
  std::uint32_t region = 0U;
  while ((big > 0) && (SID_MP3_POS() <= limit) && (region < 3U)) {
    const std::uint32_t  number_of = g.book[region];
    std::int32_t         count     = g.region[region++];
    const std::uint16_t* book      = &table_huffman()[table_books()[(number_of < 16U) ? number_of : ((number_of < 24U) ? 16U : 17U)]];
    const std::uint32_t  linbits   = (number_of < 16U) ? 0U : table_linbits()[number_of - 16U];
    do {
      const std::int32_t pairs = width[band] / 2;
      if (pairs == 0) {
        big = 0;                      // no band left
        break;
      }
      SID_MP3_BAND();
      std::int32_t n = (big < pairs) ? big : pairs;
      do {
        if (SID_MP3_POS() > limit) {
          break;
        }
        fill(cache, have, next);
        std::uint32_t wide  = static_cast<std::uint32_t>(number::first);
        std::uint32_t entry = book[static_cast<std::uint32_t>(cache >> (cache_bits - wide))];
        while ((entry & 0x8000U) != 0U) {
          SID_MP3_TAKE(wide)
          wide  = entry & 7U;
          entry = book[((entry >> 3U) & 0xFFFU) + static_cast<std::uint32_t>(cache >> (cache_bits - wide))];
        }
        SID_MP3_TAKE(entry >> 8U)
        live |= entry & 0xFFU;
        for (std::uint32_t j = 0U; j < 2U; ++j, entry >>= 4U) {
          const std::uint32_t value = entry & 15U;
          q26 line;
          if ((value == 15U) && (linbits != 0U)) {
            fill(cache, have, next);
            std::int32_t up = 0;
            const std::uint32_t p = power43(value + static_cast<std::uint32_t>(cache >> (cache_bits - linbits)), up);
            line = amplitude(p, mant, shift - up);
            SID_MP3_TAKE(linbits)
          }
          else {
            SID_MP3_LINE(value, line)
          }
          // a value that is not 0 has a sign behind it
          const std::uint32_t some  = (value != 0U) ? 1U : 0U;
          const std::uint32_t minus = 0U - (static_cast<std::uint32_t>(cache >> (cache_bits - 1U)) & some);
          at[j * step] = (line ^ minus) - minus;
          SID_MP3_TAKE(some)
        }
        at += 2U * step;
      } while (--n != 0);
      big -= pairs;
    } while ((big > 0) && (count-- > 0));
  }

  // quadruples of the values 0 and 1, to the end of the bits
  const std::uint8_t* quads = &table_quads()[(g.quads != 0U) ? static_cast<std::uint32_t>(number::count1_b) : 0U];
  std::int32_t pairs = 1 - big;       // of the band that are left, + 1
  for (;;) {
    fill(cache, have, next);
    std::uint32_t entry = quads[static_cast<std::uint32_t>(cache >> (cache_bits - 4U))];
    if ((entry & 8U) == 0U) {
      entry = quads[(entry >> 3U) + static_cast<std::uint32_t>(static_cast<bit_cache>(cache << 4U) >> (cache_bits - (entry & 3U)))];
    }
    SID_MP3_TAKE(entry & 7U)
    if (SID_MP3_POS() > limit) {
      break;
    }
    bool done = false;
    for (std::uint32_t j = 0U; j < 2U; ++j, entry <<= 2U) {
      if (--pairs == 0) {
        pairs = width[band] / 2;
        if (pairs == 0) {
          done = true;
          break;
        }
        SID_MP3_BAND();
      }
      live |= entry & 0xC0U;
      for (std::uint32_t i = 0U; i < 2U; ++i) {
        const std::uint32_t some  = (entry >> (7U - i)) & 1U;
        const std::uint32_t minus = 0U - (static_cast<std::uint32_t>(cache >> (cache_bits - 1U)) & some);
        at[i * step] = ((one & (0U - some)) ^ minus) - minus;
        SID_MP3_TAKE(some)
      }
      at += 2U * step;
    }
    if (done) {
      break;
    }
  }
  SID_MP3_BAND_END()
#undef SID_MP3_TAKE
#undef SID_MP3_POS
#undef SID_MP3_BAND
#undef SID_MP3_BAND_END
#undef SID_MP3_LINE
  return lines;
}


// ----- stereo -----

// 2^(-steps / 4) with 30 bits behind the point
inline std::int32_t quieter(std::uint32_t steps)
{
  static const std::int32_t quarter[4] = { number::gain_0, number::gain_1, number::gain_2, number::gain_3 };
  const std::uint32_t octaves = (steps + 3U) >> 2U;
  return (octaves > 30U) ? 0 : (quarter[(octaves * 4U) - steps] >> octaves);
}


/**
 * Make left and right of a granule that has them as middle and side, or as one channel and the share of each side
 * (intensity stereo)
 * \param left, right The lines of both channels
 * \param h Header of the frame
 * \param g Granule of the left channel, its bands count for both
 * \param position Intensity positions: the scale factors of the right channel
 * \param fine MPEG-2: the intensity positions are steps of sqrt(2), not of 2^(1/4)
 * \param width, first The bands
 * \param last Per window the last band of the right channel that has a value (huffman())
 */
inline void stereo(q26* left, q26* right, const std::uint8_t* h, const granule_info& g, std::uint8_t* position, bool fine,
                   const std::uint8_t* width, const std::uint16_t* first, const std::int8_t* last)
{
  const bool middle = (h[3] & 0x20U) != 0U;
  if ((h[3] & 0x10U) == 0U) {
    if (middle) {
      for (std::uint32_t i = 0U; i < 576U; ++i) {
        const q26 a = left[i];
        const q26 b = right[i];
        left[i]  = a + b;
        right[i] = a - b;
      }
    }
    return;
  }

  // intensity stereo begins behind the last band of the right channel that has a value, per window
  const bool          mpeg1 = header_version(h) == 2U;
  const std::uint32_t bands_of = static_cast<std::uint32_t>(g.n_long) + g.n_short;
  const std::uint32_t blocks   = (g.n_short != 0U) ? 3U : 1U;
  std::int32_t top[3] = { last[0], last[1], last[2] };
  if (g.n_long != 0U) {
    const std::int32_t highest = (top[0] > top[1]) ? ((top[0] > top[2]) ? top[0] : top[2]) : ((top[1] > top[2]) ? top[1] : top[2]);
    top[0] = top[1] = top[2] = highest;
  }
  // the last band has no position of its own: that of the band before
  for (std::uint32_t i = 0U; i < blocks; ++i) {
    const std::uint32_t end  = bands_of - blocks + i;
    const std::int32_t  prev = static_cast<std::int32_t>(end) - static_cast<std::int32_t>(blocks);
    position[end] = (top[i] >= prev) ? static_cast<std::uint8_t>(mpeg1 ? 3U : 0U) : position[prev];
  }

  for (std::uint32_t i = 0U; i < bands_of; ++i) {
    const std::uint32_t step = (i < g.n_long) ? 1U : 3U;
    q26*                l    = &left[first[i]];
    q26*                r    = &right[first[i]];
    const std::uint32_t ipos = position[i];
    if ((static_cast<std::int32_t>(i) > top[i % 3U]) && (ipos < (mpeg1 ? 7U : 64U))) {
      std::int32_t kl;
      std::int32_t kr;
      if (mpeg1) {
        kl = table_pan()[2U * ipos];
        kr = table_pan()[(2U * ipos) + 1U];
      }
      else {
        kl = number::gain_0;
        kr = quieter(((ipos + 1U) >> 1U) << (fine ? 1U : 0U));
        if ((ipos & 1U) != 0U) {
          kl = kr;
          kr = number::gain_0;
        }
      }
      if (middle) {
        // the gain of the granule has the 1 / sqrt(2) of middle and side in it
        kl = static_cast<std::int32_t>(mul(static_cast<q26>(kl), number::gain_2));
        kr = static_cast<std::int32_t>(mul(static_cast<q26>(kr), number::gain_2));
      }
      for (std::uint32_t k = 0U; k < width[i]; ++k) {
        const q26 a = l[k * step];
        l[k * step] = mul(a, kl);
        r[k * step] = mul(a, kr);
      }
    }
    else if (middle) {
      for (std::uint32_t k = 0U; k < width[i]; ++k) {
        const q26 a = l[k * step];
        const q26 b = r[k * step];
        l[k * step] = a + b;
        r[k * step] = a - b;
      }
    }
  }
}


// ----- from the lines to the subbands -----

// take away the alias between two subbands of long blocks, for the first 'count' borders
inline void alias(q26* x, std::uint32_t count)
{
  const std::uint32_t* c = table_alias();
  for (; count != 0U; --count, x += 18) {
    turn(x[18], x[17], c[0], c[8]);
    turn(x[19], x[16], c[1], c[9]);
    turn(x[20], x[15], c[2], c[10]);
    turn(x[21], x[14], c[3], c[11]);
    turn(x[22], x[13], c[4], c[12]);
    turn(x[23], x[12], c[5], c[13]);
    turn(x[24], x[11], c[6], c[14]);
    turn(x[25], x[10], c[7], c[15]);
  }
}


// transform of 9 values (DCT-III), in place
inline void dct9(q26* y)
{
  q26 s0 = y[0];
  q26 s2 = y[2];
  q26 s4 = y[4];
  q26 s6 = y[6];
  q26 s8 = y[8];
  q26 t0 = s0 + half(s6);
  s0 -= s6;
  q26 t4 = scale(s4 + s2, number::cos_20);
  q26 t2 = scale(s8 + s2, number::cos_40);
  s6 = scale(s4 - s8, number::cos_80);
  s4 += s8 - s2;

  s2 = s0 - half(s4);
  y[4] = s4 + s0;
  s8 = t0 - t2 + s6;
  s0 = t0 - t4 + t2;
  s4 = t0 + t4 - s6;

  q26 s1 = y[1];
  q26 s3 = y[3];
  q26 s5 = y[5];
  q26 s7 = y[7];

  s3 = scale(s3, number::cos_30);
  t0 = scale(s5 + s1, number::cos_10);
  t4 = scale(s5 - s7, number::cos_70);
  t2 = scale(s1 + s7, number::cos_50);
  s1 = scale(s1 - s5 - s7, number::cos_30);

  s5 = t0 - s3 - t2;
  s7 = t4 - s3 - t0;
  s3 = t4 + s3 - t2;

  y[0] = s4 - s7;
  y[1] = s2 + s1;
  y[2] = s0 - s3;
  y[3] = s8 + s5;
  y[5] = s8 - s5;
  y[6] = s0 + s3;
  y[7] = s2 - s1;
  y[8] = s4 + s7;
}


/**
 * Long blocks: the 18 lines of each subband become 18 samples of it (IMDCT of 36 values, its window, and the half
 * of the block before added)
 * \param x The subbands, 18 values each
 * \param overlap 9 values per subband: the other half of the block, for the next one
 * \param stop The block is a stop block: it follows short blocks
 * \param count Subbands
 */
inline void imdct36(q26* x, q26* overlap, bool stop, std::uint32_t count)
{
  const std::uint32_t* tw = table_twiddles();
  for (; count != 0U; --count, x += 18, overlap += 9) {
    q26 co[9];
    q26 si[9];
    co[0] = 0U - x[0];
    si[0] = x[17];
    for (std::uint32_t i = 0U; i < 4U; ++i) {
      si[8U - (2U * i)] = x[(4U * i) + 1U] - x[(4U * i) + 2U];
      co[1U + (2U * i)] = x[(4U * i) + 1U] + x[(4U * i) + 2U];
      si[7U - (2U * i)] = x[(4U * i) + 4U] - x[(4U * i) + 3U];
      co[2U + (2U * i)] = 0U - (x[(4U * i) + 3U] + x[(4U * i) + 4U]);
    }
    dct9(co);
    dct9(si);
    si[1] = 0U - si[1];
    si[3] = 0U - si[3];
    si[5] = 0U - si[5];
    si[7] = 0U - si[7];

    for (std::uint32_t i = 0U; i < 9U; ++i) {
      // the last rotation of the transform: one half is for the next block; the other one and the half the
      // block before left are turned by the window
      q26 before = overlap[i];
      turn(co[i], si[i], tw[i], tw[9U + i]);
      overlap[i] = co[i];
      if (!stop) {
        turn(before, si[i], tw[8U - i], tw[17U - i]);
      }
      else if (i >= 6U) {
        turn(before, si[i], tw[25U - (3U * i)], tw[34U - (3U * i)]);
      }
      x[i]       = before;
      x[17U - i] = si[i];
    }
  }
}


// transform of 3 values
inline void idct3(q26 x0, q26 x1, q26 x2, q26* to)
{
  const q26 m1 = scale(x1, number::cos_30);
  const q26 a1 = x0 - half(x2);
  to[1] = x0 + x2;
  to[0] = a1 + m1;
  to[2] = a1 - m1;
}


// one of the three short blocks of a subband: IMDCT of 12 values with its window
inline void imdct12(const q26* x, q26* to, q26* overlap)
{
  const std::uint32_t* tw = table_twiddles();
  q26 co[3];
  q26 si[3];
  idct3(0U - x[0], x[6] + x[3], x[12] + x[9], co);
  idct3(x[15], x[12] - x[9], x[6] - x[3], si);
  si[1] = 0U - si[1];
  for (std::uint32_t i = 0U; i < 3U; ++i) {
    q26 before = overlap[i];
    turn(co[i], si[i], tw[(3U * i) + 1U], tw[(3U * i) + 10U]);
    overlap[i] = co[i];
    turn(before, si[i], tw[7U - (3U * i)], tw[16U - (3U * i)]);
    to[i]      = before;
    to[5U - i] = si[i];
  }
}


// short blocks: three blocks of 6 lines per subband
inline void imdct_short(q26* x, q26* overlap, std::uint32_t count)
{
  for (; count != 0U; --count, x += 18, overlap += 9) {
    q26 lines[18];
    for (std::uint32_t i = 0U; i < 18U; ++i) {
      lines[i] = x[i];
    }
    for (std::uint32_t i = 0U; i < 6U; ++i) {
      x[i] = overlap[i];
    }
    imdct12(lines, &x[6], &overlap[6]);
    imdct12(&lines[1], &x[12], &overlap[6]);
    imdct12(&lines[2], overlap, &overlap[6]);
  }
}


// transform of the 32 subband samples of a time slot (DCT-II): to[n * step] = sum of x[k * 18] * cos(n (2 k + 1) pi / 64)
inline void dct32(const q26* x, q26* to, std::uint32_t step)
{
  const std::uint32_t* sec = table_secants();
  q26 t[4][8];
  for (std::uint32_t i = 0U; i < 8U; ++i) {
    // fewer bits behind the point from here: the sums of the filter bank need the room
    const q26 x0 = less(x[i * 18U]);
    const q26 x1 = less(x[(15U - i) * 18U]);
    const q26 x2 = less(x[(16U + i) * 18U]);
    const q26 x3 = less(x[(31U - i) * 18U]);
    const q26 t0 = x0 + x3;
    const q26 t1 = x1 + x2;
    // a secant that is 1.0 and more is halved in the table, its last 5 bits say how often
    const std::uint32_t first = sec[3U * i];
    const std::uint32_t third = sec[(3U * i) + 2U];
    const q26 t2 = scale_any(x1 - x2, first) << (first & 31U);
    const q26 t3 = scale_any(x0 - x3, sec[(3U * i) + 1U]);
    t[0][i] = t0 + t1;
    t[1][i] = scale_any(t0 - t1, third) << (third & 31U);
    t[2][i] = t3 + t2;
    t[3][i] = scale_any(t3 - t2, third) << (third & 31U);
  }
  for (std::uint32_t i = 0U; i < 4U; ++i) {
    q26* y = t[i];
    q26 x0 = y[0];
    q26 x1 = y[1];
    q26 x2 = y[2];
    q26 x3 = y[3];
    q26 x4 = y[4];
    q26 x5 = y[5];
    q26 x6 = y[6];
    q26 x7 = y[7];
    q26 xt = x0 - x7;
    x0 += x7;
    x7 = x1 - x6;
    x1 += x6;
    x6 = x2 - x5;
    x2 += x5;
    x5 = x3 - x4;
    x3 += x4;
    x4 = x0 - x3;
    x0 += x3;
    x3 = x1 - x2;
    x1 += x2;
    y[0] = x0 + x1;
    y[4] = scale(x0 - x1, number::cos_45);
    x5 = x5 + x6;
    x6 = scale(x6 + x7, number::cos_45);
    x7 = x7 + xt;
    x3 = scale(x3 + x4, number::cos_45);
    x5 -= scale(x7, number::tan_11);       // a turn by pi / 8
    x7 += scale(x5, number::sin_22);
    x5 -= scale(x7, number::tan_11);
    x0 = xt - x6;
    xt += x6;
    y[1] = scale(xt + x7, number::sec_1);
    y[2] = scale(x4 + x3, number::sec_2);
    y[3] = scale(x0 - x5, number::sec_3);
    y[5] = scale(x0 + x5, number::sec_5);
    x4 -= x3;
    y[6] = x4 + scale(x4, number::sec_6);
    y[7] = scale(xt - x7, number::sec_7) << 3U;
  }
  for (std::uint32_t i = 0U; i < 7U; ++i, to += 4U * step) {
    to[0]         = t[0][i];
    to[step]      = t[2][i] + t[3][i] + t[3][i + 1U];
    to[2U * step] = t[1][i] + t[1][i + 1U];
    to[3U * step] = t[2][i + 1U] + t[3][i] + t[3][i + 1U];
  }
  to[0]         = t[0][7];
  to[step]      = t[2][7] + t[3][7];
  to[2U * step] = t[1][7];
  to[3U * step] = t[3][7];
}


// a sum of the filter bank as a sample
inline std::int16_t sample(q26 sum)
{
  const std::int32_t value = static_cast<std::int32_t>(sum + 136U) >> 8U;     // 23 bits behind the point: rounded
  return static_cast<std::int16_t>((value > 32767) ? 32767 : ((value < -32768) ? -32768 : value));
}


// The filter bank: a sample is the sum of 16 products, the transforms of the 16 newest time slots with the taps of
// the window. 8 of the slots are of the same kind as the newest one (even or odd), 8 of the other kind; the 8 of a
// kind are in a row in the ring. Which tap the first one has depends on where the newest slot is; the taps of the
// others follow it in the table, which has every row twice for that. A slot is a part of two samples, m and 32 - m:
// its two taps are next to each other in the table (see tools/mp3_tables.py).

/**
 * The sound of a time slot of a mono stream: 32 samples
 * \param ring The transforms of the last 16 slots: [(number of the transform * 16 + slot) * 2]
 * \param newest Slot in the ring
 * \param to The samples, every second place of it: to[2 i]
 */
inline void window(const q26* ring, std::uint32_t newest, std::int16_t* to)
{
  const std::int32_t* w    = table_window();
  const std::uint32_t odd  = newest & 1U;
  const std::uint32_t same = newest >> 1U;                // tap of place j of the same kind: (same - j) & 7
  const std::uint32_t side = (same + odd + 7U) & 7U;      // and of the other kind: (side - j) & 7

// the upper half of a product
#define SID_MP3_HIGH(v, c)    static_cast<q26>((static_cast<std::int64_t>(static_cast<std::int32_t>(v)) * (c)) >> 32U)

// 8 slots of a kind with their taps, which are 'step' apart
#define SID_MP3_TAPS(v, c, step)                                                          \
  (SID_MP3_HIGH(v[0], c[0])            + SID_MP3_HIGH(v[4], c[(step)])      +             \
   SID_MP3_HIGH(v[8], c[2 * (step)])   + SID_MP3_HIGH(v[12], c[3 * (step)]) +             \
   SID_MP3_HIGH(v[16], c[4 * (step)])  + SID_MP3_HIGH(v[20], c[5 * (step)]) +             \
   SID_MP3_HIGH(v[24], c[6 * (step)])  + SID_MP3_HIGH(v[28], c[7 * (step)]))

  // sample 0: the slots of the same kind, less those of the other kind
  const q26*          e  = &ring[(256U + odd) * 2U];        // transform 16 + m, the slots of the same kind
  const q26*          o  = &ring[(257U - odd) * 2U];        // transform 16 - m, the slots of the other kind
  const std::int32_t* ce = &w[same + 8U];                   // their taps
  const std::int32_t* co = &w[side + 24U];
  to[0] = sample(SID_MP3_TAPS(e, ce, -1) - SID_MP3_TAPS(o, co, -1));
  // samples m and 32 - m: the pairs of taps of the same kind fall, those of the other kind rise and are the other
  // way round
  for (std::uint32_t m = 1U; m < 16U; ++m) {
    e  += 32;
    o  -= 32;
    ce  = &w[(32U * m) + 16U + (2U * same)];
    co  = &w[(32U * m) + 14U - (2U * side)];
    to[2U * m]         = sample(SID_MP3_TAPS(e, ce, -2) - SID_MP3_TAPS(o, (co + 1), 2));
    to[2U * (32U - m)] = sample(SID_MP3_TAPS(e, (ce + 1), -2) + SID_MP3_TAPS(o, co, 2));
  }
  // sample 16 has the slots of the other kind only, of transform 0
  o  = &ring[(1U - odd) * 2U];
  co = &w[side + 520U];
  to[32] = sample(0U - SID_MP3_TAPS(o, co, -1));
#undef SID_MP3_TAPS
#undef SID_MP3_HIGH
}


/**
 * The sound of a time slot of a stereo stream: 32 stereo frames, both channels in one pass. A tap of the window is
 * read once for the two channels, and a slot once for the two samples it is a part of.
 * The sums are numbers with a sign here, for the order they are written in: a compiler is free to add numbers
 * without a sign in another order, and reads all slots and taps first then, more than it has registers for.
 * No sum can be too large: the taps of a sample are below 2^32 together, so its 16 products are below 2^31 for any
 * numbers in the ring (tools/mp3_tables.py checks that)
 * \param ring The transforms of the last 16 slots: [(number of the transform * 16 + slot) * 2 + channel]
 * \param newest Slot in the ring
 * \param to The samples: L, R, L, R ...
 */
inline void window_both(const q26* ring, std::uint32_t newest, std::int16_t* to)
{
  const std::int32_t* w    = table_window();
  const std::uint32_t odd  = newest & 1U;
  const std::uint32_t same = newest >> 1U;
  const std::uint32_t side = (same + odd + 7U) & 7U;

// the upper half of a product
#define SID_MP3_HIGH(v, c)    static_cast<std::int32_t>((static_cast<std::int64_t>(static_cast<std::int32_t>(v)) * (c)) >> 32U)

// a slot of both channels with a tap
#define SID_MP3_ONE(v, i, c, j)                                                           \
  {                                                                                       \
    const std::int32_t tap = c[j];                                                        \
    l0 += SID_MP3_HIGH(v[i], tap);                                                        \
    r0 += SID_MP3_HIGH(v[(i) + 1], tap);                                                  \
  }

// a slot of both channels with its pair of taps: a for sample m, b for sample 32 - m
#define SID_MP3_TWO(v, i, c, a, b, op)                                                    \
  {                                                                                       \
    const q26          vl = v[i];                                                         \
    const q26          vr = v[(i) + 1];                                                   \
    const std::int32_t ca = c[a];                                                         \
    const std::int32_t cb = c[b];                                                         \
    l0 op SID_MP3_HIGH(vl, ca);                                                           \
    r0 op SID_MP3_HIGH(vr, ca);                                                           \
    l1 += SID_MP3_HIGH(vl, cb);                                                           \
    r1 += SID_MP3_HIGH(vr, cb);                                                           \
  }

  // samples m and 32 - m: the pairs of taps of the same kind fall, those of the other kind rise and are the other
  // way round
  const q26* e = &ring[(256U + odd) * 2U];                // transform 16 + m, the slots of the same kind
  const q26* o = &ring[(257U - odd) * 2U];                // transform 16 - m, the slots of the other kind
  for (std::uint32_t m = 1U; m < 16U; ++m) {
    e += 32;
    o -= 32;
    const std::int32_t* ce = &w[(32U * m) + 16U + (2U * same)];
    const std::int32_t* co = &w[(32U * m) + 14U - (2U * side)];
    std::int32_t l0 = 0;
    std::int32_t r0 = 0;
    std::int32_t l1 = 0;
    std::int32_t r1 = 0;
    SID_MP3_TWO(e, 0, ce, 0, 1, +=)       SID_MP3_TWO(e, 4, ce, -2, -1, +=)
    SID_MP3_TWO(e, 8, ce, -4, -3, +=)     SID_MP3_TWO(e, 12, ce, -6, -5, +=)
    SID_MP3_TWO(e, 16, ce, -8, -7, +=)    SID_MP3_TWO(e, 20, ce, -10, -9, +=)
    SID_MP3_TWO(e, 24, ce, -12, -11, +=)  SID_MP3_TWO(e, 28, ce, -14, -13, +=)
    SID_MP3_TWO(o, 0, co, 1, 0, -=)      SID_MP3_TWO(o, 4, co, 3, 2, -=)
    SID_MP3_TWO(o, 8, co, 5, 4, -=)      SID_MP3_TWO(o, 12, co, 7, 6, -=)
    SID_MP3_TWO(o, 16, co, 9, 8, -=)     SID_MP3_TWO(o, 20, co, 11, 10, -=)
    SID_MP3_TWO(o, 24, co, 13, 12, -=)   SID_MP3_TWO(o, 28, co, 15, 14, -=)
    to[2U * m]                = sample(static_cast<q26>(l0));
    to[(2U * m) + 1U]         = sample(static_cast<q26>(r0));
    to[2U * (32U - m)]        = sample(static_cast<q26>(l1));
    to[(2U * (32U - m)) + 1U] = sample(static_cast<q26>(r1));
  }
  // samples 0 and 16 have no other one. 0: the slots of the same kind, less those of the other kind; 16: none of
  // the same kind
  std::int32_t same_l = 0;
  std::int32_t same_r = 0;
  for (std::uint32_t part = 0U; part < 3U; ++part) {
    const q26*          v = &ring[((part == 0U) ? (256U + odd) : (((part == 1U) ? 257U : 1U) - odd)) * 2U];
    const std::int32_t* c = &w[(part == 0U) ? (same + 8U) : (side + ((part == 1U) ? 24U : 520U))];
    std::int32_t l0 = 0;
    std::int32_t r0 = 0;
    SID_MP3_ONE(v, 0, c, 0)    SID_MP3_ONE(v, 4, c, -1)   SID_MP3_ONE(v, 8, c, -2)   SID_MP3_ONE(v, 12, c, -3)
    SID_MP3_ONE(v, 16, c, -4)  SID_MP3_ONE(v, 20, c, -5)  SID_MP3_ONE(v, 24, c, -6)  SID_MP3_ONE(v, 28, c, -7)
    if (part == 0U) {
      same_l = l0;
      same_r = r0;
    }
    else {
      std::int16_t* out = (part == 1U) ? to : &to[32];
      out[0] = sample(static_cast<q26>(same_l - l0));
      out[1] = sample(static_cast<q26>(same_r - r0));
      same_l = 0;
      same_r = 0;
    }
  }
#undef SID_MP3_TWO
#undef SID_MP3_ONE
#undef SID_MP3_HIGH
}


// ----- a frame -----

// forget the sound of a channel
inline void silence(state& s, std::uint32_t ch)
{
  std::memset(s.overlap[ch], 0, sizeof(s.overlap[ch]));
  for (std::uint32_t i = ch; i < 1024U; i += 2U) {
    s.ring[i] = 0U;
  }
  s.active[ch] = 0U;
}


// forget the sound before: after a gap the next frame begins in silence
inline void silence(state& s)
{
  silence(s, 0U);
  silence(s, 1U);
}


/**
 * Decode a granule of the frame: from the sound bytes to the subband samples of both channels
 * \param s The state
 * \param gr The granule
 */
inline void granule(state& s, std::uint32_t gr)
{
  const std::uint8_t* h   = s.header;
  const std::uint32_t nch = header_mono(h) ? 1U : 2U;
  const granule_info* g   = &s.info[gr * nch];
  const bool joint     = (h[3] & 0xC0U) == 0x40U;
  const bool intensity = joint && ((h[3] & 0x10U) != 0U);
  const bool middle    = joint && ((h[3] & 0x20U) != 0U);
  std::uint8_t  width[2][40];
  std::uint16_t first[2][40];
  std::int8_t   top[2][3];
  std::uint32_t lines[2] = { 0U, 0U };      // lines of a channel up to the last one that is not 0

  reader bits = { s.main, s.bit, s.fill * 8U };
  for (std::uint32_t ch = 0U; ch < nch; ++ch) {
    for (std::uint32_t i = 0U; i < 576U; ++i) {
      s.granule[ch][i] = 0U;
    }
    const std::uint32_t end = bits.pos + g[ch].part23;
    std::uint8_t factor[40];
    bands(h, g[ch], width[ch], first[ch]);
    scale_factors(s, g[ch], ch, intensity, bits, factor);
    top[ch][0] = top[ch][1] = top[ch][2] = -1;
    if (bits.pos <= end) {
      lines[ch] = huffman(s.granule[ch], g[ch], s.main, bits.pos, end, width[ch], first[ch], factor,
                          static_cast<std::int32_t>(g[ch].global_gain) - 210 - (middle ? 2 : 0), top[ch]);
    }
    bits.pos = end;
  }
  s.bit = bits.pos;

  if ((nch == 2U) && joint) {
    // the head with the bits of the joint stereo only
    const std::uint8_t mode[4] = { h[0], h[1], h[2], static_cast<std::uint8_t>(h[3] & (intensity ? 0x30U : 0x20U)) };
    stereo(s.granule[0], s.granule[1], mode, g[0], s.scf[1], (g[1].compress & 1U) != 0U, width[0], first[0], top[1]);
    lines[0] = (lines[0] > lines[1]) ? lines[0] : lines[1];       // a channel can have the sound of the other one
    lines[1] = lines[0];
  }

  for (std::uint32_t ch = 0U; ch < nch; ++ch) {
    q26* x = s.granule[ch];
    // the lowest subbands of a mixed granule are long blocks: the lines of its long bands
    std::uint32_t wide = 0U;
    if (g[ch].mixed != 0U) {
      wide = (g[ch].n_short != 0U) ? (static_cast<std::uint32_t>(first[ch][g[ch].n_long]) / 18U)
                                   : (((header_version(h) == 0U) && (((h[2] >> 2U) & 3U) == 2U)) ? 4U : 2U);
    }
    // only the subbands that have sound are transformed: those with lines that are not 0 (the alias reduction
    // carries sound one subband up) and those the granule before left sound for
    std::uint32_t rows    = (lines[ch] + 17U) / 18U;
    rows = (rows < 32U) ? rows : 32U;
    std::uint32_t borders = (g[ch].block_type == 2U) ? ((wide != 0U) ? (wide - 1U) : 0U) : 31U;
    borders = (borders < rows) ? borders : rows;
    alias(x, borders);
    if ((borders != 0U) && (rows < 32U)) {
      ++rows;
    }
    const std::uint32_t count = (rows > s.active[ch]) ? rows : s.active[ch];
    s.active[ch] = static_cast<std::uint8_t>(rows);
    const std::uint32_t low = (wide < count) ? wide : count;
    if (low != 0U) {
      imdct36(x, s.overlap[ch], false, low);
    }
    if (g[ch].block_type == 2U) {
      imdct_short(&x[low * 18U], &s.overlap[ch][low * 9U], count - low);
    }
    else {
      imdct36(&x[low * 18U], &s.overlap[ch][low * 9U], g[ch].block_type == 3U, count - low);
    }
    // every second sample of every second subband has the other sign
    for (std::uint32_t band = 1U; band < count; band += 2U) {
      for (std::uint32_t i = 1U; i < 18U; i += 2U) {
        x[(band * 18U) + i] = 0U - x[(band * 18U) + i];
      }
    }
  }
}


// the sound of the next time slot of the granule: 32 stereo frames
inline void slot(state& s, std::int16_t* stereo)
{
  s.newest = static_cast<std::uint8_t>((s.newest + 1U) & 15U);
  for (std::uint32_t ch = 0U; ch < s.channels; ++ch) {
    dct32(&s.granule[ch][s.slot], &s.ring[(2U * s.newest) + ch], 32U);
  }
  if (s.channels == 2U) {
    window_both(s.ring, s.newest, stereo);
  }
  else {
    window(s.ring, s.newest, stereo);
    for (std::uint32_t i = 0U; i < 32U; ++i) {
      stereo[(2U * i) + 1U] = stereo[2U * i];
    }
  }
  ++s.slot;
}


// ----- the stream -----

inline std::size_t feed(state& s, const std::uint8_t* data, std::size_t size);


// look for the head of a frame
inline void seek(state& s)
{
  s.phase  = phase_sync;
  s.have   = 0U;
  s.window = 0U;
}


// the frames do not follow one another any more
inline void lost(state& s)
{
  if (s.locked != 0U) {
    silence(s);
  }
  s.locked = 0U;
  s.fill   = 0U;
}


// the 4 bytes of next were no head where one was expected: they can be the begin of one
inline void again(state& s)
{
  const std::uint8_t bytes[4] = { s.next[0], s.next[1], s.next[2], s.next[3] };
  seek(s);
  (void)feed(s, bytes, 4U);
}


// a frame begins with the head h: false if it cannot be a frame
inline bool frame_begin(state& s, const std::uint8_t* h)
{
  const std::uint32_t side = header_side(h) + (((h[1] & 1U) == 0U) ? 2U : 0U);
  const std::uint32_t size = header_bytes(h);
  if (size < (4U + side)) {
    return false;
  }
  for (std::uint32_t i = 0U; i < 4U; ++i) {
    s.header[i] = h[i];
  }
  s.frame = size;
  s.need  = side;
  s.have  = 0U;
  s.phase = phase_side;
  return true;
}


// the stream has ended: the bytes that come are a new one, nothing of this one sounds in it
inline void finish(state& s)
{
  silence(s);
  s.fill    = 0U;
  s.have    = 0U;
  s.locked  = 0U;
  s.held    = 0U;
  s.pending = 0U;
  s.tail    = 0U;
  s.over    = 0U;
  s.first   = 1U;
  s.newest  = 0U;
  s.phase   = phase_tag;
}


// the frame is given or passed over: what comes
inline void frame_done(state& s)
{
  if (s.over != 0U) {
    finish(s);
  }
  else if (s.pending != 0U) {
    s.pending = 0U;
    if (!frame_begin(s, s.next)) {
      lost(s);
      seek(s);
    }
  }
  else if (s.tail != 0U) {
    s.tail = 0U;
    lost(s);
    again(s);
  }
  else if (s.locked != 0U) {
    s.phase = phase_head;
    s.have  = 0U;
  }
  else {
    seek(s);
  }
}


// all bytes of the frame are here, and it is a frame: can it be decoded?
inline void frame_ready(state& s)
{
  const std::uint8_t* h    = s.header;
  const std::uint32_t nch  = header_mono(h) ? 1U : 2U;
  const std::uint32_t many = (header_version(h) == 2U) ? 2U : 1U;
  bool play = (s.bad == 0U) && (s.begin <= s.fresh);
  if (play) {
    std::uint32_t bits = 0U;
    for (std::uint32_t i = 0U; i < (many * nch); ++i) {
      bits += s.info[i].part23;
    }
    play = bits <= ((s.fill - (s.fresh - s.begin)) * 8U);
  }
  if (play && (s.first != 0U) && ((s.fill - s.fresh) >= 4U)) {
    // the first frame of a file can be one without sound, with the name of the encoder and the length
    const std::uint8_t* tag = &s.main[s.fresh];
    if (((tag[0] == 'X') && (tag[1] == 'i') && (tag[2] == 'n') && (tag[3] == 'g')) ||
        ((tag[0] == 'I') && (tag[1] == 'n') && (tag[2] == 'f') && (tag[3] == 'o'))) {
      s.first = 0U;
      frame_done(s);
      return;
    }
  }
  if (!play) {
    silence(s);
    frame_done(s);
    return;
  }
  s.first    = 0U;
  for (std::uint32_t i = 0U; i < 16U; ++i) {
    s.main[s.fill + i] = 0U;          // reading behind the end gives zeros
  }
  if ((nch == 2U) && (s.channels == 1U)) {
    // stereo behind mono: the second channel begins in silence, not with what it played before the mono frames
    silence(s, 1U);
  }
  s.bit      = (s.fresh - s.begin) * 8U;
  s.rate     = header_rate(h);
  s.kbps     = static_cast<std::uint16_t>(header_kbps(h));
  s.channels = static_cast<std::uint8_t>(nch);
  s.at       = 0U;
  s.slot     = 18U;
  s.phase    = phase_ready;
}


// the side info of the frame is here
inline void frame_side(state& s)
{
  std::uint32_t begin = 0U;
  bool good = side_info(s, begin);
  if (good && ((s.header[1] & 1U) == 0U)) {
    const std::uint32_t sum = crc16(crc16(0xFFFFU, &s.header[2], 2U), &s.side[2], s.need - 2U);
    good = sum == ((static_cast<std::uint32_t>(s.side[0]) << 8U) | s.side[1]);
  }
  if (!good && (s.locked == 0U)) {
    s.skipped += 4U + s.need;       // no frame
    seek(s);
    return;
  }
  s.bad   = good ? 0U : 1U;
  s.begin = static_cast<std::uint16_t>(begin);
  // keep the last bytes of the frames before: sound of this frame can begin there
  const std::uint32_t keep = (s.fill < reservoir_max) ? s.fill : static_cast<std::uint32_t>(reservoir_max);
  if (s.fill != keep) {
    std::memmove(s.main, &s.main[s.fill - keep], keep);
  }
  s.fill  = keep;
  s.fresh = keep;
  s.need  = s.frame - 4U - s.need;
  s.have  = 0U;
  s.phase = phase_body;
}


// all bytes of the frame are here
inline void frame_body(state& s)
{
  if (s.locked != 0U) {
    frame_ready(s);
  }
  else {
    s.held  = 1U;         // the head of the next frame shows that this is one
    s.phase = phase_head;
    s.have  = 0U;
  }
}


// 4 bytes behind a frame are here
inline void frame_head(state& s)
{
  const bool head = header_valid(s.next) && header_same(s.header, s.next);
  if (s.held != 0U) {
    s.held = 0U;
    const bool end = ((s.next[0] == 'T') && (s.next[1] == 'A') && (s.next[2] == 'G')) ||
                     ((s.next[0] == 'A') && (s.next[1] == 'P') && (s.next[2] == 'E') && (s.next[3] == 'T')) ||
                     ((s.next[0] == 0U) && (s.next[1] == 0U) && (s.next[2] == 0U) && (s.next[3] == 0U));
    if (head) {
      s.locked  = 1U;
      s.pending = 1U;
      frame_ready(s);
    }
    else if (end) {
      s.tail = 1U;        // the last frame of a file, a tag or zeros behind it
      frame_ready(s);
    }
    else {
      s.skipped += s.frame;
      s.fill     = 0U;
      again(s);
    }
  }
  else if (!head || !frame_begin(s, s.next)) {
    lost(s);
    again(s);
  }
}


/**
 * Take bytes of the stream
 * \return Bytes taken: fewer than 'size' when a frame is ready
 */
inline std::size_t feed(state& s, const std::uint8_t* data, std::size_t size)
{
  std::size_t n = 0U;
  while ((n < size) && (s.phase != phase_ready)) {
    switch (s.phase) {
      case phase_tag :
        s.side[s.have++] = data[n++];
        if (s.have == 10U) {
          const std::uint32_t tag = ((static_cast<std::uint32_t>(s.side[6] & 0x7FU) << 21U) | (static_cast<std::uint32_t>(s.side[7] & 0x7FU) << 14U) |
                                     (static_cast<std::uint32_t>(s.side[8] & 0x7FU) << 7U)  |  static_cast<std::uint32_t>(s.side[9] & 0x7FU)) +
                                    (((s.side[5] & 0x10U) != 0U) ? 10U : 0U);
          if ((s.side[0] == 'I') && (s.side[1] == 'D') && (s.side[2] == '3') && (tag <= tag_max)) {
            s.skip  = tag;
            s.phase = phase_skip;
            if (s.skip == 0U) {
              seek(s);
            }
          }
          else {
            std::uint8_t bytes[10];
            for (std::uint32_t i = 0U; i < 10U; ++i) {
              bytes[i] = s.side[i];
            }
            seek(s);
            (void)feed(s, bytes, 10U);
          }
        }
        break;

      case phase_skip : {
        const std::size_t take = ((size - n) < s.skip) ? (size - n) : s.skip;
        n      += take;
        s.skip -= static_cast<std::uint32_t>(take);
        if (s.skip == 0U) {
          seek(s);
        }
        break;
      }

      case phase_sync : {
        s.window = (s.window << 8U) | data[n++];
        ++s.skipped;
        if (++s.have >= 4U) {
          const std::uint8_t h[4] = { static_cast<std::uint8_t>(s.window >> 24U), static_cast<std::uint8_t>(s.window >> 16U),
                                      static_cast<std::uint8_t>(s.window >> 8U),  static_cast<std::uint8_t>(s.window) };
          if (header_valid(h) && frame_begin(s, h)) {
            s.skipped -= 4U;
          }
        }
        break;
      }

      case phase_side :
      case phase_body : {
        const std::size_t left = s.need - s.have;
        const std::size_t take = ((size - n) < left) ? (size - n) : left;
        std::uint8_t*     to   = (s.phase == phase_side) ? &s.side[s.have] : &s.main[s.fill];
        std::memcpy(to, &data[n], take);
        n      += take;
        s.have += static_cast<std::uint32_t>(take);
        if (s.phase == phase_body) {
          s.fill += static_cast<std::uint32_t>(take);
        }
        if (s.have == s.need) {
          if (s.phase == phase_side) {
            frame_side(s);
            if ((s.phase == phase_body) && (s.need == 0U)) {
              frame_body(s);
            }
          }
          else {
            frame_body(s);
          }
        }
        break;
      }

      case phase_head :
        s.next[s.have++] = data[n++];
        if (s.have == 4U) {
          frame_head(s);
        }
        break;

      default :
        break;
    }
  }
  return n;
}


// a new stream
inline void reset(state& s)
{
  std::uint8_t* bytes = reinterpret_cast<std::uint8_t*>(&s);
  for (std::size_t i = 0U; i < sizeof(state); ++i) {
    bytes[i] = 0U;
  }
  s.phase = phase_tag;
  s.first = 1U;
  s.slot  = 18U;
}

} // namespace detail


// working memory of a decoder [bytes]
const std::size_t ram_size = sizeof(detail::state) + sizeof(std::uint32_t);

// frames of sound in a frame of the stream at most
const std::size_t frames_max = 1152U;


// decodes a stream: bytes in, stereo frames out
class decoder
{
private:
  detail::state*  s_;       // in the memory of the application; nullptr: there is not enough of it

public:
  /**
   * \param ram Working memory, it is the decoder's as long as the decoder is used
   * \param size Its size [bytes], mp3mote::ram_size or more
   */
  decoder(void* ram, std::size_t size)
    : s_(nullptr)
  {
    const std::size_t gap = (sizeof(std::uint32_t) - (static_cast<std::size_t>(reinterpret_cast<std::uintptr_t>(ram)) % sizeof(std::uint32_t))) % sizeof(std::uint32_t);
    if ((ram != nullptr) && (size >= (sizeof(detail::state) + gap))) {
      s_ = new (static_cast<std::uint8_t*>(ram) + gap) detail::state;
      detail::reset(*s_);
    }
  }


  // false: the memory is too small, nothing is decoded
  bool ok() const
  { return s_ != nullptr; }


  // a new stream begins
  void reset()
  {
    if (s_ != nullptr) {
      detail::reset(*s_);
    }
  }


  /**
   * Give bytes of the stream, in pieces of any size
   * \param data The bytes
   * \param size Number of bytes
   * \return Bytes taken. Fewer than 'size' (also 0): a frame is complete, read() gives its sound; then go on with
   *         the bytes that were not taken
   */
  std::size_t write(const std::uint8_t* data, std::size_t size)
  { return ((s_ != nullptr) && (data != nullptr)) ? detail::feed(*s_, data, size) : 0U; }


  /**
   * No more bytes will come: the last frame, which has no frame behind it, counts. read() gives its sound.
   * Bytes that are given later are a new stream, as behind reset(); rate(), channels(), kbps() and skipped() stay
   */
  void end()
  {
    if (s_ == nullptr) {
      return;
    }
    detail::state& s = *s_;
    if ((s.phase == detail::phase_tag) && (s.have != 0U)) {
      std::uint8_t bytes[10];
      const std::uint32_t count = s.have;
      for (std::uint32_t i = 0U; i < count; ++i) {
        bytes[i] = s.side[i];
      }
      detail::seek(s);
      (void)detail::feed(s, bytes, count);
    }
    s.over = 1U;
    if ((s.phase == detail::phase_head) && (s.held != 0U)) {
      s.held = 0U;
      detail::frame_ready(s);
    }
    else if (s.phase != detail::phase_ready) {
      detail::finish(s);
    }
  }


  /**
   * Get the sound of the frame
   * \param stereo Buffer for frames * 2 samples: L, R, L, R ...
   * \param frames Frames wanted, any number
   * \return Frames written. Fewer than wanted (also 0): the frame is given, write() the bytes that follow
   */
  std::size_t read(std::int16_t* stereo, std::size_t frames)
  {
    if (s_ == nullptr) {
      return 0U;
    }
    detail::state& s = *s_;
    std::size_t n = 0U;
    while (n < frames) {
      if (s.carry_left != 0U) {
        // the rest of a slot
        const std::uint32_t at = 32U - s.carry_left;
        stereo[n * 2U]        = s.carry[at * 2U];
        stereo[(n * 2U) + 1U] = s.carry[(at * 2U) + 1U];
        --s.carry_left;
        ++n;
        continue;
      }
      if (s.phase != detail::phase_ready) {
        break;
      }
      if (s.slot >= 18U) {
        if (s.at >= ((detail::header_version(s.header) == 2U) ? 2U : 1U)) {
          detail::frame_done(s);
          continue;
        }
        detail::granule(s, s.at++);
        s.slot = 0U;
      }
      if ((frames - n) >= 32U) {
        detail::slot(s, &stereo[n * 2U]);
        n += 32U;
      }
      else {
        detail::slot(s, s.carry);
        s.carry_left = 32U;
      }
    }
    return n;
  }


  // sample rate of the sound read() gave last [Hz]; 0: none yet
  std::uint32_t rate() const
  { return (s_ != nullptr) ? s_->rate : 0U; }


  // channels of the stream: 1 or 2 (read() gives stereo frames for both); 0: none yet
  std::uint32_t channels() const
  { return (s_ != nullptr) ? s_->channels : 0U; }


  // bit rate of the frame read() gave last [kbit/s]
  std::uint32_t kbps() const
  { return (s_ != nullptr) ? s_->kbps : 0U; }


  // bytes of the stream that were no part of a frame: an ID3 tag is not counted
  std::uint32_t skipped() const
  { return (s_ != nullptr) ? s_->skipped : 0U; }
};


// an MP3 file in memory, checked by parse()
typedef struct tag_info {
  const std::uint8_t*   file;       // the file
  std::size_t           size;       // its size [bytes]
  std::uint32_t         rate;       // sample rate [Hz]
  std::uint32_t         frames;     // frames of sound in it (the delay of the decoder is not in it)
  std::uint16_t         kbps;       // bit rate of its first frame [kbit/s]
  std::uint8_t          channels;   // 1 or 2
} info;


/**
 * Check an MP3 file in memory and read what it is
 * \param file The file
 * \param size Its size [bytes]
 * \param result Out: the file
 * \return False if no frame of an MP3 stream is found in it
 */
inline bool parse(const std::uint8_t* file, std::size_t size, info& result)
{
  if (file == nullptr) {
    return false;
  }
  std::size_t at = 0U;
  if ((size >= 10U) && (file[0] == 'I') && (file[1] == 'D') && (file[2] == '3')) {
    at = 10U + ((static_cast<std::size_t>(file[6] & 0x7FU) << 21U) | (static_cast<std::size_t>(file[7] & 0x7FU) << 14U) |
                (static_cast<std::size_t>(file[8] & 0x7FU) << 7U)  |  static_cast<std::size_t>(file[9] & 0x7FU)) +
         (((file[5] & 0x10U) != 0U) ? 10U : 0U);
  }
  // the first head that has a head behind its frame, or the end of the file
  const std::uint8_t* head = nullptr;
  for (; (at + 4U) <= size; ++at) {
    if (detail::header_valid(&file[at])) {
      const std::size_t behind = at + detail::header_bytes(&file[at]);
      if ((behind == size) || (((behind + 4U) <= size) && detail::header_valid(&file[behind]) && detail::header_same(&file[at], &file[behind]))) {
        head = &file[at];
        break;
      }
    }
  }
  if (head == nullptr) {
    return false;
  }
  result.file     = file;
  result.size     = size;
  result.rate     = detail::header_rate(head);
  result.kbps     = static_cast<std::uint16_t>(detail::header_kbps(head));
  result.channels = static_cast<std::uint8_t>(detail::header_mono(head) ? 1U : 2U);
  result.frames   = 0U;
  // a first frame with the name of the encoder has no sound
  const std::size_t tag = at + 4U + detail::header_side(head) + (((head[1] & 1U) == 0U) ? 2U : 0U);
  if (((tag + 4U) <= size) && (((file[tag] == 'X') && (file[tag + 1U] == 'i') && (file[tag + 2U] == 'n') && (file[tag + 3U] == 'g')) ||
                               ((file[tag] == 'I') && (file[tag + 1U] == 'n') && (file[tag + 2U] == 'f') && (file[tag + 3U] == 'o')))) {
    at += detail::header_bytes(head);
  }
  while (((at + 4U) <= size) && detail::header_valid(&file[at]) && detail::header_same(head, &file[at]) &&
         ((at + detail::header_bytes(&file[at])) <= size)) {
    result.frames += detail::header_samples(&file[at]);
    at            += detail::header_bytes(&file[at]);
  }
  return true;
}


// plays an MP3 file that is in memory: a source that ends with the file (never with loops = 0)
class player : public source
{
private:
  decoder               decoder_;
  const std::uint8_t*   file_;
  std::size_t           size_;
  std::size_t           at_;        // the byte that comes
  std::uint32_t         loops_;     // times it still plays, 0 = for ever
  bool                  sound_;     // the file gave sound since it began
  bool                  ended_;

public:
  /**
   * \param ram Working memory of the decoder
   * \param ram_bytes Its size [bytes], mp3mote::ram_size or more
   * \param clip The file (mp3mote::parse()); it must stay valid while it plays, the info is copied
   * \param loops Times the file plays, 0 = for ever
   */
  player(void* ram, std::size_t ram_bytes, const info& clip, std::uint32_t loops = 1U)
    : decoder_(ram, ram_bytes)
    , file_(clip.file)
    , size_(clip.size)
    , at_(0U)
    , loops_(loops)
    , sound_(false)
    , ended_(!decoder_.ok() || (clip.file == nullptr) || (clip.frames == 0U))
  { }


  virtual std::size_t render(std::int16_t* stereo, std::size_t frames)
  {
    std::size_t n = 0U;
    while ((n < frames) && !ended_) {
      const std::size_t part = decoder_.read(&stereo[n * 2U], frames - n);
      n += part;
      if (part != 0U) {
        sound_ = true;
      }
      if (n == frames) {
        break;
      }
      if (at_ < size_) {
        at_ += decoder_.write(&file_[at_], size_ - at_);
        if (at_ == size_) {
          decoder_.end();
        }
      }
      else if (part == 0U) {
        // the file is played; one that gave no sound (none of its frames can be decoded) is not played again
        if (!sound_ || ((loops_ != 0U) && (--loops_ == 0U))) {
          ended_ = true;
        }
        else {
          decoder_.reset();
          at_    = 0U;
          sound_ = false;
        }
      }
    }
    return n;
  }


  // true when the file has ended
  bool ended() const
  { return ended_; }
};

} // namespace mp3mote


/**
 * Play an MP3 file that is in memory; returns when it is queued
 * \param out The output: it is opened with the sample rate of the file
 * \param ram Working memory of the decoder
 * \param ram_size Its size [bytes], mp3mote::ram_size or more
 * \param file The MP3 file
 * \param size Size of the file [bytes]
 * \param loops Times the file plays (0 = for ever: never returns)
 * \return False if the file is no MP3 file, the memory is too small, or the device failed or cannot make the rate
 */
inline bool play_mp3(output& out, void* ram, std::size_t ram_size, const std::uint8_t* file, std::size_t size, std::uint32_t loops = 1U)
{
  mp3mote::info clip;
  if ((ram_size < mp3mote::ram_size) || !mp3mote::parse(file, size, clip) || !out.open(clip.rate)) {
    return false;
  }
  mp3mote::player music(ram, ram_size, clip, loops);
  return out.play(music);
}

} // namespace sid

#endif  // _SID_EXT_MP3MOTE_H_
