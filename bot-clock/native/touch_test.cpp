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

static uint64_t now() {
  return std::chrono::duration_cast<std::chrono::milliseconds>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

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
  botclock::Gesture gesture([](botclock::Gesture::Event e) {
    const char* names[] = {"press", "tap", "double tap", "triple tap", "next", "back", "repair"};
    std::cout << "Gesture: " << names[static_cast<int>(e)] << std::endl;
  });
  int x = 0, y = 0;
  std::cout << "Touch the screen; Ctrl+C exits. Coordinates are raw.\n";
  while (true) {
    pollfd p{fd, POLLIN, 0};
    int n = poll(&p, 1, 25);
    if (n < 0) {
      if (errno == EINTR) {
        continue;
      }
      break;
    }
    if (p.revents & (POLLERR | POLLHUP | POLLNVAL)) {
      break;
    }
    if (p.revents & POLLIN) {
      input_event event;
      while (read(fd, &event, sizeof event) == sizeof event) {
        if (event.type == EV_ABS && event.code == ABS_X) {
          x = event.value;
        }
        if (event.type == EV_ABS && event.code == ABS_Y) {
          y = event.value;
        }
        if (event.type == EV_KEY && event.code == BTN_TOUCH) {
          std::cout << (event.value ? "Down" : "Up") << " raw x=" << x << " y=" << y << std::endl;
          gesture.edge(event.value != 0, now());
        }
      }
    }
    gesture.update(now());
  }
  close(fd);
  return 1;
}
