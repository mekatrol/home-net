#pragma once
#include <cstdint>
#include <functional>

namespace botclock {
// Release-triggered tap and hold thresholds.
class Gesture {
 public:
  enum class Event { Press, Tap, DoubleTap, TripleTap, Next, Back, Repair };
  using Handler = std::function<void(Event)>;

  explicit Gesture(Handler handler) : handler_(handler) {}

  void edge(bool down, uint64_t ms);
  void update(uint64_t ms);

 private:
  Handler handler_;
  bool down_          = false;
  uint64_t down_time_ = 0, up_time_ = 0;
  unsigned taps_ = 0;
};
}  // namespace botclock
