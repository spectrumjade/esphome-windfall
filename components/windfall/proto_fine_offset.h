#pragma once
// Windfall: Fine Offset protocol adapter (Ecowitt, Ambient Weather, Froggit, Misol, ...).
//
// Wraps the vendored decoder FineOffsetDecoder.h / .cpp (universal-weather-node
// by Gerhard Massenbichler, MIT; see NOTICE) and maps its FoFrame to a Reading.
// Plain C++ (host-tested).
#include "wf_protocol.h"

struct FoFrame;

namespace esphome {
namespace windfall {

// Decode option bits of the Fine Offset protocol (Protocol::decode `options`).
// The 0x24 family (WH24 / WH65 / WS69) exists in two scalings that cannot be
// told apart on the air; the default is WH65 / WS69.
constexpr uint32_t FO_OPT_WH24_UNITS = 1u << 0;

class FineOffsetProtocol : public Protocol {
 public:
  const char *name() const override { return "fine_offset"; }
  bool decode(const uint8_t *data, size_t len, Reading &out, uint32_t options) const override;
  uint32_t nominal_interval_ms(uint8_t kind) const override;
  uint32_t fixed_interval_ms(uint8_t kind) const override;
  void format_id(uint8_t kind, uint32_t id, char *buf, size_t len) const override;
  float convert_rain(uint8_t kind, float default_mm, uint32_t options) const override;

  // FoFrame -> Reading (public for the unit tests). false: a frame without
  // sensor values (the radio-clock time of a WH31 with a time receiver).
  static bool map_frame(const FoFrame &f, Reading &out);
};

}  // namespace windfall
}  // namespace esphome
