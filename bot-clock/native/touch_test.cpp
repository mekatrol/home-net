#include "gesture.h"
#include <linux/input.h>
#include <fcntl.h>
#include <poll.h>
#include <sys/ioctl.h>
#include <unistd.h>
#include <chrono>
#include <cstring>
#include <iostream>
#include <string>

// Use monotonic time so gesture durations survive wall-clock adjustments.
static uint64_t now() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

// Interactive hardware diagnostic: show raw coordinates and the gesture
// interpretation of touch edges from the explicitly selected input device.
int main(int argc, char** argv) {
  if (argc != 2) {
    std::cerr << "Usage: botclock-touch-test /dev/input/eventN\n";
    return 2;
  }
  int fd = open(argv[1], O_RDONLY | O_NONBLOCK | O_CLOEXEC);
  if (fd < 0) {
    std::cerr << "open: " << std::strerror(errno) << '\n';
    return 1;
  }
  char name[256] = {};
  if (ioctl(fd, EVIOCGNAME(sizeof name), name) >= 0) {
    std::cout << "Device: " << name << '\n';
  }
  // Names follow the Event enumeration order and make each callback readable.
  botclock::Gesture gesture([](botclock::Gesture::Event e) {
    const char* names[] = {"press", "tap", "double tap", "triple tap", "next", "back", "repair"};
    std::cout << "Gesture: " << names[static_cast<int>(e)] << std::endl;
  });
  int x = 0, y = 0;
  std::cout << "Touch the screen; Ctrl+C exits. Coordinates are raw.\n";
  // Poll at 25 ms intervals so pending taps can finish even without new input.
  // Retain the latest coordinates because position and touch arrive separately.
  while (true) {
    // Ask the kernel to wait for input on this one device. The timeout is
    // deliberately short: a single or double tap is only reported after its
    // multi-tap waiting period expires, even if the device sends nothing else.
    pollfd p{fd, POLLIN, 0};
    int n = poll(&p, 1, 25);
    // A signal can interrupt the wait without indicating a device failure.
    // Retry in that case; other polling errors end the diagnostic.
    if (n < 0) {
      if (errno == EINTR) {
        continue;
      }
      break;
    }
    // Stop if the device reports an error, disconnects, or its descriptor is
    // no longer valid. Continuing would otherwise repeatedly poll a dead device.
    if (p.revents & (POLLERR | POLLHUP | POLLNVAL)) {
      break;
    }
    // Read all complete events currently available. The descriptor is
    // nonblocking, so the loop finishes as soon as the queue is drained.
    if (p.revents & POLLIN) {
      input_event event;
      while (read(fd, &event, sizeof event) == sizeof event) {
        // Linux reports axes separately. Keep the most recent value of each
        // axis so the next contact edge can be printed with its raw position.
        if (event.type == EV_ABS && event.code == ABS_X) {
          x = event.value;
        }
        if (event.type == EV_ABS && event.code == ABS_Y) {
          y = event.value;
        }
        // A touch key event marks contact or release. Feed the same edge to
        // the gesture recognizer using monotonic time so its duration is stable.
        if (event.type == EV_KEY && event.code == BTN_TOUCH) {
          std::cout << (event.value ? "Down" : "Up") << " raw x=" << x << " y=" << y << std::endl;
          gesture.edge(event.value != 0, now());
        }
      }
    }
    // Resolve pending single or double taps even on iterations with no input.
    gesture.update(now());
  }
  // Release the input device when the polling loop ends; return failure because
  // normal interactive use is terminated externally rather than by this loop.
  close(fd);
  return 1;
}
