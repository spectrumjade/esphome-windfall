#include "wf_protocol.h"
#include "wf_reading.h"

#include <cstdio>

namespace esphome {
namespace windfall {

const char *measurement_key(Measurement m) {
  switch (m) {
    case M_TEMPERATURE:
      return "temperature";
    case M_HUMIDITY:
      return "humidity";
    case M_PRESSURE:
      return "pressure";
    case M_WIND_SPEED:
      return "wind_speed";
    case M_WIND_GUST:
      return "wind_gust";
    case M_WIND_DIRECTION:
      return "wind_direction";
    case M_RAIN_TOTAL:
      return "rain_total";
    case M_UV_INDEX:
      return "uv_index";
    case M_ILLUMINANCE:
      return "illuminance";
    case M_BATTERY_VOLTAGE:
      return "battery_voltage";
    case M_SUPERCAP_VOLTAGE:
      return "supercap_voltage";
    case M_PM1:
      return "pm_1_0";
    case M_PM2_5:
      return "pm_2_5";
    case M_PM4:
      return "pm_4_0";
    case M_PM10:
      return "pm_10_0";
    case M_CO2:
      return "co2";
    case M_SOIL_MOISTURE:
      return "soil_moisture";
    case M_LEAF_WETNESS:
      return "leaf_wetness";
    case M_CONDUCTIVITY:
      return "conductivity";
    case M_DISTANCE:
      return "distance";
    case M_LIGHTNING_COUNT:
      return "lightning_count";
    case M_LIGHTNING_DISTANCE:
      return "lightning_distance";
    default:
      return "?";
  }
}

const char *measurement_unit(Measurement m) {
  switch (m) {
    case M_TEMPERATURE:
      return "°C";
    case M_HUMIDITY:
    case M_SOIL_MOISTURE:
    case M_LEAF_WETNESS:
      return "%";
    case M_PRESSURE:
      return "hPa";
    case M_WIND_SPEED:
    case M_WIND_GUST:
      return "m/s";
    case M_WIND_DIRECTION:
      return "°";
    case M_RAIN_TOTAL:
    case M_DISTANCE:
      return "mm";
    case M_ILLUMINANCE:
      return "lx";
    case M_BATTERY_VOLTAGE:
    case M_SUPERCAP_VOLTAGE:
      return "V";
    case M_PM1:
    case M_PM2_5:
    case M_PM4:
    case M_PM10:
      return "µg/m³";
    case M_CO2:
      return "ppm";
    case M_CONDUCTIVITY:
      return "µS/cm";
    case M_LIGHTNING_DISTANCE:
      return "km";
    default:
      return "";
  }
}

void Protocol::format_id(uint8_t /*kind*/, uint32_t id, char *buf, size_t len) const {
  snprintf(buf, len, id <= 0xFF ? "0x%02X" : "0x%06X", (unsigned) id);
}

}  // namespace windfall
}  // namespace esphome
