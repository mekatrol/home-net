#include "builder_scene.h"
#include <cassert>
#include <cmath>
using namespace botclock;
int main() {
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
  scene.goTo(80);
  for (int i = 0; i < 100; ++i) scene.render(frame, time, .1f);
  assert(std::fabs(scene.workerX() - 80) < .01f);
}
