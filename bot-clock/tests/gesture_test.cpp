#include "gesture.h"
#include <cassert>
#include <vector>
using botclock::Gesture;

// Exercise release classification and the multi-tap timeout with synthetic
// monotonic milliseconds; no touchscreen or real waiting is needed.
int main() {
  std::vector<Gesture::Event> events;
  Gesture g([&](Gesture::Event e) { events.push_back(e); });
  g.edge(true, 0);
  g.edge(false, 30);
  g.update(291);
  assert(events.size() == 2 && events.back() == Gesture::Event::Tap);
  // Two taps within the window resolve together after the timeout.
  events.clear();
  g.edge(true, 500);
  g.edge(false, 530);
  g.edge(true, 600);
  g.edge(false, 630);
  g.update(891);
  assert(events.back() == Gesture::Event::DoubleTap);
  // The third tap resolves immediately without waiting for a fourth.
  events.clear();
  g.edge(true, 1000);
  g.edge(false, 1030);
  g.edge(true, 1100);
  g.edge(false, 1130);
  g.edge(true, 1200);
  g.edge(false, 1230);
  assert(events.back() == Gesture::Event::TripleTap);
  // Check each hold threshold at its boundary, then a contact too short
  // to count as a tap; the immediate Press event is still delivered.
  events.clear();
  g.edge(true, 2000);
  g.edge(false, 2450);
  assert(events.back() == Gesture::Event::Next);
  events.clear();
  g.edge(true, 3000);
  g.edge(false, 4100);
  assert(events.back() == Gesture::Event::Back);
  events.clear();
  g.edge(true, 5000);
  g.edge(false, 9500);
  assert(events.back() == Gesture::Event::Repair);
  events.clear();
  g.edge(true, 10000);
  g.edge(false, 10019);
  g.update(11000);
  assert(events.size() == 1 && events[0] == Gesture::Event::Press);
}
