#include "graphics.h"
#include <cassert>
#include <climits>
using namespace botclock;

int main() {
  assert(rgb565(255, 0, 0) == 0xf800 && rgb565(0, 255, 0) == 0x07e0);
  assert(rgb565(0, 0, 255) == 0x001f && rgb565(255, 255, 255) == 0xffff);
  Frame a(4, 4), b(4, 4);
  assert(dirtyRegions(a, b).empty());
  a.fillRect(-1, 1, 3, 2, 1);
  auto r = dirtyRegions(a, b);
  assert(r.size() == 1 && r[0].x == 0 && r[0].y == 1 && r[0].width == 2 && r[0].height == 2);
  a.fillRect(INT_MAX, INT_MAX, INT_MAX, INT_MAX, 3);
  a.pixel(-1, 0, 1);
  assert(dirtyRegions(a, b).size() == 1);
  bool rejected = false;
  try {
    Frame bad(0, 1);
  } catch (...) {
    rejected = true;
  }
  assert(rejected);
}
