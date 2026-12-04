// BotClock framebuffer application.
#include "framebuffer.h"
#include "graphics.h"
#include "gesture.h"
#include "builder_scene.h"
#include "runtime_mode.h"
#include <linux/input.h>
#include <fcntl.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <algorithm>
#include <chrono>
#include <cmath>
#include <csignal>
#include <cstdlib>
#include <ctime>
#include <iostream>
#include <thread>
#include <cctype>
#include <fstream>
#include <iterator>

using namespace botclock;
static volatile std::sig_atomic_t running = 1;

static void stop(int) { running = 0; }

static int openTouch() {
  for (int i = 0; i < 64; ++i) {
    const auto path = std::string("/dev/input/event") + std::to_string(i);
    int fd          = open(path.c_str(), O_RDONLY | O_NONBLOCK | O_CLOEXEC);
    if (fd < 0) {
      continue;
    }
    char name[256]{};
    if (ioctl(fd, EVIOCGNAME(sizeof name), name) >= 0) {
      std::string label(name);
      std::transform(label.begin(), label.end(), label.begin(), [](unsigned char c) { return std::tolower(c); });
      if (label.find("stmpe") != std::string::npos &&
          (label.find("touch") != std::string::npos || label.find("-ts") != std::string::npos)) {
        std::cerr << "Touch: " << path << " (" << name << ")\n";
        return fd;
      }
    }
    close(fd);
  }
  std::cerr << "STMPE touchscreen unavailable; clock continues without touch.\n";
  return -1;
}

static uint64_t monotonicMs() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

static uint16_t mix(uint16_t foreground, uint16_t background, int alpha) {
  auto blend = [alpha](int a, int b) { return (a * alpha + b * (255 - alpha) + 127) / 255; };
  return static_cast<uint16_t>((blend((foreground >> 11) & 31, (background >> 11) & 31) << 11) |
                               (blend((foreground >> 5) & 63, (background >> 5) & 63) << 5) |
                               blend(foreground & 31, background & 31));
}

static uint16_t background(int y) { return mix(rgb565(22, 6, 44), rgb565(6, 10, 30), std::max(0, std::min(255, y * 255 / 127))); }

static void roundRect(Frame& f, int x, int y, int w, int h, int radius, uint16_t c) {
  if (w <= 0 || h <= 0) {
    return;
  }
  radius = std::min(radius, std::min(w, h) / 2);
  for (int py = 0; py < h; ++py) {
    for (int px = 0; px < w; ++px) {
      int dx = std::max({radius - px - 1, 0, px - (w - radius)});
      int dy = std::max({radius - py - 1, 0, py - (h - radius)});
      if (dx * dx + dy * dy <= radius * radius) {
        f.pixel(x + px, y + py, c);
      }
    }
  }
}

static void circle(Frame& f, int x, int y, int r, uint16_t c) {
  for (int py = -r; py <= r; ++py) {
    for (int px = -r; px <= r; ++px) {
      if (px * px + py * py <= r * r) {
        f.pixel(x + px, y + py, c);
      }
    }
  }
}

int main(int argc, char** argv) {
  const char* device   = "/dev/fb1";
  std::string modePath = std::string(std::getenv("HOME") ? std::getenv("HOME") : ".") + "/.config/botclock/mode.conf";
  for (int i = 1; i < argc; ++i) {
    std::string arg = argv[i];
    if (arg == "--framebuffer" && i + 1 < argc) {
      device = argv[++i];
    } else if (arg == "--mode-file" && i + 1 < argc) {
      modePath = argv[++i];
    } else {
      std::cerr << "Usage: botclock [--framebuffer /dev/fbN] [--mode-file path]\n";
      return 2;
    }
  }
  if (!std::getenv("TZ")) {
    setenv("TZ", "Australia/Sydney", 0);
  }
  tzset();
  std::signal(SIGINT, stop);
  std::signal(SIGTERM, stop);
  try {
    Framebuffer display(device);
    Frame logical(160, 128), output(320, 240), previous(320, 240);
    BuilderScene builder;
    RuntimeMode mode;
    std::string lastModeText;
    bool haveModeText  = false;
    auto nextModeCheck = std::chrono::steady_clock::now();
    int touch          = openTouch();
    bool h24           = true;
    Gesture gesture([&](Gesture::Event event) {
      if (event == Gesture::Event::DoubleTap) {
        h24 = !h24;
      }
      if (event == Gesture::Event::Tap) {
        builder.tap();
      }
    });
    bool first = true;
    float levels[4][7]{};
    constexpr int xs[]            = {16, 46, 88, 118};
    constexpr unsigned char map[] = {0x3f, 0x06, 0x5b, 0x4f, 0x66, 0x6d, 0x7d, 0x07, 0x7f, 0x6f};
    constexpr int segments[7][4]  = {{6, 0, 14, 6},  {20, 6, 6, 16}, {20, 28, 6, 16}, {6, 44, 14, 6},
                                     {0, 28, 6, 16}, {0, 6, 6, 16},  {6, 22, 14, 6}};
    const uint16_t primary = rgb565(0, 220, 255), accent = rgb565(200, 120, 255);
    auto last = std::chrono::steady_clock::now();
    while (running) {
      if (touch >= 0) {
        input_event e{};
        while (read(touch, &e, sizeof e) == sizeof e) {
          if (e.type == EV_KEY && e.code == BTN_TOUCH && (e.value == 0 || e.value == 1)) {
            gesture.edge(e.value == 1, monotonicMs());
          }
        }
      }
      gesture.update(monotonicMs());
      auto start = std::chrono::steady_clock::now();
      if (start >= nextModeCheck) {
        nextModeCheck = start + std::chrono::milliseconds(500);
        std::ifstream config(modePath);
        std::string content;
        if (config) {
          char c;
          while (content.size() <= 1024 && config.get(c)) {
            content += c;
          }
        }
        if (!haveModeText || content != lastModeText) {
          haveModeText = true;
          lastModeText = content;
          mode         = parseRuntimeMode(content);
          if (mode.kind == RuntimeMode::Wave) {
            builder.tap();
          }
          std::cerr << "Runtime mode: "
                    << (mode.kind == RuntimeMode::Sleep  ? "sleep"
                        : mode.kind == RuntimeMode::Time ? "time"
                        : mode.kind == RuntimeMode::Wave ? "wave"
                                                         : "default")
                    << '\n';
        }
      }
      float dt   = std::min(0.1f, std::chrono::duration<float>(start - last).count());
      last       = start;
      auto wall  = std::chrono::system_clock::now();
      auto epoch = std::chrono::system_clock::to_time_t(wall);
      tm t{};
      localtime_r(&epoch, &t);
      if (mode.kind == RuntimeMode::Time) {
        t.tm_hour = mode.hour;
        t.tm_min  = mode.minute;
      }
      // Use integer microseconds to retain subsecond precision after long uptimes.
      auto us        = std::chrono::duration_cast<std::chrono::microseconds>(wall.time_since_epoch()).count();
      float fraction = static_cast<float>((us % 1000000 + 1000000) % 1000000) / 1000000.f;
      for (int y = 0; y < 128; ++y) {
        logical.fillRect(0, y, 160, 1, background(y));
      }
      int hour     = h24 ? t.tm_hour : (t.tm_hour % 12 ? t.tm_hour % 12 : 12);
      int digits[] = {hour / 10, hour % 10, t.tm_min / 10, t.tm_min % 10};
      for (int d = 0; d < 4; ++d) {
        for (int s = 0; s < 7; ++s) {
          levels[d][s] +=
              ((((!h24 && d == 0 && digits[d] == 0 ? 0 : map[digits[d]]) >> s) & 1) - levels[d][s]) * std::min(1.f, dt * 9.f);
        }
      }
      // The clock content is drawn below a 16-pixel status-bar viewport.
      for (int d = 0; d < 4; ++d) {
        for (int s = 0; s < 7; ++s) {
          auto r      = segments[s];
          float level = levels[d][s];
          if (level >= .05f) {
            roundRect(logical, xs[d] + r[0] - 2, 22 + r[1] - 2, r[2] + 4, r[3] + 4, 5,
                      mix(primary, background(22 + r[1]), int(level * 60)));
          }
        }
      }
      const uint16_t ghost = mix(primary, background(46), 22);
      for (int d = 0; d < 4; ++d) {
        for (int s = 0; s < 7; ++s) {
          auto r = segments[s];
          roundRect(logical, xs[d] + r[0], 22 + r[1], r[2], r[3], 3, mix(primary, ghost, int(levels[d][s] * 255)));
        }
      }
      int ca = int(90 + 165 * (.5f + .5f * std::cos(fraction * 6.2832f)));
      circle(logical, 80, 37, 3, mix(primary, background(46), ca));
      circle(logical, 80, 55, 3, mix(primary, background(46), ca));
      roundRect(logical, 16, 79, 128, 3, 1, mix(primary, background(80), 40));
      float progress = (t.tm_sec + fraction) / 60.f;
      int fw         = int(128 * progress);
      if (fw > 2) {
        roundRect(logical, 16, 79, fw, 3, 1, mix(accent, primary, int(progress * 255)));
      }
      circle(logical, 16 + fw, 80, 4, mix(accent, background(80), 70));
      circle(logical, 16 + fw, 80, 2, 0xffff);
      builder.render(logical, t, dt, mode.kind == RuntimeMode::Sleep);
      // Fit 160x128 uniformly to 300x240; black bars preserve aspect ratio.
      output.clear(0);
      for (int y = 0; y < 240; ++y) {
        for (int x = 0; x < 300; ++x) {
          output.pixel(x + 10, y, logical.pixels()[static_cast<size_t>(y * 128 / 240) * 160 + x * 160 / 300]);
        }
      }
      auto regions = first ? std::vector<Rect>{{0, 0, 320, 240}} : dirtyRegions(output, previous);
      display.present(output, regions);
      previous = output;
      first    = false;
      std::this_thread::sleep_until(start + std::chrono::milliseconds(33));
    }
    if (touch >= 0) {
      close(touch);
    }
  } catch (const std::exception& e) {
    std::cerr << "botclock: " << e.what() << '\n';
    return 1;
  }
}
