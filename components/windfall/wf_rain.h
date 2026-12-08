#pragma once
// Windfall: rain total of a station.
//
// Published total = the sensor's own running counter + a per-station offset.
// The counter lives in the sensor, so a node reboot needs no handling. The
// offset is 0 normally and changes only:
//  - on an ID adoption (battery change): a new counter near 0 is a genuine
//    reset (offset 0, Home Assistant sees a meter reset); a clearly higher one
//    continues the previous total (offset = last published - new counter);
//  - when the sensor's counter restarts (reset to near 0, or the 16-bit wrap):
//    offset back to 0, so the total drops to ~0 and Home Assistant counts a
//    new meter cycle;
//  - when a decrease to a value clearly above 0 is confirmed by the next frame:
//    re-based so the total continues smoothly (no phantom rain).
// Glitch filter (simplified from upstream filterRainTotal()): a decrease that
// is not near 0, or an increase larger than plausible rain, is held and taken
// only if the next frame confirms it. A held value is not published.
//
// Plain C++ (host-tested).
#include <cmath>
#include <cstdint>

namespace esphome {
namespace windfall {

class RainTracker {
 public:
  static constexpr float NEAR_ZERO_MM = 1.0f;          // a counter at or below this after a decrease = reset
  static constexpr float STEP_AT_ONCE_MM = 5.0f;       // always plausible between two frames
  static constexpr float RATE_MM_PER_MIN = 2.0f;       // plausible rain rate beyond that (120 mm/h)

  enum class Event : uint8_t {
    ACCEPTED,       // normal: published
    FIRST,          // first value since boot / adoption: published
    HELD,           // implausible: not published, waits for the next frame
    CONFIRMED_JUMP, // a held increase confirmed: published
    RESET,          // counter restarted (near 0 / wrap): offset 0, published
    REBASED,        // a held decrease confirmed: offset re-based, published
  };
  struct Result {
    Event event;
    bool publish;
    float total;          // valid when publish
    bool offset_changed;  // the caller saves the offset
  };

  // How the offset was chosen on an adoption.
  enum class AdoptRain : uint8_t {
    NO_RAIN,           // the new sensor reports no rain counter: offset 0
    RESET,             // new counter near 0: offset 0 (HA sees a reset)
    CONTINUED,         // offset = last published - new counter
    PREVIOUS_UNKNOWN,  // nothing published since boot: offset 0
  };

  Result update(float counter_mm, uint32_t now_ms);
  AdoptRain adopt(float new_counter_mm);

  void set_offset(float offset) { this->offset_ = offset; }
  float offset() const { return this->offset_; }
  bool has_published() const { return this->has_published_; }
  float last_published() const { return this->last_published_; }
  void reset_filter() {
    this->has_accepted_ = false;
    this->has_held_ = false;
  }

  static float plausible_step_mm(uint32_t elapsed_ms) {
    const float scaled = RATE_MM_PER_MIN * (elapsed_ms / 60000.0f);
    return scaled > STEP_AT_ONCE_MM ? scaled : STEP_AT_ONCE_MM;
  }

 protected:
  Result take_(float counter_mm, uint32_t now_ms, Event event, bool offset_changed);

  bool has_accepted_{false};
  float accepted_{0.0f};
  uint32_t accepted_ms_{0};
  bool has_held_{false};
  float held_{0.0f};
  uint32_t held_ms_{0};
  float offset_{0.0f};
  bool has_published_{false};
  float last_published_{0.0f};
};

}  // namespace windfall
}  // namespace esphome
