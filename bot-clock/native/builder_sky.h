#pragma once
#include "graphics.h"
#include "builder_geometry.h"
#include <cmath>
#include <ctime>

namespace botclock {
// Ambient life overlays the clock and date, and never changes their state.
class BuilderSky {
 public:
  // Overrides affect the sky alone; the displayed clock and date remain live.
  // 0 follows the clock, 1 forces day, 2 forces night, and 3 starts
  // a daytime bird demonstration. Mode changes never alter clock digits.
  void setTestMode(int mode) {
    testMode_ = mode;
    if (mode == 3) {
      // Reset both birds and put their timers at their launch thresholds so
      // the demonstration starts on the next frame instead of making a user wait.
      for (int i = 0; i < 2; ++i) {
        birds_[i]       = {};
        birds_[i].timer = 5.f + i * 12.f;
      }
    }
  }

  // Advance and paint the sky into the logical frame. slots describes the
  // actual visible time bars, not the bars the worker is still building.
  // Worker position and activity let birds avoid approaching construction.
  void draw(Frame& f, const tm& time, float dt, const bool* slots, float workerX, bool working, bool sleeping) {
    // Ignore negative elapsed intervals so animations never run backwards.
    elapsed_ += dt > 0 ? dt : 0;
    const bool night  = testMode_ == 2 || (testMode_ == 0 && (sleeping || time.tm_hour >= 23 || time.tm_hour < 7));
    const float hours = testMode_ == 2 ? 2.f : testMode_ ? 12.f : time.tm_hour + time.tm_min / 60.f;
    // Until location services exist, use the Builder's sleep hours as a local
    // day/night approximation rather than claiming astronomical accuracy.
    float phase = night ? ((hours >= 23.f || hours < 7.f) ? std::fmod(hours + 1.f, 24.f) / 8.f : .5f) : (hours - 7.f) / 16.f;
    // Move the sun or moon across a shallow arc in the upper sky, over
    // the date and between the screen edges.
    // A forced sleep outside nighttime uses the middle of the moon arc.
    float x = 10.f + 140.f * phase;
    float y = 27.f - 18.f * std::sin(phase * 3.14159265f);
    if (night) {
      // Fixed positions avoid distracting random jumps; staggered brightness
      // changes make the stars twinkle without needing per-star storage. The
      // sky extends across the date.
      static constexpr int stars[][2] = {
          {7, 8}, {20, 35}, {29, 18}, {38, 53}, {47, 5}, {55, 42},
          {64, 25}, {72, 55}, {81, 4}, {89, 38}, {98, 19}, {106, 50},
          {115, 7}, {123, 32}, {132, 56}, {140, 16}, {150, 43}, {157, 27}};
      for (int i = 0; i < 18; ++i) {
        f.pixel(stars[i][0], stars[i][1], (int(elapsed_ * 2 + i) % 5 == 0) ? rgb565(150, 160, 185) : rgb565(75, 85, 120));
      }
      // A full disk remains visible against the sky and any date strokes.
      disk(f, x, y, 3, rgb565(210, 215, 225));
    } else {
      disk(f, x, y, 3, rgb565(255, 200, 100));
      // One slowly drifting cloud crosses the upper sky over the date, as
      // in the original clear-weather scene.
      // Wrap only after the cloud has passed the edge, allowing it to enter
      // and leave smoothly rather than jumping across the visible area.
      float cx         = std::fmod(elapsed_ * 1.5f + 25.f, 190.f) - 15.f;
      const auto cloud = rgb565(90, 100, 130);
      disk(f, cx, 16, 3, cloud);
      disk(f, cx + 4, 14, 4, cloud);
      disk(f, cx + 9, 16, 3, cloud);
    }
    for (int i = 0; i < 2; ++i) {
      updateBird(f, birds_[i], i, dt, slots, workerX, working, night);
    }
  }

 private:
  // Each bird moves independently through away, flying in, perched, and
  // fleeing states (0, 1, 2, 3). Its digit identifies the selected top bar;
  // direction selects the side of the screen it will flee towards.
  struct Bird {
    float x = 0, y = 0, timer = 0;
    int state = 0, digit = 0, direction = 1;
  } birds_[2];

  // Elapsed animation time drives cloud motion, twinkling and wing movement;
  // the separate mode override is reset whenever the mode file changes.
  float elapsed_ = 0;
  int testMode_  = 0;

  // Rasterise a small filled circle with clipped Frame pixels. This keeps
  // the tiny celestial bodies, cloud and birds independent of display hardware.
  static void disk(Frame& f, float x, float y, int r, uint16_t c) {
    for (int dy = -r; dy <= r; ++dy) {
      for (int dx = -r; dx <= r; ++dx) {
        if (dx * dx + dy * dy <= r * r) {
          f.pixel(int(x) + dx, int(y) + dy, c);
        }
      }
    }
  }

  // Advance and draw one bird. Birds are decorative:
  // they inspect the worker and bars but never change the builder scheduler.
  void updateBird(Frame& f, Bird& b, int index, float dt, const bool* slots, float workerX, bool working, bool night) {
    dt = dt > 0 ? dt : 0;
    b.timer += dt;
    // Launch only in daytime and select a top bar that actually exists. The
    // birds search from different digits to spread them across the clock. If
    // no perch exists, retry later without disturbing the worker.
    if (b.state == 0 && !night && b.timer >= 5.f + index * 12.f) {
      for (int n = 0; n < 4; ++n) {
        int d = (index * 2 + n) % 4;
        if (slots[d * 7]) {
          b.digit = d;
          b.state = 1;
          b.x     = index ? 166.f : -6.f;
          // Enter high in the sky, then descend towards the selected bar.
          b.y     = index ? 10.f : 6.f;
          b.timer = 0;
          break;
        }
      }
    }
    // The scene offsets time bars down by 16 pixels. Place the bird just
    // above that bar so it appears to perch on the bar.
    float targetX           = builderSlot(b.digit, 0).x;
    constexpr float targetY = builderTop + 16.f - 4.f;
    // Abandon a removed perch, leave for night, or flee nearby construction.
    // Choosing the nearest edge makes the departure quick and predictable.
    if ((b.state == 1 || b.state == 2) && (night || !slots[b.digit * 7] || (working && std::fabs(workerX - targetX) < 16))) {
      b.state     = 3;
      b.direction = b.x < 80 ? -1 : 1;
    }
    // Fly towards the chosen perch at a fixed speed, snapping on arrival to
    // avoid overshooting when the frame interval is large.
    if (b.state == 1) {
      float dx = targetX - b.x, dy = targetY - b.y, distance = std::sqrt(dx * dx + dy * dy);
      float step = 35.f * dt;
      if (distance <= step || distance < .1f) {
        b.x     = targetX;
        b.y     = targetY;
        b.state = 2;
        b.timer = 0;
      } else {
        b.x += dx / distance * step;
        b.y += dy / distance * step;
      }
      // Leave after a short visit even if undisturbed, then wait before the
      // next arrival so the birds do not occupy the clock continuously.
    } else if (b.state == 2 && b.timer > 12.f + index * 3.f) {
      b.state     = 3;
      b.direction = b.x < 80 ? -1 : 1;
    } else if (b.state == 3) {
      b.x += b.direction * 65.f * dt;
      b.y -= 15.f * dt;
      if (b.x < -8 || b.x > 168 || b.y < -8) {
        b.state = 0;
        b.timer = -10.f;
      }
    }
    // Perched birds hold their wings close; flying birds alternate wing
    // positions to suggest flapping on the small logical display.
    if (b.state) {
      auto c = rgb565(225, 230, 240);
      disk(f, b.x, b.y, 2, c);
      int wing = b.state == 2 ? -1 : (std::sin(elapsed_ * 18.f + index) > 0 ? -3 : 2);
      f.pixel(int(b.x) - 2, int(b.y) + wing, c);
      f.pixel(int(b.x) + 2, int(b.y) + wing, c);
    }
  }
};
}  // namespace botclock
