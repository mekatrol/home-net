#pragma once
#include "graphics.h"
#include <algorithm>
#include <cctype>
#include <cstdint>
#include <string>

namespace botclock {
// Fourteen strokes: top, upper/lower right, bottom, lower/upper left,
// middle left/right, four diagonals, and upper/lower centre verticals.
inline uint16_t messageMask(char c) {
  switch (std::toupper(static_cast<unsigned char>(c))) {
    case '0': return 0x003f; case '1': return 0x0006; case '2': return 0x00db;
    case '3': return 0x00cf; case '4': return 0x00e6; case '5': return 0x00ed;
    case '6': return 0x00fd; case '7': return 0x0007; case '8': return 0x00ff;
    case '9': return 0x00ef; case 'A': return 0x00f7; case 'B': return 0x308f;
    case 'C': return 0x0039; case 'D': return 0x300f; case 'E': return 0x00f9;
    case 'F': return 0x00f1; case 'G': return 0x00bd; case 'H': return 0x00f6;
    case 'I': return 0x3009; case 'J': return 0x001e; case 'K': return 0x0c70;
    case 'L': return 0x0038; case 'M': return 0x0336; case 'N': return 0x0936;
    case 'O': return 0x003f; case 'P': return 0x00f3; case 'Q': return 0x083f;
    case 'R': return 0x08f3; case 'S': return 0x00ed; case 'T': return 0x3001;
    case 'U': return 0x003e; case 'V': return 0x0c30; case 'W': return 0x0c36;
    case 'X': return 0x0f00; case 'Y': return 0x2300; case 'Z': return 0x0609;
    case '-': return 0x00c0; default: return 0;
  }
}

// Draw a centred, single-line message in the gap below the date. Long text
// scrolls through the viewport; punctuation uses its own compact cell.
inline void drawMessage(Frame& f, const std::string& message, float elapsed) {
  if (message.empty()) return;
  constexpr int advance = 8, width = 160;
  const int textWidth = static_cast<int>(message.size()) * advance;
  int offset = textWidth <= width ? (width - textWidth) / 2 : width - static_cast<int>(elapsed * 18) % (textWidth + width);
  const int strokes[14][4] = {{1,0,5,0},{6,1,6,5},{6,7,6,11},{1,12,5,12},
    {0,7,0,11},{0,1,0,5},{1,6,2,6},{4,6,5,6},{1,1,2,5},{5,1,4,5},
    {1,11,2,7},{5,11,4,7},{3,1,3,5},{3,7,3,11}};
  const auto colour = rgb565(255, 200, 60);
  auto line = [&](int x0, int y0, int x1, int y1) {
    int steps = std::max(std::abs(x1-x0), std::abs(y1-y0));
    for (int i = 0; i <= steps; ++i) f.pixel(x0 + (x1-x0)*i/std::max(1,steps), y0 + (y1-y0)*i/std::max(1,steps), colour);
  };
  for (size_t i = 0; i < message.size(); ++i) {
    int x = offset + static_cast<int>(i) * advance, y = 37;
    if (x < -7 || x >= width) continue;
    char c = message[i];
    if (c == '\'') { line(x+3,y,x+3,y+2); continue; }
    if (c == ',') { line(x+3,y+10,x+2,y+12); continue; }
    uint16_t mask = messageMask(c);
    for (int s = 0; s < 14; ++s) if (mask & (1u << s))
      line(x+strokes[s][0], y+strokes[s][1], x+strokes[s][2], y+strokes[s][3]);
  }
}
} // namespace botclock
