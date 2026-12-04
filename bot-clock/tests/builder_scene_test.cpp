#include "builder_scene.h"
#include "runtime_mode.h"
#include <cassert>
#include <cmath>
using namespace botclock;
int main() {
  auto dateMode = parseRuntimeMode("mode=date\ndate=12-04\n");
  assert(dateMode.kind == RuntimeMode::Date && dateMode.month == 12 && dateMode.day == 4);
  assert(parseRuntimeMode("mode=date\ndate=02-29\n").kind == RuntimeMode::Date);
  assert(parseRuntimeMode("mode=date\ndate=02-30\n").kind == RuntimeMode::Default);
  assert(parseRuntimeMode("mode=date\ndate=13-01\n").kind == RuntimeMode::Default);
  assert(parseRuntimeMode("mode=date\ndate=12-04\ntime=12:00\n").kind == RuntimeMode::Default);
  Frame frame(160, 128);
  BuilderScene scene;
  tm time{}; time.tm_hour = 12; time.tm_min = 0;
  scene.render(frame, time, 0);
  scene.goTo(10);
  scene.render(frame, time, 1);
  assert(scene.workerX() < 129 && scene.workerX() > 10);
  time.tm_min = 1;
  for (int i = 0; i < 2000; ++i) scene.render(frame, time, .1f);
  assert(std::fabs(scene.workerX() - 10) < .01f);
  time.tm_min = 2;
  scene.render(frame, time, .1f);
  assert(scene.workerX() > 10);
  for (int i = 0; i < 2000; ++i) scene.render(frame, time, .1f);
  assert(std::fabs(scene.workerX() - 10) < .01f);
  // A day change must use the ladder at the left, and eventually produce the
  // same date pixels as a scene started directly on the new date.
  Frame animated(160, 128), expected(160, 128);
  BuilderScene dateScene, freshScene;
  tm date{}; date.tm_hour = 12; date.tm_mday = 4; date.tm_mon = 11;
  dateScene.render(animated, date, 0);
  // The D has a full left stem and angled right corners distinct from zero.
  const auto red = rgb565(255, 40, 40);
  assert(animated.pixels()[3 * 160 + 74] == red);
  assert(animated.pixels()[9 * 160 + 68] == red);
  assert(animated.pixels()[21 * 160 + 68] == red);
  assert(animated.pixels()[5 * 160 + 78] == red);
  assert(animated.pixels()[25 * 160 + 78] == red);
  date.tm_mday = 5;
  dateScene.render(animated, date, 0.1f);
  assert(dateScene.workerX() < 129);
  for (int i = 0; i < 10000; ++i) dateScene.render(animated, date, .1f);
  freshScene.render(expected, date, 0);
  for (int y = 0; y < 30; ++y)
    for (int x = 25; x < 115; ++x)
      assert(animated.pixels()[y * 160 + x] == expected.pixels()[y * 160 + x]);
  scene.goTo(80);
  for (int i = 0; i < 100; ++i) scene.render(frame, time, .1f);
  assert(std::fabs(scene.workerX() - 80) < .01f);
}
