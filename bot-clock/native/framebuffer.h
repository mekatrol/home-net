#pragma once
#include "graphics.h"
#include <cstddef>
#include <string>

namespace botclock {
class Framebuffer {
 public:
  explicit Framebuffer(const std::string& path);
  ~Framebuffer();
  Framebuffer(const Framebuffer&)            = delete;
  Framebuffer& operator=(const Framebuffer&) = delete;
  void present(const Frame& frame, const std::vector<Rect>& regions);

 private:
  int fd_                = -1;
  unsigned char* memory_ = nullptr;
  size_t size_ = 0, stride_ = 0;
  unsigned width_ = 0, height_ = 0;
};
}  // namespace botclock
