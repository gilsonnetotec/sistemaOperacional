#pragma once

#include <stdint.h>

namespace StationMonster {

constexpr int size = 16;
using Frame = char[size][size + 1];

constexpr Frame idle[] = {
  {
    "  b          b  ",
    "  bb        bb  ",
    "   bbggggggbb   ",
    "    gGGGGGGg    ",
    "   gGaGggGaGg   ",
    "   gGGGGGGGGg   ",
    "    gGbbbbGg    ",
    "  gggGbrrbGggg  ",
    " gGg gGGGGg gGg ",
    " gG  ggGGgg  Gg ",
    " zb  gGGGGg  bz ",
    "     gGggGg     ",
    "    ggG  Ggg    ",
    "    gGg  gGg    ",
    "   ggGg  gGgg   ",
    "   bbb    bbb   ",
  }, {
    "   b        b   ",
    "   bb      bb   ",
    "   bbggggggbb   ",
    "    gGGGGGGg    ",
    "   gGaGggGaGg   ",
    "   gGGGGGGGGg   ",
    "    gGbbbbGg    ",
    " g ggGbrrbGgg g ",
    " gGg gGGGGg gGg ",
    "  gGgggGGgggGg  ",
    "   bzgGGGGgzb   ",
    "     gGggGg     ",
    "     gg  gg     ",
    "    gGg  gGg    ",
    "    gGg  gGg    ",
    "    bbb  bbb    ",
  },
};

constexpr Frame attack = {
  "  b          b  ",
  "  bb        bb  ",
  "zz bbggggggbb zz",
  "gGb gGGGGGGg bGg",
  "gGGgGaGggGaGgGGg",
  " gggGGrrrrGGggg ",
  "    gGrbbrGg    ",
  "    gGrrrrGg    ",
  "    gGrbbrGg    ",
  "    ggGGGGgg    ",
  "     gGGGGg     ",
  "     gGggGg     ",
  "    ggG  Ggg    ",
  "    gGg  gGg    ",
  "   ggGg  gGgg   ",
  "   bbb    bbb   ",
};

inline uint32_t color(char ink, bool striking, bool falling) {
  switch (ink) {
    case 'g': return falling ? 0x423027 : striking ? 0x734124 : 0x305635;
    case 'G': return falling ? 0x746246 : striking ? 0xca743b : 0x75a954;
    case 'a': return falling ? 0x917044 : 0xffe175;
    case 'b': return 0x281c26;
    case 'r': return falling ? 0x753a35 : 0xdb504d;
    case 'z': return falling ? 0x674f3e : 0xd4b088;
    default: return 0;
  }
}

} // namespace StationMonster
