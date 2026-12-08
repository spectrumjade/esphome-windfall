#pragma once
// Windfall: every sensor heard recently (bound to a station or not), for
// discovery and for finding the replacement after a battery change.
// Plain C++ (host-tested). Times are millis() values; only unsigned
// differences are used, so the 49-day wrap is harmless.
#include "wf_reading.h"

namespace esphome {
namespace windfall {

struct SeenSensor {
  bool used = false;
  uint8_t protocol = 0;  // index of the protocol in the hub
  uint8_t kind = 0;
  uint32_t id = 0;
  const char *model = "";
  uint8_t channel = 0;
  uint32_t first_ms = 0;   // first frame (since this entry was created)
  uint32_t last_ms = 0;    // latest frame
  uint32_t frames = 0;     // valid frames received
  float last_rssi = NAN;
  float last_rain_mm = NAN;  // latest rain counter of this sensor (NAN = none)
  uint32_t last_log_ms = 0;  // discovery log rate limit
  bool logged = false;       // announced at least once
};

class SensorTable {
 public:
  static constexpr size_t SIZE = 32;
  // Entries not heard for this long are dropped.
  static constexpr uint32_t MAX_AGE_MS = 2UL * 3600UL * 1000UL;

  // Records a valid frame; returns its entry (never nullptr: when full, the
  // entry heard longest ago is replaced).
  SeenSensor *observe(uint8_t protocol, const Reading &r, uint32_t now);
  SeenSensor *find(uint8_t protocol, uint8_t kind, uint32_t id);
  const SeenSensor *find(uint8_t protocol, uint8_t kind, uint32_t id) const;
  void expire(uint32_t now);
  void clear();

  const SeenSensor *begin() const { return this->entries_; }
  const SeenSensor *end() const { return this->entries_ + SIZE; }

 protected:
  SeenSensor entries_[SIZE];
};

}  // namespace windfall
}  // namespace esphome
