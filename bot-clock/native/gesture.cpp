#include "gesture.h"

namespace botclock {
void Gesture::edge(bool down, uint64_t ms) {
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
  down_                   = false;
  const uint64_t duration = ms >= down_time_ ? ms - down_time_ : 0;
  if (duration < 20) {
    return;
  }
  if (duration >= 4500) {
    taps_ = 0;
    handler_(Event::Repair);
  } else if (duration >= 450) {
    taps_ = 0;
    handler_(duration >= 1100 ? Event::Back : Event::Next);
  } else if (++taps_ >= 3) {
    taps_ = 0;
    handler_(Event::TripleTap);
  } else {
    up_time_ = ms;
  }
}

void Gesture::update(uint64_t ms) {
  if (!down_ && taps_ && ms >= up_time_ && ms - up_time_ > 260) {
    const auto event = taps_ == 1 ? Event::Tap : Event::DoubleTap;
    taps_            = 0;
    handler_(event);
  }
}
}  // namespace botclock
