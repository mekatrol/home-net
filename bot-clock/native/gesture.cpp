#include "gesture.h"

namespace botclock {
// Ignore duplicate hardware reports, then classify a completed contact by
// duration. Thresholds below are milliseconds and are measured on release.
void Gesture::edge(bool down, uint64_t ms) {
  // Some input devices repeat the same state. Such reports must not restart
  // the press timer or create extra taps.
  if (down == down_) {
    return;
  }
  if (down) {
    // Flush a previous tap sequence if no update arrived before this edge.
    update(ms);
    down_      = true;
    down_time_ = ms;
    handler_(Event::Press);
    return;
  }
  // A release completes the contact. Guard against a backwards timestamp so
  // unsigned subtraction cannot turn it into an exceptionally long hold.
  down_                   = false;
  const uint64_t duration = ms >= down_time_ ? ms - down_time_ : 0;
  // Under 20 ms is treated as noise. Holds of 450 ms, 1100 ms and 4500 ms
  // select Next, Back and Repair respectively, cancelling pending taps.
  if (duration < 20) {
    return;
  }
  if (duration >= 4500) {
    taps_ = 0;
    handler_(Event::Repair);
  } else if (duration >= 450) {
    taps_ = 0;
    handler_(duration >= 1100 ? Event::Back : Event::Next);
    // Three taps can be reported immediately; one or two must wait to see
    // whether another tap follows within the multi-tap window.
  } else if (++taps_ >= 3) {
    taps_ = 0;
    handler_(Event::TripleTap);
  } else {
    up_time_ = ms;
  }
}

// After 260 ms without another tap, resolve the pending single or double tap.
// A backwards timestamp does not cause an unsigned duration to wrap.
void Gesture::update(uint64_t ms) {
  if (!down_ && taps_ && ms >= up_time_ && ms - up_time_ > 260) {
    const auto event = taps_ == 1 ? Event::Tap : Event::DoubleTap;
    taps_            = 0;
    handler_(event);
  }
}
}  // namespace botclock
