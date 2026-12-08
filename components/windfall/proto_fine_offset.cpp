// Fine Offset adapter: compiled only with `protocols: [fine_offset]` (the default),
// see FILTER_SOURCE_FILES in __init__.py and WINDFALL_PROTOCOL_FINE_OFFSET.
#include "proto_fine_offset.h"
#include "FineOffsetDecoder.h"

#include <cmath>
#include <cstdio>

namespace esphome {
namespace windfall {

bool FineOffsetProtocol::decode(const uint8_t *data, size_t len, Reading &out, uint32_t options) const {
  FoFrame f;
  if (!foDecode(data, len, f, (options & FO_OPT_WH24_UNITS) != 0))
    return false;
  return map_frame(f, out);
}

bool FineOffsetProtocol::map_frame(const FoFrame &f, Reading &out) {
  if (f.hasClock)
    return false;  // radio-clock time (family 0x52): no sensor values
  Reading r;
  r.protocol = "fine_offset";
  r.kind = f.family;
  r.model = f.model;
  r.id = f.id;
  r.channel = f.channel;
  if (f.hasTemp)
    r.set(M_TEMPERATURE, f.tempC);
  if (f.hasHumidity)
    r.set(M_HUMIDITY, f.humidity);
  if (f.hasPressure)
    r.set(M_PRESSURE, f.pressureHpa);
  if (f.hasWind) {
    r.set(M_WIND_SPEED, f.windAvgMs);
    r.set(M_WIND_GUST, f.windGustMs);
    r.set(M_WIND_DIRECTION, f.windDirDeg);
  }
  if (f.hasRain)
    r.set(M_RAIN_TOTAL, f.rainMm);
  if (f.hasUv)
    r.set(M_UV_INDEX, f.uvIndex);
  if (f.hasLight)
    r.set(M_ILLUMINANCE, f.lightLux);
  if (f.batteryMv > 0 && !f.extPower)
    r.set(M_BATTERY_VOLTAGE, f.batteryMv / 1000.0f);
  if (f.hasSupercap)
    r.set(M_SUPERCAP_VOLTAGE, f.supercapV);
  if (f.hasPm1)
    r.set(M_PM1, f.pm1);
  if (f.hasPm25)
    r.set(M_PM2_5, f.pm25);
  if (f.hasPm4)
    r.set(M_PM4, f.pm4);
  if (f.hasPm10)
    r.set(M_PM10, f.pm10);
  if (f.hasCo2)
    r.set(M_CO2, f.co2Ppm);
  if (f.hasMoisture)
    r.set(M_SOIL_MOISTURE, f.moisture);
  if (f.hasLeafWetness)
    r.set(M_LEAF_WETNESS, f.leafWetnessPct);
  if (f.hasConductivity)
    r.set(M_CONDUCTIVITY, f.conductivityUsCm);
  if (f.hasDistance)
    r.set(M_DISTANCE, f.distanceMm);
  if (f.hasLightning) {
    r.set(M_LIGHTNING_COUNT, f.lightningCount);
    if (f.stormDistanceKm != FO_LIGHTNING_NO_DISTANCE)
      r.set(M_LIGHTNING_DISTANCE, f.stormDistanceKm);
  }
  // The WH52's battery field is not decoded upstream (FoFrame keeps its default "ok").
  if (f.batteryKnown && f.family != FO_FAMILY_WH52)
    r.battery_low = f.batteryOk ? Flag::OFF : Flag::ON;
  if (f.hasLeak)
    r.leak = f.leak ? Flag::ON : Flag::OFF;
  out = r;
  return true;
}

// Nominal send intervals: upstream rfNominalIntervalMs() (universal-weather-node,
// src/rf_sensors_data.cpp; the Ecowitt wiki's transmission intervals).
uint32_t FineOffsetProtocol::nominal_interval_ms(uint8_t kind) const {
  switch (kind) {
    case FO_FAMILY_WS80:
      return 4750;
    case FO_FAMILY_WS90:
      return 8800;
    case FO_FAMILY_WH65:
      return 16000;
    case FO_FAMILY_WS68:
      return 16500;
    case FO_FAMILY_WH40:
      return 49000;
    case FO_FAMILY_WH31:
    case FO_FAMILY_WH31B:
      return 61000;
    case FO_FAMILY_WH25:
    case FO_FAMILY_WH32:
      return 64000;
    case FO_FAMILY_WH51:
    case FO_FAMILY_WH52:
      return 70000;
    case FO_FAMILY_WN34:
    case FO_FAMILY_WN38:
      return 77000;
    case FO_FAMILY_WH57:
      return 79000;
    case FO_FAMILY_WN35:
      return 79500;
    case FO_FAMILY_WH55:
      return 60000;
    case FO_FAMILY_LDS01:
      return 80000;
    case FO_FAMILY_WH41:
    case FO_FAMILY_WH0290:
    case FO_FAMILY_WH43:
    case FO_FAMILY_WH45:
    case FO_FAMILY_WH46:
      return 600000;  // on battery (60 s on USB)
    default:
      return 0;
  }
}

// Upstream rfFixedIntervalMs() / rfSendsOnChange(): the air quality sensors'
// interval depends on the power supply; these send extra packets on a change.
uint32_t FineOffsetProtocol::fixed_interval_ms(uint8_t kind) const {
  switch (kind) {
    case FO_FAMILY_WH41:
    case FO_FAMILY_WH0290:
    case FO_FAMILY_WH43:
    case FO_FAMILY_WH45:
    case FO_FAMILY_WH46:
    case FO_FAMILY_WN35:
    case FO_FAMILY_LDS01:
    case FO_FAMILY_WH51:
    case FO_FAMILY_WH52:
    case FO_FAMILY_WH57:
    case FO_FAMILY_WS85:
    case FO_FAMILY_WS90:
      return 0;
    default:
      return this->nominal_interval_ms(kind);
  }
}

float FineOffsetProtocol::convert_rain(uint8_t kind, float default_mm, uint32_t options) const {
  // 0x24 family: 0.254 mm per count by default, 0.3 mm with WH24 units
  if (kind == FO_FAMILY_WH65 && (options & FO_OPT_WH24_UNITS) && !std::isnan(default_mm))
    return default_mm / 0.254f * 0.3f;
  return default_mm;
}

void FineOffsetProtocol::format_id(uint8_t kind, uint32_t id, char *buf, size_t len) const {
  switch (kind) {
    // 8-bit IDs (the Ecowitt app shows them as two hex digits)
    case FO_FAMILY_WH65:
    case FO_FAMILY_WH31:
    case FO_FAMILY_WH31B:
    case FO_FAMILY_WH25:
    case FO_FAMILY_WH32:
    case FO_FAMILY_WH41:
    case FO_FAMILY_WH0290:
      snprintf(buf, len, "0x%02X", (unsigned) id);
      break;
    default:
      snprintf(buf, len, "0x%06X", (unsigned) id);
      break;
  }
}

}  // namespace windfall
}  // namespace esphome
