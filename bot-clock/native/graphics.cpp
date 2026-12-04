#include "graphics.h"
#include <algorithm>
#include <limits>
#include <stdexcept>

namespace botclock {
Frame::Frame(int width, int height) : width_(width), height_(height) {
  if (width <= 0 || height <= 0 ||
      static_cast<size_t>(width) > std::numeric_limits<size_t>::max() / static_cast<size_t>(height)) {
    throw std::invalid_argument("invalid framebuffer dimensions");
  }
  pixels_.resize(static_cast<size_t>(width) * height);
}

void Frame::clear(uint16_t colour) { std::fill(pixels_.begin(), pixels_.end(), colour); }

void Frame::pixel(int x, int y, uint16_t colour) {
  if (x >= 0 && y >= 0 && x < width_ && y < height_) {
    pixels_[static_cast<size_t>(y) * width_ + x] = colour;
  }
}

void Frame::fillRect(int x, int y, int width, int height, uint16_t colour) {
  if (width <= 0 || height <= 0) {
    return;
  }
  const int64_t left = std::max<int64_t>(0, x), top = std::max<int64_t>(0, y);
  const int64_t right  = std::min<int64_t>(width_, int64_t(x) + width);
  const int64_t bottom = std::min<int64_t>(height_, int64_t(y) + height);
  for (int64_t row = top; row < bottom; ++row) {
    for (int64_t col = left; col < right; ++col) {
      pixels_[static_cast<size_t>(row) * width_ + static_cast<size_t>(col)] = colour;
    }
  }
}

std::vector<Rect> dirtyRegions(const Frame& current, const Frame& previous) {
  if (current.width() != previous.width() || current.height() != previous.height()) {
    throw std::invalid_argument("frame dimensions differ");
  }
  std::vector<Rect> result;
  for (int y = 0; y < current.height(); ++y) {
    const size_t row = static_cast<size_t>(y) * current.width();
    int left = 0, right = current.width() - 1;
    while (left <= right && current.pixels()[row + left] == previous.pixels()[row + left]) {
      ++left;
    }
    if (left > right) {
      continue;
    }
    while (current.pixels()[row + right] == previous.pixels()[row + right]) {
      --right;
    }
    if (!result.empty() && result.back().y + result.back().height == y && result.back().x == left &&
        result.back().width == right - left + 1) {
      ++result.back().height;
    } else {
      result.push_back({left, y, right - left + 1, 1});
    }
  }
  return result;
}
}  // namespace botclock
