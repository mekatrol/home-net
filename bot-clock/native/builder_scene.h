#pragma once
#include "builder_geometry.h"
#include "graphics.h"
#include <algorithm>
#include <cmath>
#include <ctime>

namespace botclock {
// Animated clock face in which a small builder moves seven-segment bars.
// The scheduler is provisional: it performs one bar movement at a time.
class BuilderScene {
 public:
  // A tap starts a short wave; the countdown is advanced during rendering.
  void tap() { wave_ = 1.6f; }

  // Remember the requested position until another tap replaces it.
  void goTo(float x) { tapX_ = std::clamp(x, 0.f, 159.f); hasTapX_ = true; tap(); }
  float workerX() const { return manX_; }

  // Advance the animation by dt seconds and draw it into the logical frame.
  // The supplied local time determines both the digits and the sleep pose.
  void render(Frame& f, const tm& time, float dt, bool forceSleep = false) {
    // Translate the desired time into individual segment occupancy. Keeping
    // this separate from slots_ lets the builder animate toward a new time.
    const int hour = time.tm_hour, minute = time.tm_min;
    const int digits[] = {hour / 10, hour % 10, minute / 10, minute % 10};
    bool wanted[28];
    for (int d = 0; d < 4; ++d) {
      for (int s = 0; s < 7; ++s) {
        wanted[d * 7 + s] = (builderMasks[digits[d]] >> s) & 1;
      }
    }
    // Start with a complete clock instead of animating every bar at startup.
    if (!initialised_) {
      for (int i = 0; i < 28; ++i) {
        slots_[i] = wanted[i];
      }
      initialised_ = true;
    }
    // Advance animation timers before choosing the next piece of work.
    clock_ += dt;
    wave_ = std::max(0.f, wave_ - dt);
    // Prefer reusing an unwanted bar; fetch one from the crate only when no
    // existing bar can be removed. A missing destination returns it there.
    if (state_ == Idle) {
      source_ = destination_ = -1;
      for (int i = 0; i < 28; ++i) {
        if (slots_[i] && !wanted[i]) {
          source_ = i;
          break;
        }
      }
      for (int i = 0; i < 28; ++i) {
        if (!slots_[i] && wanted[i]) {
          destination_ = i;
          break;
        }
      }
      if (source_ >= 0) {
        target_ = builderSlot(source_ / 7, source_ % 7);
        state_  = WalkToSource;
      } else if (destination_ >= 0) {
        target_ = {145, 79, 0};
        state_  = WalkToCrate;
      }
    }
    // Move at 28 logical pixels per second and snap to the destination to
    // avoid overshooting when the frame interval varies.
    auto walk = [&](float x) {
      float step = dt * 28.f, delta = x - manX_;
      if (std::fabs(delta) <= step) {
        manX_ = x;
        return true;
      }
      face_ = delta > 0 ? 1 : -1;
      manX_ += face_ * step;
      return false;
    };
    // Bar work always wins; return to the remembered position when it is done.
    bool walkingToTap = false;
    if (state_ == Idle && hasTapX_ && std::fabs(manX_ - tapX_) > .01f) {
      walkingToTap = true;
      walk(tapX_);
    }
    // Pick up the chosen bar, then re-evaluate the destination while carrying
    // it because the requested time can change during the walk.
    if (state_ == WalkToSource && walk(target_.x)) {
      slots_[source_] = false;
      carried_        = true;
      state_          = WalkWithBar;
    }
    // The crate is drawn at the right edge; stop beside it to pick up a bar.
    if (state_ == WalkToCrate && walk(129)) {
      carried_ = true;
      state_   = WalkWithBar;
    }
    if (state_ == WalkWithBar) {
      destination_ = -1;
      for (int i = 0; i < 28; ++i) {
        if (!slots_[i] && wanted[i]) {
          destination_ = i;
          break;
        }
      }
      // If the time no longer needs this bar, carry it back to the crate.
      target_ = destination_ >= 0 ? builderSlot(destination_ / 7, destination_ % 7) : BuilderBar{145, 79, 0};
      if (walk(destination_ >= 0 ? target_.x : 129)) {
        if (destination_ >= 0) {
          slots_[destination_] = true;
        }
        carried_ = false;
        state_   = Idle;
      }
    }
    // Establish the palette and repaint the whole logical scene each frame.
    // RGB565 matches the display format; the row gradient adds depth.
    const auto white = rgb565(236, 236, 242), cyan = rgb565(0, 220, 255), dark = rgb565(8, 12, 26), orange = rgb565(255, 122, 40);
    for (int y = 0; y < 128; ++y) {
      int a = y * 255 / 127;
      f.fillRect(0, y, 160, 1,
                 rgb565(static_cast<unsigned char>(6 + 16 * a / 255), static_cast<unsigned char>(10 - 4 * a / 255),
                        static_cast<unsigned char>(30 + 14 * a / 255)));
    }
    // The horizontal ground line anchors both the character and the crate.
    line(f, 0, 108, 159, 108, rgb565(60, 70, 110));
    // Draw only bars currently in place; a carried bar is drawn with the figure.
    for (int i = 0; i < 28; ++i) {
      if (slots_[i]) {
        BuilderBar b = builderSlot(i / 7, i % 7);
        bar(f, b.x, b.y + 16, b.angle, cyan);
      }
    }
    // Two fixed dots separate hours from minutes.
    circle(f, 66, 75, 1, cyan);
    circle(f, 66, 88, 1, cyan);
    // Crate occupies x=134..156 on the same ground line.
    f.fillRect(134, 95, 22, 13, rgb565(80, 53, 32));
    line(f, 134, 95, 155, 95, orange);
    line(f, 134, 107, 155, 107, orange);
    line(f, 135, 96, 135, 106, orange);
    line(f, 154, 96, 154, 106, orange);
    // The source uses 23:00 through 06:59 for the Builder's sleep period.
    // This is a provisional lying pose; sleep particles and transitions remain unfinished.
    if (state_ == Idle && !walkingToTap && (forceSleep || time.tm_hour >= 23 || time.tm_hour < 7) && wave_ <= 0) {
      // A subtle vertical movement suggests breathing without changing the
      // character’s horizontal position or advancing the bar-moving state.
      float breath = std::sin(clock_ * 1.25f) * .45f;
      BuilderPoint hip{manX_ + 3.5f, 105.2f}, neck{manX_ - 4.5f, 104.7f - breath};
      outlined(f, hip, neck, dark, white);
      outlined(f, hip, {manX_ + 7, 102}, dark, white);
      outlined(f, {manX_ + 7, 102}, {manX_ + 10.5f, 106.4f}, dark, white);
      outlined(f, neck, {manX_ - 9, 106.8f}, dark, white);
      circle(f, manX_ - 8, 104.4f, 5, dark);
      circle(f, manX_ - 8, 104.4f, 3, white);
      return;
    }
    // Animate alternating feet while moving. Two-link inverse kinematics keeps
    // the legs connected even as their target positions swing.
    float step = state_ == Idle && !walkingToTap ? 0 : std::sin(clock_ * 9.f) * 3.2f;
    BuilderPoint hip{manX_, 97}, neck{manX_ + face_, 87}, head{manX_ + face_ * 1.5f, 82};
    // Opposite phases make the feet alternate. Lift the forward foot slightly
    // so walking reads clearly even on the small logical display.
    for (int i = 0; i < 2; ++i) {
      BuilderPoint knee, foot;
      float phase = i ? -step : step;
      builderIK(hip, {manX_ + phase, 108 - std::max(0.f, phase) * .5f}, 6.5f, 6.f, float(face_), knee, foot);
      outlined(f, hip, knee, dark, white);
      outlined(f, knee, foot, dark, white);
    }
    outlined(f, hip, neck, dark, white);
    // Hands reach forward when carrying; otherwise one hand can wave after a tap.
    BuilderPoint shoulder{neck.x, neck.y + 1};
    // Both arms use two connected strokes. A raised, oscillating hand signals
    // a wave; carrying takes priority so the hands stay near the bar.
    for (int i = 0; i < 2; ++i) {
      BuilderPoint elbow, hand;
      BuilderPoint end{manX_ + face_ * (carried_ ? 5.f : (i ? 3.f : -2.f)), carried_ ? 91.f : 97.f};
      if (!carried_ && wave_ > 0 && i == 1) {
        end = {shoulder.x + 6.5f + std::sin(clock_ * 14) * 1.6f, shoulder.y - 5.5f};
      }
      builderIK(shoulder, end, 5.f, 5.f, 0, elbow, hand);
      outlined(f, shoulder, elbow, dark, white);
      outlined(f, elbow, hand, dark, white);
    }
    // Layer the carried bar and face details over the body so they remain visible.
    if (carried_) {
      bar(f, manX_ + face_ * 5, 92, 0, cyan);
    }
    // The dark outline, light face, cyan helmet and orange scarf distinguish
    // the tiny character from the bright bars and the dark background.
    circle(f, head.x, head.y, 5, dark);
    circle(f, head.x, head.y, 3, white);
    line(f, head.x - 3, head.y - 3, head.x + 3, head.y - 3, cyan);
    line(f, head.x - 4, head.y - 1, head.x + 4, head.y - 1, cyan);
    f.pixel(int(head.x + face_), int(head.y), dark);
    line(f, neck.x, neck.y, neck.x - face_ * 4, neck.y + 3, orange);
  }

 private:
  // State records the current stage of moving one bar. Source and destination
  // use -1 when absent; slots_ records what is actually visible, not desired.
  enum State { Idle, WalkToSource, WalkToCrate, WalkWithBar } state_ = Idle;

  // Animation time and position persist between frames; face_ is +1 or -1.
  bool initialised_ = false, slots_[28]{}, carried_ = false;
  // Segment indices identify the bar to collect and its current destination;
  // facing and horizontal position control the character’s pose on screen.
  int source_ = -1, destination_ = -1, face_ = 1;
  // The initial position is next to the crate. clock_ drives periodic motion
  // and wave_ is the remaining time for the tap response, both in seconds.
  float manX_ = 129, clock_ = 0, wave_ = 0;
  float tapX_ = 0;
  bool hasTapX_ = false;
  // The target stores a bar location while the character walks toward it.
  BuilderBar target_{};

  // Filled circles provide round ends for strokes and simple character details.
  static void circle(Frame& f, float x, float y, int r, uint16_t c) {
    for (int dy = -r; dy <= r; ++dy) {
      for (int dx = -r; dx <= r; ++dx) {
        if (dx * dx + dy * dy <= r * r) {
          f.pixel(int(std::round(x)) + dx, int(std::round(y)) + dy, c);
        }
      }
    }
  }

  // Sample along the longest axis so adjacent round stamps leave no gaps.
  // Radius zero gives a one-pixel line; larger radii produce thicker strokes.
  static void line(Frame& f, float ax, float ay, float bx, float by, uint16_t c, int radius = 0) {
    int steps = std::max(1, int(std::ceil(std::max(std::fabs(bx - ax), std::fabs(by - ay)))));
    for (int i = 0; i <= steps; ++i) {
      float q = float(i) / steps;
      circle(f, ax + (bx - ax) * q, ay + (by - ay) * q, radius, c);
    }
  }

  // Draw the wide dark stroke first, then the light centre for contrast.
  static void outlined(Frame& f, BuilderPoint a, BuilderPoint b, uint16_t outline, uint16_t ink) {
    line(f, a.x, a.y, b.x, b.y, outline, 2);
    line(f, a.x, a.y, b.x, b.y, ink, 0);
  }

  // Each segment is a 12-pixel centreline with rounded, two-pixel ends.
  static void bar(Frame& f, float x, float y, float angle, uint16_t color) {
    float dx = std::cos(angle) * 6, dy = std::sin(angle) * 6;
    line(f, x - dx, y - dy, x + dx, y + dy, color, 2);
  }
};
}  // namespace botclock
