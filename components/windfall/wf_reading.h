#pragma once
// Windfall: the protocol-neutral reading of one received frame.
//
// Plain C++ (no ESPHome, no Arduino): compiled into the component and into the
// host unit tests (tests/).
#include <cmath>
#include <cstddef>
#include <cstdint>

namespace esphome {
namespace windfall {

// Numeric measurements a protocol may report. Units are metric / SI as published
// to Home Assistant (which converts for display).
enum Measurement : uint8_t {
  M_TEMPERATURE = 0,     // degC
  M_HUMIDITY,            // %
  M_PRESSURE,            // hPa (station pressure)
  M_WIND_SPEED,          // m/s (average)
  M_WIND_GUST,           // m/s
  M_WIND_DIRECTION,      // degrees, 0 = north
  M_RAIN_TOTAL,          // mm: the sensor's own running counter (the station adds its offset)
  M_UV_INDEX,            // UV index
  M_ILLUMINANCE,         // lx
  M_BATTERY_VOLTAGE,     // V
  M_SUPERCAP_VOLTAGE,    // V (WS85 / WS90 solar super capacitor)
  M_PM1,                 // ug/m3
  M_PM2_5,               // ug/m3
  M_PM4,                 // ug/m3
  M_PM10,                // ug/m3
  M_CO2,                 // ppm
  M_SOIL_MOISTURE,       // %
  M_LEAF_WETNESS,        // %
  M_CONDUCTIVITY,        // uS/cm
  M_DISTANCE,            // mm
  M_LIGHTNING_COUNT,     // the sensor's strike counter (wraps)
  M_LIGHTNING_DISTANCE,  // km
  M_COUNT
};

// Tri-state flags (battery low, leak): unknown / false / true.
enum class Flag : int8_t { UNKNOWN = -1, OFF = 0, ON = 1 };

struct Reading {
  const char *protocol = "";  // Protocol::name()
  uint8_t kind = 0;           // protocol-specific "kind" (Fine Offset: family code); same kind = interchangeable
  const char *model = "";     // model name as decoded (static string)
  uint32_t id = 0;            // radio ID as the sensor sends it (what `station_id:` takes)
  uint8_t channel = 0;        // 0 = the sensor has no channel
  float rssi = NAN;           // dBm, set by the hub
  float values[M_COUNT];      // NAN = not in this frame
  Flag battery_low = Flag::UNKNOWN;
  Flag leak = Flag::UNKNOWN;

  Reading() { this->clear_values(); }
  void clear_values() {
    for (float &v : this->values)
      v = NAN;
    this->battery_low = Flag::UNKNOWN;
    this->leak = Flag::UNKNOWN;
  }
  bool has(Measurement m) const { return !std::isnan(this->values[m]); }
  float get(Measurement m) const { return this->values[m]; }
  void set(Measurement m, float v) { this->values[m] = v; }
};

// Short names of the measurements (logs and YAML keys).
const char *measurement_key(Measurement m);
const char *measurement_unit(Measurement m);

}  // namespace windfall
}  // namespace esphome
