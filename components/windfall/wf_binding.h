#pragma once
// Windfall: binding a station (logical sensor) to a radio ID.
//  - the saved learned-ID record and the boot rules (YAML vs. saved ID),
//  - the replacement candidate after a battery change (port of upstream
//    rfReplaceCandidate(), universal-weather-node src/rf_sensors_data.cpp).
// Plain C++ (host-tested).
#include "wf_sensor_table.h"

#include <functional>

namespace esphome {
namespace windfall {

class Protocol;

constexpr uint32_t NO_ID = 0xFFFFFFFFUL;  // no station_id in YAML (radio IDs are at most 24 bit)

// Saved per station (ESPHome preferences / NVS), written on adoption.
struct SavedBinding {
  uint32_t magic = 0;                     // SAVED_BINDING_MAGIC = valid record
  uint32_t learned_id = NO_ID;            // the adopted radio ID
  uint32_t yaml_id_at_adoption = NO_ID;   // station_id in the YAML when it was adopted (NO_ID = model-only)
  float rain_offset = 0.0f;               // added to the sensor's rain counter
};
constexpr uint32_t SAVED_BINDING_MAGIC = 0x57460001UL;  // "WF", version 1

enum class BootDecision : uint8_t {
  USE_YAML,          // nothing saved: the YAML station_id (or model-only)
  USE_LEARNED,       // saved, and the YAML already names it (or model-only): silently
  USE_LEARNED_WARN,  // saved, YAML unchanged since the adoption: use it and warn (update the YAML)
  YAML_WINS,         // saved, but the YAML names another ID: the user changed it, clear the record
};

BootDecision decide_boot_binding(uint32_t yaml_id, const SavedBinding *saved);

// What a station asks when it looks for its replacement.
struct CandidateQuery {
  const Protocol *protocol = nullptr;
  uint8_t protocol_index = 0;
  uint8_t kind = 0;
  bool has_bound = false;
  uint32_t bound_id = 0;
  uint32_t last_ms = 0;   // the station's last packet (boot time if never heard)
  uint32_t fresh_ms = 0;  // its freshness window
  uint32_t now = 0;
};

// True when the station is silent: no packet within its freshness window.
inline bool station_silent(const CandidateQuery &q) { return q.now - q.last_ms > q.fresh_ms; }

// Collects the replacement candidates of a silent station: same protocol and
// kind, not its current ID, not bound to another station (bound_elsewhere),
// at least 2 valid frames, heard within the freshness window, and first heard
// after the station's last packet (one already heard while the station still
// spoke is a neighbour). Returns how many there are (0 while the station is
// not silent); up to `max` of them are written to `out`.
size_t find_replacement_candidates(const SensorTable &table, const CandidateQuery &q,
                                   const std::function<bool(const SeenSensor &)> &bound_elsewhere,
                                   const SeenSensor **out, size_t max);

}  // namespace windfall
}  // namespace esphome
