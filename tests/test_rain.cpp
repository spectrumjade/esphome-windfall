// Rain total: counter + offset, resets, wrap, adoption, glitch filter, reboot.
#include "check.h"
#include "wf_rain.h"

using namespace esphome::windfall;
using Event = RainTracker::Event;

static const uint32_t STEP = 16000;  // WH65 interval
static const float COUNT = 0.254f;   // WH65 mm per count
static const float WRAP_MM = 65535 * COUNT;

int main() {
  // normal increase
  {
    RainTracker r;
    uint32_t t = 1000;
    auto res = r.update(100.0f, t);
    CHECK(res.event == Event::FIRST && res.publish && near(res.total, 100.0f));
    res = r.update(100.254f, t += STEP);
    CHECK(res.event == Event::ACCEPTED && near(res.total, 100.254f) && !res.offset_changed);
    res = r.update(104.0f, t += STEP);  // 3.7 mm in 16 s: within the 5 mm floor
    CHECK(res.event == Event::ACCEPTED && near(res.total, 104.0f));
    // heavy rain after a long gap (node rebooted, sensor missed): scaled by time
    res = r.update(160.0f, t += 30 * 60000);  // 56 mm in 30 min (2 mm/min allows 60)
    CHECK(res.event == Event::ACCEPTED && near(res.total, 160.0f));
  }
  // battery reset to 0 (same ID, e.g. a model-only station): accepted at once, HA sees a reset
  {
    RainTracker r;
    uint32_t t = 0;
    r.update(250.0f, t);
    auto res = r.update(0.0f, t += STEP);
    CHECK(res.event == Event::RESET && res.publish && res.total == 0.0f);
    res = r.update(0.254f, t += STEP);
    CHECK(res.event == Event::ACCEPTED && near(res.total, 0.254f));
  }
  // 16-bit wrap: looks like a reset to near 0 (a drop far above 10 %: HA counts a new cycle)
  {
    RainTracker r;
    uint32_t t = 0;
    r.update(WRAP_MM - COUNT, t);
    auto res = r.update(WRAP_MM, t += STEP);
    CHECK(res.event == Event::ACCEPTED);
    res = r.update(2 * COUNT, t += STEP);  // 65535 -> 0 -> 2 counts
    CHECK(res.event == Event::RESET && near(res.total, 0.508f) && res.total < 0.9f * WRAP_MM);
  }
  // a reset also clears a non-zero offset (saved by the station)
  {
    RainTracker r;
    r.set_offset(500.0f);
    uint32_t t = 0;
    CHECK(near(r.update(20.0f, t).total, 520.0f));
    auto res = r.update(0.0f, t += STEP);
    CHECK(res.event == Event::RESET && res.offset_changed && r.offset() == 0.0f && res.total == 0.0f);
  }
  // adoption with the new counter near 0: genuine battery reset, offset 0
  {
    RainTracker r;
    uint32_t t = 0;
    r.update(812.0f, t);
    CHECK(r.adopt(0.254f) == RainTracker::AdoptRain::RESET && r.offset() == 0.0f);
    auto res = r.update(0.254f, t += 10 * 60000);
    CHECK(res.event == Event::FIRST && near(res.total, 0.254f));
  }
  // adoption with the new counter far from 0: the total continues, no phantom rain
  {
    RainTracker r;
    uint32_t t = 0;
    r.update(812.0f, t);
    CHECK(r.adopt(300.0f) == RainTracker::AdoptRain::CONTINUED && near(r.offset(), 512.0f));
    auto res = r.update(300.0f, t += 10 * 60000);
    CHECK(res.event == Event::FIRST && near(res.total, 812.0f));
    res = r.update(300.508f, t += STEP);
    CHECK(near(res.total, 812.508f));
    // and its later battery reset: offset back to 0
    res = r.update(0.0f, t += STEP);
    CHECK(res.event == Event::RESET && res.offset_changed && res.total == 0.0f);
  }
  // adoption before anything was published since boot; adoption of a sensor without rain
  {
    RainTracker r;
    CHECK(r.adopt(300.0f) == RainTracker::AdoptRain::PREVIOUS_UNKNOWN && r.offset() == 0.0f);
    RainTracker n;
    n.set_offset(7.0f);
    CHECK(n.adopt(NAN) == RainTracker::AdoptRain::NO_RAIN && n.offset() == 0.0f);
  }
  // glitch down, then back: the low value is never published
  {
    RainTracker r;
    uint32_t t = 0;
    r.update(400.0f, t);
    auto res = r.update(37.0f, t += STEP);
    CHECK(res.event == Event::HELD && !res.publish);
    res = r.update(400.254f, t += STEP);
    CHECK(res.event == Event::ACCEPTED && near(res.total, 400.254f));
  }
  // glitch spike, then back: never published
  {
    RainTracker r;
    uint32_t t = 0;
    r.update(400.0f, t);
    auto res = r.update(9000.0f, t += STEP);
    CHECK(res.event == Event::HELD && !res.publish);
    res = r.update(400.0f, t += STEP);
    CHECK(res.event == Event::ACCEPTED && near(res.total, 400.0f));
    // two different spikes in a row are both held
    CHECK(r.update(9000.0f, t += STEP).event == Event::HELD);
    CHECK(r.update(3000.0f, t += STEP).event == Event::HELD);
    CHECK(r.update(400.254f, t += STEP).event == Event::ACCEPTED);
  }
  // a large increase confirmed by the next frame is taken
  {
    RainTracker r;
    uint32_t t = 0;
    r.update(400.0f, t);
    CHECK(r.update(480.0f, t += STEP).event == Event::HELD);
    auto res = r.update(480.254f, t += STEP);
    CHECK(res.event == Event::CONFIRMED_JUMP && near(res.total, 480.254f) && !res.offset_changed);
  }
  // a decrease to a value clearly above 0, confirmed: re-based (the total does not drop)
  {
    RainTracker r;
    uint32_t t = 0;
    r.update(400.0f, t);
    CHECK(r.update(150.0f, t += STEP).event == Event::HELD);
    auto res = r.update(150.254f, t += STEP);
    CHECK(res.event == Event::REBASED && res.offset_changed && near(r.offset(), 250.0f));
    CHECK(near(res.total, 400.254f));
  }
  // reboot: the offset comes back from the saved record; the counter lives in the sensor
  {
    RainTracker before;
    uint32_t t = 0;
    before.update(812.0f, t);
    before.adopt(300.0f);
    before.update(300.0f, t += STEP);
    const float saved_offset = before.offset();
    const float published = before.update(305.0f, t += 60 * 60000).total;   // rain, then the node reboots
    RainTracker after;
    after.set_offset(saved_offset);
    auto res = after.update(306.0f, 2000);  // first frame after boot: 1 mm fell while the node was down
    CHECK(res.event == Event::FIRST && near(res.total, published + 1.0f, 0.01f));
  }
  return test_result("test_rain");
}
