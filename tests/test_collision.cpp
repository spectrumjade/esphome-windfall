// "Two sensors on one radio ID" detector.
#include "check.h"
#include "wf_collision.h"

using namespace esphome::windfall;

int main() {
  const uint32_t interval = 16000;  // WH65
  const uint32_t t0 = 1000;

  // gap rules
  CHECK(!CollisionDetector::gap_impossible(16000, interval, false));
  CHECK(!CollisionDetector::gap_impossible(32000, interval, true));      // a missed packet
  CHECK(!CollisionDetector::gap_impossible(12000, interval, true));      // 0.75 x: still possible
  CHECK(CollisionDetector::gap_impossible(11999, interval, false));
  CHECK(!CollisionDetector::gap_impossible(500, interval, false));       // a repeat with the same values
  CHECK(CollisionDetector::gap_impossible(500, interval, true));         // a "repeat" with other values
  CHECK(!CollisionDetector::gap_impossible(500, 0, true));               // no fixed interval: never

  // one sensor for two hours: never
  {
    CollisionDetector d;
    uint32_t t = t0;
    for (int i = 0; i < 450; i++, t += interval + (i % 3) * 50)
      d.on_packet(t, interval, false);
    CHECK(!d.collision(t));
  }
  // two transmitters on one ID, 5 s apart: detected within the hour
  {
    CollisionDetector d;
    bool seen = false;
    uint32_t t = t0, when = 0;
    for (int i = 0; i < 225 && !seen; i++, t += interval) {
      d.on_packet(t, interval, false);
      d.on_packet(t + 5000, interval, true);
      if (d.collision(t + 5000)) {
        seen = true;
        when = t + 5000 - t0;
      }
    }
    CHECK(seen && when < 3600000);
    // the second sensor stops (battery re-inserted elsewhere): cleared after about an hour
    t += interval;
    uint32_t start = t;
    bool cleared = false;
    for (int i = 0; i < 400 && !cleared; i++, t += interval) {
      d.on_packet(t, interval, false);
      if (!d.collision(t)) {
        cleared = true;
        CHECK(t - start >= 3000000 && t - start <= 4300000);
      }
    }
    CHECK(cleared);
  }
  // a few corrupt frames (below 5 gaps in the hour): no warning
  {
    CollisionDetector d;
    uint32_t t = t0;
    for (int i = 0; i < 225; i++, t += interval) {
      d.on_packet(t, interval, false);
      if (i % 60 == 10)
        d.on_packet(t + 3000, interval, true);
    }
    CHECK(!d.collision(t));
  }
  // repeats of one transmission (< 2 s, same values): no warning
  {
    CollisionDetector d;
    uint32_t t = t0;
    for (int i = 0; i < 225; i++, t += interval) {
      d.on_packet(t, interval, false);
      d.on_packet(t + 300, interval, false);
    }
    CHECK(!d.collision(t));
  }
  // a sensor without a fixed interval (WS90, air quality): never
  {
    CollisionDetector d;
    uint32_t t = t0;
    for (int i = 0; i < 400; i++, t += 3000)
      d.on_packet(t, 0, true);
    CHECK(!d.collision(t));
  }
  // silence ends the window; reset() clears it
  {
    CollisionDetector d;
    uint32_t t = t0;
    for (int i = 0; i < 100; i++, t += interval) {
      d.on_packet(t, interval, false);
      d.on_packet(t + 5000, interval, true);
    }
    CHECK(d.collision(t));
    CHECK(!d.collision(t + CollisionDetector::SILENCE_MS + 1));
    d.reset();
    CHECK(!d.collision(t));
  }
  return test_result("test_collision");
}
