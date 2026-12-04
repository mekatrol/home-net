#pragma once
#include <cstdint>
#include <vector>

namespace botclock {
// Integer pixel rectangle with an inclusive origin and exclusive right/bottom.
struct Rect {
  int x, y, width, height;
};

// Pack eight-bit colour channels into the display’s 16-bit RGB format:
// five red bits, six green bits and five blue bits, from high to low.
constexpr uint16_t rgb565(uint8_t r, uint8_t g, uint8_t b) {
  return static_cast<uint16_t>(((r & 0xf8u) << 8) | ((g & 0xfcu) << 3) | (b >> 3));
}

// An in-memory, row-major RGB565 image. Drawing clips to its boundaries so
// callers can place shapes partly outside the visible canvas.
class Frame {
 public:
  // Dimensions are positive logical pixel counts; storage belongs to the frame.
  Frame(int width, int height);

  // Expose dimensions so callers can check compatibility before transferring.
  int width() const { return width_; }

  int height() const { return height_; }

  // Clear the whole image, set one pixel, or fill a clipped rectangle.
  void clear(uint16_t colour);
  void pixel(int x, int y, uint16_t colour);
  void fillRect(int x, int y, int width, int height, uint16_t colour);

  // Expose read-only pixels for comparison, scaling and display transfer.
  const std::vector<uint16_t>& pixels() const { return pixels_; }

 private:
  int width_, height_;
  std::vector<uint16_t> pixels_;
};

// Returns coalesced row spans enclosing all changed pixels. The first frame
// must be presented in full by the caller before comparing subsequent frames.
std::vector<Rect> dirtyRegions(const Frame& current, const Frame& previous);
}  // namespace botclock
