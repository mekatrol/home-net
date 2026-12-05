#include "graphics.h"
#include "message.h"
#include <cassert>
#include <climits>
using namespace botclock;

// Check colour packing, clipped drawing, dirty-region coalescing and invalid
// dimensions using tiny in-memory frames rather than a physical display.
int main() {
  assert(rgb565(255, 0, 0) == 0xf800 && rgb565(0, 255, 0) == 0x07e0);
  assert(rgb565(0, 0, 255) == 0x001f && rgb565(255, 255, 255) == 0xffff);
  assert(messageMask('H') && messageMask('y') == messageMask('Y'));
  Frame messageFrame(160, 128), blankFrame(160, 128);
  drawMessage(messageFrame, "Happy B'Day, 2026-1", 0);
  assert(!dirtyRegions(messageFrame, blankFrame).empty());
  Frame a(4, 4), b(4, 4);
  assert(dirtyRegions(a, b).empty());
  // A rectangle crossing the left edge produces one two-row dirty region.
  a.fillRect(-1, 1, 3, 2, 1);
  auto r = dirtyRegions(a, b);
  assert(r.size() == 1 && r[0].x == 0 && r[0].y == 1 && r[0].width == 2 && r[0].height == 2);
  // Extreme and off-screen coordinates must not add changes or overflow.
  a.fillRect(INT_MAX, INT_MAX, INT_MAX, INT_MAX, 3);
  a.pixel(-1, 0, 1);
  assert(dirtyRegions(a, b).size() == 1);
  // Empty frame dimensions cannot describe a usable image.
  bool rejected = false;
  try {
    Frame bad(0, 1);
  } catch (...) {
    rejected = true;
  }
  assert(rejected);
}

