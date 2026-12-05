#include "framebuffer.h"
#include <linux/fb.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <unistd.h>
#include <cerrno>
#include <cstring>
#include <stdexcept>
#include <system_error>

namespace botclock {
// Open and validate the device before mapping it: all later copies assume
// RGB565 pixels, an unshifted origin, and enough storage for every row.
Framebuffer::Framebuffer(const std::string& path) {
  fd_ = open(path.c_str(), O_RDWR | O_CLOEXEC);
  if (fd_ < 0) {
    throw std::system_error(errno, std::generic_category(), "open framebuffer");
  }
  try {
    fb_fix_screeninfo f{};
    fb_var_screeninfo v{};
    if (ioctl(fd_, FBIOGET_FSCREENINFO, &f) || ioctl(fd_, FBIOGET_VSCREENINFO, &v)) {
      throw std::system_error(errno, std::generic_category(), "query framebuffer");
    }
    // A different bit layout, nonzero viewport offset, short stride or short
    // allocation would invalidate the direct row copies used by present().
    if (v.bits_per_pixel != 16 || v.red.offset != 11 || v.red.length != 5 || v.green.offset != 5 || v.green.length != 6 ||
        v.blue.offset != 0 || v.blue.length != 5 || v.xoffset || v.yoffset || !v.xres || !v.yres || f.line_length < v.xres * 2 ||
        f.smem_len < static_cast<size_t>(f.line_length) * v.yres) {
      throw std::runtime_error("unsupported framebuffer format, geometry or offset");
    }
    // Keep the kernel-reported stride and allocation size, including padding.
    width_  = v.xres;
    height_ = v.yres;
    stride_ = f.line_length;
    size_   = f.smem_len;
    // Shared mapping makes writes to this memory visible to the framebuffer
    // driver without issuing a separate write system call for each region.
    void* p = mmap(nullptr, size_, PROT_READ | PROT_WRITE, MAP_SHARED, fd_, 0);
    if (p == MAP_FAILED) {
      throw std::system_error(errno, std::generic_category(), "mmap framebuffer");
    }
    memory_ = static_cast<unsigned char*>(p);
    // Construction failed, so the destructor will not run; release the descriptor.
  } catch (...) {
    close(fd_);
    fd_ = -1;
    throw;
  }
}

// Release the mapping before closing the device that owns it.
Framebuffer::~Framebuffer() {
  if (memory_) {
    munmap(memory_, size_);
  }
  if (fd_ >= 0) {
    close(fd_);
  }
}

// Copy only changed regions, respecting the device’s potentially padded rows.
// Reject invalid inputs before a region can write outside the mapped display.
void Framebuffer::present(const Frame& frame, const std::vector<Rect>& regions) {
  if (frame.width() != static_cast<int>(width_) || frame.height() != static_cast<int>(height_)) {
    throw std::invalid_argument("framebuffer dimensions differ");
  }
  // Validate every rectangle before copying its rows; each row uses the
  // device stride, while the source image is packed without row padding.
  for (const auto& r : regions) {
    if (r.x < 0 || r.y < 0 || r.width <= 0 || r.height <= 0 || r.x > frame.width() - r.width || r.y > frame.height() - r.height) {
      throw std::invalid_argument("region out of bounds");
    }
    for (int y = r.y; y < r.y + r.height; ++y) {
      std::memcpy(memory_ + static_cast<size_t>(y) * stride_ + r.x * 2,
                  frame.pixels().data() + static_cast<size_t>(y) * width_ + r.x, static_cast<size_t>(r.width) * 2);
    }
  }
}
}  // namespace botclock
