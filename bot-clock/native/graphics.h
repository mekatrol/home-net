#pragma once
#include <cstdint>
#include <vector>

namespace botclock {
struct Rect {
  int x, y, width, height;
};

constexpr uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
  return static_cast<uint16_t>(((r & 0xf8u) << 8) | ((g & 0xfcu) << 3) | (b >> 3));
}

class Frame {
 public:
  Frame(int width, int height);

  int width() const { return width_; }

  int height() const { return height_; }

  void clear(uint16_t colour);
  void pixel(int x, int y, uint16_t colour);
  void fillRect(int x, int y, int width, int height, uint16_t colour);

  const std::vector<uint16_t>& pixels() const { return pixels_; }

 private:
  int width_, height_;
  std::vector<uint16_t> pixels_;
};

// Returns coalesced row spans enclosing all changed pixels. The first frame
// must be presented in full by the caller before comparing subsequent frames.
std::vector<Rect> dirtyRegions(const Frame& current, const Frame& previous);
}  // namespace botclock
