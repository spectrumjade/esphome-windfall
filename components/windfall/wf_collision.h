#pragma once
// Windfall: "two sensors on one radio ID" detector, timing only.
// Port of upstream's reception watchdog ID-collision part (universal-weather-node
// src/reception_window.* and rfGapImpossible() in src/rf_schedule.cpp, MIT).
//
// A sensor with a fixed send interval never sends two packets closer than
// 0.75 x its interval. Such a gap (at least 2 s, or a closer "repeat" with other
// values) is evidence of a second transmitter. Over a window of 10-minute
// buckets (about an hour), at least MIN_GAPS such gaps that are at least
// MIN_PERCENT of the counted packets set the flag; it clears once the window
// holds no such gap any more (about an hour without one).
// Plain C++ (host-tested).
#include <cstdint>

namespace esphome {
namespace windfall {

class CollisionDetector {
 public:
  static constexpr uint32_t BUCKET_MS = 600000;   // 10 min
  static constexpr int BUCKETS = 7;               // the current bucket + 6 full ones = 60-70 min
  static constexpr uint32_t MIN_GAPS = 5;
  static constexpr uint32_t MIN_PERCENT = 20;
  static constexpr uint32_t REPEAT_MS = 2000;     // closer: a repeat of one transmission
  static constexpr uint32_t SILENCE_MS = 3600000; // no packet for 1 h: the window ends

  // True when a gap since the previous packet is impossible for one sensor.
  static bool gap_impossible(uint32_t gap_ms, uint32_t fixed_interval_ms, bool values_differ) {
    if (fixed_interval_ms == 0 || gap_ms >= (uint32_t) ((uint64_t) fixed_interval_ms * 3 / 4))
      return false;
    return gap_ms >= REPEAT_MS || values_differ;
  }

  // A packet of the bound ID at now_ms. fixed_interval_ms 0 = no detection
  // for this kind. values_differ: temperature / humidity differ from the
  // previous packet (a "repeat" with other values is a second transmitter).
  void on_packet(uint32_t now_ms, uint32_t fixed_interval_ms, bool values_differ);
  bool collision(uint32_t now_ms) const;
  void reset();

 protected:
  void start_(uint32_t now_ms);
  void advance_(uint32_t now_ms);
  uint32_t sum_(const uint8_t *ring, uint32_t buckets_passed, uint32_t buckets_in_window) const;
  static bool thresholds_(uint32_t gaps, uint32_t packets) {
    return gaps >= MIN_GAPS && (uint64_t) gaps * 100 >= (uint64_t) packets * MIN_PERCENT;
  }

  bool has_last_{false};
  uint32_t last_packet_ms_{0};
  uint32_t last_counted_ms_{0};
  uint32_t newest_start_ms_{0};
  uint8_t packets_[BUCKETS]{};
  uint8_t gaps_[BUCKETS]{};
  uint8_t newest_{0};
  uint8_t covered_{0};  // 0 = window not running
  bool latched_{false};
};

}  // namespace windfall
}  // namespace esphome
