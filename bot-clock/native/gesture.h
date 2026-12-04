#pragma once
#include <cstdint>
#include <functional>

namespace botclock {
// Converts touchscreen down/up edges into gestures. Press is immediate; taps
// and holds are classified on release, with a delay to collect multiple taps.
class Gesture {
 public:
  // Next, Back and Repair correspond to increasingly long holds.
  enum class Event { Press, Tap, DoubleTap, TripleTap, Next, Back, Repair };
  using Handler = std::function<void(Event)>;

  // The callback receives events synchronously when edge() or update() runs.
  explicit Gesture(Handler handler) : handler_(handler) {}

  // Times are monotonic milliseconds from a common origin, not wall-clock time.
  // Call update even when no edges arrive to finish a pending tap sequence.
  void edge(bool down, uint64_t ms);
  void update(uint64_t ms);

 private:
  // Retain the last edge and pending tap count across calls.
  Handler handler_;
  bool down_          = false;
  uint64_t down_time_ = 0, up_time_ = 0;
  unsigned taps_ = 0;
};
}  // namespace botclock
