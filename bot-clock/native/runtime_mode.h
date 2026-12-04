#pragma once
#include <string>
#include <sstream>

namespace botclock {
// Optional overrides loaded from a small text file. Time uses a 24-hour
// hour/minute pair; Default leaves the clock driven by local system time.
struct RuntimeMode {
  enum Kind { Default, Sleep, Time, Wave } kind = Default;

  int hour = 0, minute = 0;
};

// Invalid, incomplete, or unknown input always resolves to normal behaviour.
inline RuntimeMode parseRuntimeMode(const std::string& text) {
  // Bound configuration size before parsing; malformed input falls back to
  // normal operation so a partial file write cannot stop the clock.
  if (text.size() > 1024) {
    return {};
  }
  std::istringstream input(text);
  std::string line, mode, time;
  bool haveMode = false, haveTime = false;
  // Ignore surrounding whitespace and whole-line comments, but reject unknown
  // or repeated keys so mistakes do not silently select an unexpected mode.
  auto trim = [](std::string s) {
    auto a = s.find_first_not_of(" \t\r"), b = s.find_last_not_of(" \t\r");
    return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
  };
  while (std::getline(input, line)) {
    line = trim(line);
    if (line.empty() || line[0] == '#') {
      continue;
    }
    // Every non-comment line must be a key/value assignment. Reject partial
    // or ambiguous files rather than guessing which setting the user intended.
    auto equals = line.find('=');
    if (equals == std::string::npos) {
      return {};
    }
    std::string key = trim(line.substr(0, equals)), value = trim(line.substr(equals + 1));
    if (key == "mode" && !haveMode) {
      mode     = value;
      haveMode = true;
    } else if (key == "time" && !haveTime) {
      time     = value;
      haveTime = true;
    } else {
      return {};
    }
  }
  // Simple modes take no time value. A time override requires exactly HH:MM
  // and must fit a real 24-hour clock before it is accepted.
  if (!haveMode) {
    return {};
  }
  if (mode == "default" && !haveTime) {
    return {};
  }
  if (mode == "sleep" && !haveTime) {
    return {RuntimeMode::Sleep, 0, 0};
  }
  if (mode == "wave" && !haveTime) {
    return {RuntimeMode::Wave, 0, 0};
  }
  if (mode != "time" || !haveTime || time.size() != 5 || time[2] != ':' || time[0] < '0' || time[0] > '9' || time[1] < '0' ||
      time[1] > '9' || time[3] < '0' || time[3] > '9' || time[4] < '0' || time[4] > '9') {
    return {};
  }
  // The syntax check above guarantees digits before converting their values.
  // Range checks still matter: values such as 29:75 are syntactically valid.
  int h = (time[0] - '0') * 10 + time[1] - '0', m = (time[3] - '0') * 10 + time[4] - '0';
  if (h > 23 || m > 59) {
    return {};
  }
  return {RuntimeMode::Time, h, m};
}
}  // namespace botclock
