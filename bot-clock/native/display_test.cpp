#include "graphics.h"
#include <linux/fb.h>
#include <sys/ioctl.h>
#include <sys/mman.h>
#include <fcntl.h>
#include <unistd.h>
#include <cerrno>
#include <cstring>
#include <iostream>

// Hardware diagnostic: fill a verified framebuffer with primary colours so
// wiring, channel order and the visible display area can be checked by eye.
int main(int argc, char** argv) {
  if (argc != 2) {
    std::cerr << "Usage: botclock-display-test /dev/fbN\nSpecify the verified TFT device.\n";
    return 2;
  }
  int fd = open(argv[1], O_RDWR | O_CLOEXEC);
  if (fd < 0) {
    std::cerr << "open: " << std::strerror(errno) << '\n';
    return 1;
  }
  // Verify geometry, RGB565 channel layout and storage before writing any
  // pixels; writing an incompatible framebuffer could corrupt the display.
  fb_fix_screeninfo fixed{};
  fb_var_screeninfo var{};
  if (ioctl(fd, FBIOGET_FSCREENINFO, &fixed) || ioctl(fd, FBIOGET_VSCREENINFO, &var)) {
    std::cerr << "framebuffer query: " << std::strerror(errno) << '\n';
    close(fd);
    return 1;
  }
  if (var.bits_per_pixel != 16 || var.red.offset != 11 || var.red.length != 5 || var.green.offset != 5 || var.green.length != 6 ||
      var.blue.offset != 0 || var.blue.length != 5 || var.xres != 320 || var.yres != 240 || var.xoffset != 0 ||
      var.yoffset != 0 || fixed.line_length < var.xres * 2 ||
      fixed.smem_len < static_cast<unsigned long>(fixed.line_length) * var.yres) {
    std::cerr << "Unsupported framebuffer geometry, offset, stride or pixel format; no pixels written.\n";
    close(fd);
    return 1;
  }
  // Map the device once and preserve its reported row stride when filling it.
  void* mapping = mmap(nullptr, fixed.smem_len, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
  if (mapping == MAP_FAILED) {
    std::cerr << "mmap: " << std::strerror(errno) << '\n';
    close(fd);
    return 1;
  }
  // RGB565 red, green, blue, white and black are shown for two seconds each.
  const uint16_t colours[] = {0xf800, 0x07e0, 0x001f, 0xffff, 0x0000};
  const char* names[]      = {"red", "green", "blue", "white", "black"};
  // Hold each full-screen colour long enough for a person to inspect it.
  // Advancing by line_length accounts for padding at the end of a hardware row.
  for (int i = 0; i < 5; ++i) {
    std::cout << names[i] << std::endl;
    for (unsigned y = 0; y < var.yres; ++y) {
      auto* row = reinterpret_cast<uint16_t*>(static_cast<unsigned char*>(mapping) + y * fixed.line_length);
      for (unsigned x = 0; x < var.xres; ++x) {
        row[x] = colours[i];
      }
    }
    sleep(2);
  }
  // Unmap before closing so both operating-system resources are released.
  munmap(mapping, fixed.smem_len);
  close(fd);
}
