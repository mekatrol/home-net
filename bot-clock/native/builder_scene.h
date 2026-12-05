#pragma once
#include "builder_geometry.h"
#include "builder_sky.h"
#include "graphics.h"
#include "message.h"
#include <initializer_list>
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
  void goTo(float x) {
    tapX_    = std::clamp(x, 0.f, 159.f);
    hasTapX_ = true;
    tap();
  }

  float workerX() const { return manX_; }

  // Forward test overrides only to the sky; clock and date work stay live.
  void setSkyTestMode(int mode) { sky_.setTestMode(mode); }

  // True after the requested date is in place and date equipment is stored.
  bool dateWorkComplete() const { return dateWorkComplete_; }

  // Advance the animation by dt seconds and draw it into the logical frame.
  // The supplied local time determines both the digits and the sleep pose.
  void render(Frame& f, const tm& time, float dt, bool forceSleep = false, const std::string& message = {}) {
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
    // Date characters use small individually movable strokes. The day occupies
    // two cells, with the tens cell blank for single-digit days.
    static const char* months[] = {"JAN", "FEB", "MAR", "APR", "MAY", "JUN", "JUL", "AUG", "SEP", "OCT", "NOV", "DEC"};
    const int day               = std::clamp(time.tm_mday, 1, 31);
    const char* month           = months[std::clamp(time.tm_mon, 0, 11)];
    const char chars[]          = {day >= 10 ? char('0' + day / 10) : ' ', char('0' + day % 10), month[0], month[1], month[2]};
    bool dateWanted[70]{};
    for (int c = 0; c < 5; ++c) {
      unsigned mask = dateMask(chars[c]);
      for (int segment = 0; segment < 14; ++segment) {
        dateWanted[c * 14 + segment] = (mask >> segment) & 1;
      }
    }
    // Start with a complete clock instead of animating every bar at startup.
    if (!initialised_) {
      for (int i = 0; i < 28; ++i) {
        slots_[i] = wanted[i];
      }
      for (int i = 0; i < 70; ++i) {
        dateSlots_[i] = dateWanted[i];
      }
      initialised_ = true;
    }
    // Advance animation timers before choosing the next piece of work.
    clock_ += dt;
    wave_ = std::max(0.f, wave_ - dt);
    // Prefer reusing an unwanted bar; fetch one from the crate only when no
    // existing bar can be removed. A missing destination returns it there.
    bool timePending = false;
    for (int i = 0; i < 28; ++i) {
      timePending |= slots_[i] != wanted[i];
    }
    // Put down date equipment and descend before switching to time work.
    // A deployed ladder can stay wherever it is until date work resumes.
    if (timePending && state_ >= DateSelect) {
      if (state_ == DateClimb || state_ == DateTransfer) {
        state_ = DateDescend;
      }
      if (state_ != DateDescend) {
        if (ladderCarried_) {
          ladderCarried_   = false;
          ladderDeployed_  = true;
          ladderX_         = manX_;
          ladderCharacter_ = -1;
        }
        state_ = carried_ ? DateReturnCrate : Idle;
      }
    }
    if (state_ == Idle && !timePending) {
      // A time change may have interrupted the final trip to put the ladder
      // away after all date strokes were already completed.
      if (ladderDeployed_) {
        state_ = DateSelect;
      }
      for (int i = 0; i < 70; ++i) {
        if (dateSlots_[i] != dateWanted[i]) {
          state_ = DateSelect;
          break;
        }
      }
    }
    // Finish one character before moving the ladder to another character.
    if (state_ == DateSelect) {
      dateIndex_ = -1;
      if (ladderDeployed_ && ladderCharacter_ >= 0) {
        const int start = ladderCharacter_ * 14;
        // Reuse a removed stroke within this character before visiting the crate.
        for (int i = start; i < start + 14; ++i) {
          if (carried_ && !dateSlots_[i] && dateWanted[i]) {
            dateIndex_ = i;
            break;
          }
        }
        if (!carried_) {
          for (int i = start; i < start + 14; ++i) {
            if (dateSlots_[i] && !dateWanted[i]) {
              dateIndex_ = i;
              break;
            }
          }
          if (dateIndex_ < 0) {
            for (int i = start; i < start + 14; ++i) {
              if (dateSlots_[i] != dateWanted[i]) {
                dateIndex_ = i;
                break;
              }
            }
          }
        }
      }
      if (dateIndex_ < 0 && !carried_) {
        for (int i = 0; i < 70; ++i) {
          if (dateSlots_[i] != dateWanted[i]) {
            const int start = (i / 14) * 14;
            dateIndex_      = i;
            for (int j = start; j < start + 14; ++j) {
              if (dateSlots_[j] && !dateWanted[j]) {
                dateIndex_ = j;
                break;
              }
            }
            break;
          }
        }
      }
      if (dateIndex_ < 0) {
        state_ = carried_ ? DateReturnCrate : (ladderDeployed_ ? DateCollectForStorage : Idle);
      } else {
        dateAdding_ = dateWanted[dateIndex_];
        if (dateAdding_ && !carried_) {
          state_ = DateToCrate;
        } else if (ladderDeployed_ && ladderCharacter_ == dateIndex_ / 14) {
          state_ = DateToPosition;
        } else {
          state_ = DateToLadder;
        }
      }
    }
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
    // The ladder stays at the current character while the worker makes trips
    // to the shared crate. It moves only when a different character needs work.
    if (state_ == DateToCrate && walk(129)) {
      carried_ = true;
      state_   = ladderDeployed_ && ladderCharacter_ == dateIndex_ / 14 ? DateToPosition : DateToLadder;
    }
    if (state_ == DateToLadder && walk(ladderDeployed_ ? ladderX_ : 6.f)) {
      ladderDeployed_ = false;
      ladderCarried_  = true;
      state_          = DateToPosition;
    }
    if (state_ == DateToPosition && walk(ladderCarried_ ? dateBar((dateIndex_ / 14) * 14).x : ladderX_)) {
      if (ladderCarried_) {
        ladderCarried_   = false;
        ladderDeployed_  = true;
        ladderX_         = manX_;
        ladderCharacter_ = dateIndex_ / 14;
      }
      state_ = DateClimb;
    }
    // At the top, collect any remaining unwanted stroke before descending.
    auto selectRemovalAtTop = [&]() {
      const int start = ladderCharacter_ * 14;
      for (int i = start; i < start + 14; ++i) {
        if (dateSlots_[i] && !dateWanted[i]) {
          dateIndex_ = i;
          dateAdding_ = false;
          state_ = DateClimb;
          return;
        }
      }
    };
    if (state_ == DateClimb) {
      climb_ = std::min(1.f, climb_ + dt * .45f);
      if (climb_ >= 1) {
        // Recheck the requested date in case the system clock changed en route.
        if (dateAdding_ && dateWanted[dateIndex_] && !dateSlots_[dateIndex_]) {
          dateSlots_[dateIndex_] = true;
          carried_               = false;
        } else if (!dateAdding_ && !dateWanted[dateIndex_] && dateSlots_[dateIndex_]) {
          dateSlots_[dateIndex_] = false;
          carried_               = true;
          transferSource_        = dateIndex_;
        }
        state_ = DateDescend;
        if (carried_) {
          const int start = ladderCharacter_ * 14;
          for (int i = start; i < start + 14; ++i) {
            if (!dateSlots_[i] && dateWanted[i]) {
              dateIndex_ = i;
              transferTime_ = 1.5f;
              state_ = DateTransfer;
              break;
            }
          }
        } else {
          selectRemovalAtTop();
        }
      }
    }
    // Move the stroke while still at the top of the same character's ladder.
    if (state_ == DateTransfer) {
      transferTime_ -= dt;
      if (transferTime_ <= 0) {
        if (!dateSlots_[dateIndex_] && dateWanted[dateIndex_]) {
          dateSlots_[dateIndex_] = true;
          carried_ = false;
        }
        state_ = DateDescend;
        if (!carried_) selectRemovalAtTop();
      }
    }
    if (state_ == DateDescend) {
      climb_ = std::max(0.f, climb_ - dt * .45f);
      if (climb_ <= 0) {
        state_ = timePending && carried_ ? DateReturnCrate : DateSelect;
      }
    }
    if (state_ == DateReturnCrate && walk(129)) {
      carried_ = false;
      state_   = DateSelect;
    }
    if (state_ == DateCollectForStorage && walk(ladderX_)) {
      ladderDeployed_ = false;
      ladderCarried_  = true;
      state_          = DateReturnLadder;
    }
    if (state_ == DateReturnLadder && walk(6)) {
      ladderCarried_   = false;
      ladderCharacter_ = -1;
      state_           = DateSelect;
    }
    dateWorkComplete_ = state_ == Idle && !ladderDeployed_ && !ladderCarried_;
    for (int i = 0; i < 70; ++i) {
      dateWorkComplete_ &= dateSlots_[i] == dateWanted[i];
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
    // Paint inactive segments first so lit segments stay bright at intersections.
    const auto green = rgb565(100, 255, 0), darkGreen = rgb565(12, 48, 4);
    const auto red = rgb565(255, 40, 40), darkRed = rgb565(55, 8, 8);
    for (int pass = 0; pass < 2; ++pass) {
      for (int i = 0; i < 28; ++i) {
        if (slots_[i] != (pass == 1)) continue;
        BuilderBar b = builderSlot(i / 7, i % 7);
        bar(f, b.x, b.y + 16, b.angle, pass ? green : darkGreen);
      }
      for (int i = 0; i < 70; ++i) {
        if (dateSlots_[i] != (pass == 1)) continue;
        BuilderBar b = dateBar(i);
        const int segment = i % 14;
        const float halfLength = segment == 0 || segment == 3 ? 4.f :
                                 segment == 6 || segment == 7 ? 1.5f : 3.f;
        line(f, b.x - std::cos(b.angle) * halfLength, b.y - std::sin(b.angle) * halfLength,
             b.x + std::cos(b.angle) * halfLength, b.y + std::sin(b.angle) * halfLength,
             pass ? red : darkRed, 1);
      }
    }
    drawMessage(f, message, clock_);
    // Paint effects over the date while keeping the ladder and worker in front.
    sky_.draw(f, time, dt, slots_, manX_, state_ != Idle || walkingToTap, forceSleep);
    // In storage the ladder is viewed edge-on, leaning against the screen edge.
    // Keep its entire profile left of the first digit, including its bottom bar.
    if (!ladderCarried_ && !ladderDeployed_) {
      line(f, 0, 76, 3, 107, orange);
    } else {
      float lx  = ladderCarried_ ? manX_ : ladderX_;
      float top = ladderCarried_ ? 76.f : 20.f;
      line(f, lx - 3, 107, lx - 3, top, orange);
      line(f, lx + 3, 107, lx + 3, top, orange);
      for (float y = 103; y > top; y -= 7) {
        line(f, lx - 3, y, lx + 3, y, orange);
      }
    }
    // Two fixed dots separate hours from minutes.
    circle(f, 66, 75, 1, green);
    circle(f, 66, 88, 1, green);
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
      // characterâ€™s horizontal position or advancing the bar-moving state.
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
    float rise = climb_ * 68.f;
    BuilderPoint hip{manX_, 97 - rise}, neck{manX_ + face_, 87 - rise}, head{manX_ + face_ * 1.5f, 82 - rise};
    // Opposite phases make the feet alternate. Lift the forward foot slightly
    // so walking reads clearly even on the small logical display.
    for (int i = 0; i < 2; ++i) {
      BuilderPoint knee, foot;
      float phase = i ? -step : step;
      builderIK(hip, {manX_ + phase, 108 - rise - std::max(0.f, phase) * .5f}, 6.5f, 6.f, float(face_), knee, foot);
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
      BuilderPoint end{manX_ + face_ * (carried_ ? 5.f : (i ? 3.f : -2.f)), (carried_ ? 91.f : 97.f) - rise};
      if (!carried_ && wave_ > 0 && i == 1) {
        end = {shoulder.x + 6.5f + std::sin(clock_ * 14) * 1.6f, shoulder.y - 5.5f};
      }
      builderIK(shoulder, end, 5.f, 5.f, 0, elbow, hand);
      outlined(f, shoulder, elbow, dark, white);
      outlined(f, elbow, hand, dark, white);
    }
    // Layer the carried bar and face details over the body so they remain visible.
    if (carried_ && state_ != DateTransfer) {
      if (state_ >= DateSelect) {
        line(f, manX_ + face_ * 5 - 2, 92 - rise, manX_ + face_ * 5 + 2, 92 - rise, red);
      } else {
        bar(f, manX_ + face_ * 5, 92 - rise, 0, green);
      }
    }
    // The dark outline, light face, cyan helmet and orange scarf distinguish
    // the tiny character from the bright bars and the dark background.
    circle(f, head.x, head.y, 5, dark);
    circle(f, head.x, head.y, 3, white);
    line(f, head.x - 3, head.y - 3, head.x + 3, head.y - 3, cyan);
    line(f, head.x - 4, head.y - 1, head.x + 4, head.y - 1, cyan);
    f.pixel(int(head.x + face_), int(head.y), dark);
    line(f, neck.x, neck.y, neck.x - face_ * 4, neck.y + 3, orange);
    if (state_ == DateTransfer) {
      const BuilderBar from = dateBar(transferSource_), to = dateBar(dateIndex_);
      const float progress = std::clamp(1.f - transferTime_ / 1.5f, 0.f, 1.f);
      const float x = from.x + (to.x - from.x) * progress;
      const float y = from.y + (to.y - from.y) * progress;
      const float angle = from.angle + (to.angle - from.angle) * progress;
      const auto halfLength = [](int index) {
        const int segment = index % 14;
        return segment == 0 || segment == 3 ? 4.f : segment == 6 || segment == 7 ? 1.5f : 3.f;
      };
      const float length = halfLength(transferSource_) + (halfLength(dateIndex_) - halfLength(transferSource_)) * progress;
      line(f, x - std::cos(angle) * length, y - std::sin(angle) * length,
           x + std::cos(angle) * length, y + std::sin(angle) * length, red, 1);
    }
  }

 private:
  BuilderSky sky_;

  // State records the current stage of moving one bar. Source and destination
  // use -1 when absent; slots_ records what is actually visible, not desired.
  enum State {
    Idle,
    WalkToSource,
    WalkToCrate,
    WalkWithBar,
    DateSelect,
    DateToCrate,
    DateToLadder,
    DateToPosition,
    DateClimb,
    DateTransfer,
    DateDescend,
    DateCollectForStorage,
    DateReturnLadder,
    DateReturnCrate
  } state_ = Idle;

  bool dateSlots_[70]{}, dateAdding_ = false, ladderCarried_ = false, ladderDeployed_ = false;
  bool dateWorkComplete_ = false;
  int dateIndex_ = -1, ladderCharacter_ = -1, transferSource_ = -1;
  float ladderX_ = 6, climb_ = 0, transferTime_ = 0;

  // Fourteen segments: horizontal and side bars, diagonals, and
  // upper and lower centre verticals. Each remains a separate builder task.
  static unsigned dateMask(char c) {
    auto mask = [](std::initializer_list<int> segments) {
      unsigned result = 0;
      for (int segment : segments) result |= 1u << segment;
      return result;
    };
    switch (c) {
      case '0': return mask({0,1,2,3,4,5});
      case '1': return mask({1,2});
      case '2': return mask({0,1,6,7,4,3});
      case '3': return mask({0,1,2,3,6,7});
      case '4': return mask({5,6,7,1,2});
      case '5': return mask({0,5,6,7,2,3});
      case '6': return mask({0,5,6,7,4,2,3});
      case '7': return mask({0,1,2});
      case '8': return mask({0,1,2,3,4,5,6,7});
      case '9': return mask({0,1,2,3,5,6,7});
      case 'A': return mask({0,1,2,4,5,6,7});
      case 'B': return mask({0,1,2,3,7,12,13});
      case 'C': return mask({0,3,4,5});
      case 'D': return mask({0,1,2,3,12,13});
      case 'E': return mask({0,3,4,5,6,7});
      case 'F': return mask({0,4,5,6,7});
      case 'G': return mask({0,2,3,4,5,7});
      case 'J': return mask({1,2,3,4});
      case 'L': return mask({3,4,5});
      case 'M': return mask({1,2,4,5,8,9});
      case 'N': return mask({1,2,4,5,8,11});
      case 'O': return mask({0,1,2,3,4,5});
      case 'P': return mask({0,1,4,5,6,7});
      case 'R': return mask({0,1,4,5,6,7,11});
      case 'S': return mask({0,2,3,5,6,7});
      case 'T': return mask({0,12,13});
      case 'U': return mask({1,2,3,4,5});
      case 'V': return mask({5,1,10,11});
      case 'Y': return mask({8,9,13});
      default: return 0;
    }
  }

  static BuilderBar dateBar(int index) {
    static const int x[] = {28, 44, 68, 84, 100};
    int cell = index / 14, segment = index % 14;
    constexpr float v = 1.57079632679f, diag = .78539816339f;
    switch (segment) {
      case 0: return {float(x[cell] + 6), 3, 0};
      case 1: return {float(x[cell] + 12), 9, v};
      case 2: return {float(x[cell] + 12), 21, v};
      case 3: return {float(x[cell] + 6), 27, 0};
      case 4: return {float(x[cell]), 21, v};
      case 5: return {float(x[cell]), 9, v};
      case 6: return {float(x[cell] + 3), 15, 0};
      case 7: return {float(x[cell] + 9), 15, 0};
      case 8: return {float(x[cell] + 3), 9, diag};
      case 9: return {float(x[cell] + 9), 9, -diag};
      case 10: return {float(x[cell] + 3), 21, -diag};
      case 11: return {float(x[cell] + 9), 21, diag};
      case 12: return {float(x[cell] + 6), 9, v};
      default: return {float(x[cell] + 6), 21, v};
    }
  }

  // Animation time and position persist between frames; face_ is +1 or -1.
  bool initialised_ = false, slots_[28]{}, carried_ = false;
  // Segment indices identify the bar to collect and its current destination;
  // facing and horizontal position control the characterâ€™s pose on screen.
  int source_ = -1, destination_ = -1, face_ = 1;
  // The initial position is next to the crate. clock_ drives periodic motion
  // and wave_ is the remaining time for the tap response, both in seconds.
  float manX_ = 129, clock_ = 0, wave_ = 0;
  float tapX_   = 0;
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

