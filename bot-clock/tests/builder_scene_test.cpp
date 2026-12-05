#include "builder_scene.h"
#include "runtime_mode.h"
#include <cassert>
#include <cmath>
using namespace botclock;

// Ignore pixels covered by independently animated sky effects when comparing dates.
static bool datePixelsMatch(uint16_t a, uint16_t b) {
  const auto red = rgb565(255, 40, 40);
  auto sky = [](uint16_t c) {
    return c == rgb565(90, 100, 130) || c == rgb565(255, 200, 100) ||
           c == rgb565(225, 230, 240) || c == rgb565(75, 85, 120) ||
           c == rgb565(150, 160, 185) || c == rgb565(210, 215, 225) ||
           c == rgb565(13, 8, 38);
  };
  return sky(a) || sky(b) || (a == red) == (b == red);
}

int main() {
  auto dateMode = parseRuntimeMode("mode=date\ndate=12-04\n");
  assert(dateMode.kind == RuntimeMode::Date && dateMode.month == 12 && dateMode.day == 4);
  assert(parseRuntimeMode("mode=date\ndate=02-29\n").kind == RuntimeMode::Date);
  assert(parseRuntimeMode("mode=date\ndate=02-30\n").kind == RuntimeMode::Default);
  assert(parseRuntimeMode("mode=date\ndate=13-01\n").kind == RuntimeMode::Default);
  assert(parseRuntimeMode("mode=date\ndate=12-04\ntime=12:00\n").kind == RuntimeMode::Default);
  // The sky animates independently of the foreground, and changes at night.
  BuilderSky sky;
  bool perches[28]{};
  perches[0] = true;
  Frame daytime(160, 128), later(160, 128), nighttime(160, 128);
  tm skyTime{};
  skyTime.tm_hour = 12;
  sky.draw(daytime, skyTime, 0, perches, 129, false, false);
  sky.draw(later, skyTime, 8, perches, 129, false, false);
  assert(daytime.pixels() != later.pixels());
  skyTime.tm_hour = 2;
  sky.draw(nighttime, skyTime, 0, perches, 129, false, false);
  assert(nighttime.pixels() != later.pixels());
  // The upper screen is part of the sky rather than a reserved date strip.
  bool upperStars = false, upperCloud = false;
  for (int y = 0; y < 30; ++y) for (int x = 0; x < 160; ++x) {
    upperStars |= nighttime.pixels()[y * 160 + x] != 0;
    upperCloud |= daytime.pixels()[y * 160 + x] != 0;
  }
  assert(upperStars && upperCloud);
  // The cloud changes its outline before travelling a whole pixel, and the
  // offscreen wrap does not introduce a visible cloud at either screen edge.
  BuilderSky cloudAnimation;
  Frame cloudStart(160, 128), cloudPhase(160, 128);
  bool noPerches[28]{};
  skyTime.tm_hour = 12;
  cloudAnimation.draw(cloudStart, skyTime, 0, noPerches, 129, false, false);
  cloudAnimation.draw(cloudPhase, skyTime, .2f, noPerches, 129, false, false);
  assert(cloudStart.pixels() != cloudPhase.pixels());
  BuilderSky wrappingCloud;
  Frame beforeWrap(160, 128), afterWrap(160, 128);
  wrappingCloud.draw(beforeWrap, skyTime, 109.99f, noPerches, 129, false, false);
  wrappingCloud.draw(afterWrap, skyTime, .02f, noPerches, 129, false, false);
  assert(beforeWrap.pixels() == afterWrap.pixels());
  assert(parseRuntimeMode("mode=sky-day\n").kind == RuntimeMode::SkyDay);
  assert(parseRuntimeMode("mode=sky-night\n").kind == RuntimeMode::SkyNight);
  assert(parseRuntimeMode("mode=birds\n").kind == RuntimeMode::Birds);
  assert(parseRuntimeMode("mode=birds\ntime=12:00\n").kind == RuntimeMode::Default);
  BuilderSky overrideSky;
  Frame forcedDay(160, 128), forcedNight(160, 128);
  overrideSky.setTestMode(1);
  overrideSky.draw(forcedDay, skyTime, 0, perches, 129, false, false);
  overrideSky.setTestMode(2);
  overrideSky.draw(forcedNight, skyTime, 0, perches, 129, false, false);
  assert(forcedDay.pixels() != forcedNight.pixels());
  Frame frame(160, 128);
  BuilderScene scene;
  tm time{};
  time.tm_hour = 12;
  time.tm_min  = 0;
  scene.render(frame, time, 0);
  scene.goTo(10);
  scene.render(frame, time, 1);
  assert(scene.workerX() < 129 && scene.workerX() > 10);
  time.tm_min = 1;
  for (int i = 0; i < 2000; ++i) {
    scene.render(frame, time, .1f);
  }
  assert(std::fabs(scene.workerX() - 10) < .01f);
  time.tm_min = 2;
  scene.render(frame, time, .1f);
  assert(scene.workerX() > 10);
  for (int i = 0; i < 2000; ++i) {
    scene.render(frame, time, .1f);
  }
  assert(std::fabs(scene.workerX() - 10) < .01f);
  // A day change must use the ladder at the left, and eventually produce the
  // same date strokes as a scene started directly on the new date. The sky
  // over them may differ because its animations run independently.
  Frame animated(160, 128), expected(160, 128);
  BuilderScene dateScene, freshScene;
  tm date{};
  date.tm_hour = 12;
  date.tm_mday = 4;
  date.tm_mon  = 11;
  dateScene.render(animated, date, 0);
  // The noon sun covers the upper right stroke of the 4.
  assert(animated.pixels()[12 * 160 + 56] == rgb565(255, 200, 100));
  // After drifting across the 4, the cloud covers its middle stroke.
  BuilderScene cloudScene;
  Frame cloudFrame(160, 128);
  cloudScene.render(cloudFrame, date, 20.f);
  assert(cloudFrame.pixels()[15 * 160 + 47] == rgb565(90, 100, 130));
  // The D uses the centre stem and right edge of a 14-segment display.
  const auto red = rgb565(255, 40, 40);
  assert(animated.pixels()[3 * 160 + 74] == red);
  assert(animated.pixels()[9 * 160 + 74] == red);
  assert(animated.pixels()[21 * 160 + 74] == red);
  assert(animated.pixels()[9 * 160 + 80] == red);
  assert(animated.pixels()[21 * 160 + 80] == red);
  date.tm_mday = 5;
  dateScene.render(animated, date, 0.1f);
  assert(dateScene.workerX() < 129);
  assert(!dateScene.dateWorkComplete());
  // The removed upper-right stroke of the 4 becomes the top of the 5
  // during the first climb, without a descent and second ascent.
  bool transferred = false, sawMovingStroke = false;
  for (int i = 0; i < 110; ++i) {
    dateScene.render(animated, date, .1f);
    sawMovingStroke |= animated.pixels()[6 * 160 + 53] == red;
    if (animated.pixels()[3 * 160 + 50] == red) {
      transferred = true;
      break;
    }
  }
  assert(sawMovingStroke && transferred);
  for (int i = 0; i < 10000; ++i) {
    dateScene.render(animated, date, .1f);
  }
  assert(dateScene.dateWorkComplete());
  freshScene.render(expected, date, 0);
  for (int y = 0; y < 30; ++y) {
    for (int x = 25; x < 115; ++x) {
      assert(datePixelsMatch(animated.pixels()[y * 160 + x], expected.pixels()[y * 160 + x]));
    }
  }
  // Once the test date is complete, restoring the real date animates again.
  date.tm_mday = 4;
  dateScene.render(animated, date, .1f);
  assert(!dateScene.dateWorkComplete());
  bool reverseTransferSeen = false, surplusRemoved = false;
  for (int i = 0; i < 120; ++i) {
    dateScene.render(animated, date, .1f);
    reverseTransferSeen |= animated.pixels()[6 * 160 + 53] == red;
    if (reverseTransferSeen && animated.pixels()[27 * 160 + 50] != red) {
      surplusRemoved = true;
      break;
    }
  }
  assert(reverseTransferSeen && surplusRemoved);
  for (int i = 0; i < 10000; ++i) {
    dateScene.render(animated, date, .1f);
  }
  assert(dateScene.dateWorkComplete());
  BuilderScene restored;
  restored.render(expected, date, 0);
  for (int y = 0; y < 30; ++y) {
    for (int x = 25; x < 115; ++x) {
      assert(datePixelsMatch(animated.pixels()[y * 160 + x], expected.pixels()[y * 160 + x]));
    }
  }
  // Interrupt date work after the ladder is deployed. Time must catch up
  // while the date is still unfinished, then the date must finish as well.
  BuilderScene interrupted, target;
  tm changing{};
  changing.tm_hour = 12;
  changing.tm_mday = 4;
  changing.tm_mon  = 11;
  interrupted.render(animated, changing, 0);
  changing.tm_mday = 5;
  for (int i = 0; i < 80; ++i) {
    interrupted.render(animated, changing, .1f);
  }
  changing.tm_min = 1;
  target.render(expected, changing, 0);
  bool timeFinishedBeforeDate = false;
  for (int i = 0; i < 10000; ++i) {
    interrupted.render(animated, changing, .1f);
    bool timeMatches = true, dateMatches = true;
    for (int d = 0; d < 4; ++d) {
      for (int s = 0; s < 7; ++s) {
        BuilderBar b = builderSlot(d, s);
        int x = int(b.x), y = int(b.y + 16);
        if ((animated.pixels()[y * 160 + x] == rgb565(100, 255, 0)) != (expected.pixels()[y * 160 + x] == rgb565(100, 255, 0))) {
          timeMatches = false;
        }
      }
    }
    for (int y = 0; y < 30; ++y) {
      for (int x = 25; x < 115; ++x) {
        if (!datePixelsMatch(animated.pixels()[y * 160 + x], expected.pixels()[y * 160 + x])) {
          dateMatches = false;
        }
      }
    }
    if (timeMatches && !dateMatches) {
      timeFinishedBeforeDate = true;
    }
  }
  assert(timeFinishedBeforeDate);
  assert(interrupted.dateWorkComplete());
  for (int y = 0; y < 30; ++y) {
    for (int x = 25; x < 115; ++x) {
      assert(datePixelsMatch(animated.pixels()[y * 160 + x], expected.pixels()[y * 160 + x]));
    }
  }
  // Interrupt the cleanup trip after the last date stroke has been placed.
  // Once the clock catches up, the worker must still collect the ladder.
  BuilderScene cleanup, cleanupTarget;
  tm cleanupTime{};
  cleanupTime.tm_hour = 12;
  cleanupTime.tm_mday = 4;
  cleanupTime.tm_mon = 11;
  cleanup.render(animated, cleanupTime, 0);
  cleanupTime.tm_mday = 5;
  cleanupTarget.render(expected, cleanupTime, 0);
  bool interruptedCleanup = false;
  for (int i = 0; i < 10000; ++i) {
    cleanup.render(animated, cleanupTime, .1f);
    bool dateMatches = true;
    for (int y = 0; y < 30; ++y) {
      for (int x = 25; x < 115; ++x) {
        dateMatches &= datePixelsMatch(animated.pixels()[y * 160 + x], expected.pixels()[y * 160 + x]);
      }
    }
    if (dateMatches && !cleanup.dateWorkComplete()) {
      interruptedCleanup = true;
      break;
    }
  }
  assert(interruptedCleanup);
  cleanupTime.tm_min = 1;
  for (int i = 0; i < 10000; ++i) {
    cleanup.render(animated, cleanupTime, .1f);
  }
  assert(cleanup.dateWorkComplete());
  scene.goTo(80);
  for (int i = 0; i < 100; ++i) {
    scene.render(frame, time, .1f);
  }
  assert(std::fabs(scene.workerX() - 80) < .01f);
}
