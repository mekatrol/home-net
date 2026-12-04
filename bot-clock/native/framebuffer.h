#pragma once
#include "graphics.h"
#include <cstddef>
#include <string>

namespace botclock {
// Owns a Linux framebuffer mapping and copies selected portions of a Frame
// to the display. The object cannot be copied because it owns OS resources.
class Framebuffer {
 public:
  explicit Framebuffer(const std::string& path);
  ~Framebuffer();
  Framebuffer(const Framebuffer&)            = delete;
  Framebuffer& operator=(const Framebuffer&) = delete;
  // Regions must be inside a frame matching the physical display dimensions.
  void present(const Frame& frame, const std::vector<Rect>& regions);

 private:
  // The device stride can exceed width * 2 because rows may contain padding.
  int fd_                = -1;
  unsigned char* memory_ = nullptr;
  size_t size_ = 0, stride_ = 0;
  unsigned width_ = 0, height_ = 0;
};
}  // namespace botclock
