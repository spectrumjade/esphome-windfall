#pragma once
// Windfall: a radio protocol decoder (protocol-neutral interface).
//
// A protocol turns the bytes of one received packet into a Reading and knows,
// per sensor kind, how often such a sensor sends. Every protocol enabled in
// `windfall: protocols:` is offered each packet in turn; the first that decodes
// it wins. Protocols that need other radio settings (e.g. frequency hopping)
// would need their own receive path and are not covered by this interface yet.
//
// Plain C++ (host-tested).
#include "wf_reading.h"

namespace esphome {
namespace windfall {

class Protocol {
 public:
  virtual ~Protocol() = default;
  // The name used in YAML (`protocol: fine_offset`) and in logs.
  virtual const char *name() const = 0;
  // Decodes one packet. `options` are per-station decode options (bit field,
  // protocol specific; 0 = defaults). Returns false for anything that is not a
  // valid frame of this protocol.
  virtual bool decode(const uint8_t *data, size_t len, Reading &out, uint32_t options) const = 0;
  // Sensors of the same kind can replace each other (battery change, new ID).
  virtual bool same_kind(uint8_t kind_a, uint8_t kind_b) const { return kind_a == kind_b; }
  // The nominal send interval of a kind (ms), 0 = unknown.
  virtual uint32_t nominal_interval_ms(uint8_t kind) const = 0;
  // The interval when a sensor of this kind always sends at it (no extra packets
  // on a change, no interval depending on the power supply), else 0. Used by the
  // ID collision detector.
  virtual uint32_t fixed_interval_ms(uint8_t kind) const = 0;
  // The sensor table keeps rain counters decoded with options 0; a station with
  // other decode options converts them (Fine Offset: WH24 vs. WH65 rain step).
  virtual float convert_rain(uint8_t /*kind*/, float default_mm, uint32_t /*options*/) const { return default_mm; }
  // Formats a radio ID the way `station_id:` takes it ("0x5A", "0x0A003B").
  virtual void format_id(uint8_t kind, uint32_t id, char *buf, size_t len) const;
};

// Freshness window of a kind: 2.5 x its nominal interval, at least 5 minutes.
constexpr uint32_t MIN_FRESH_MS = 5UL * 60UL * 1000UL;
inline uint32_t fresh_ms_for(uint32_t nominal_ms) {
  const uint32_t k = nominal_ms * 5 / 2;
  return k > MIN_FRESH_MS ? k : MIN_FRESH_MS;
}

}  // namespace windfall
}  // namespace esphome
