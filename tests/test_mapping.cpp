// FoFrame -> Reading mapping of the Fine Offset adapter, intervals and ID format.
#include "FineOffsetDecoder.h"
#include "check.h"
#include "proto_fine_offset.h"

#include <cstring>

using namespace esphome::windfall;

static void seal(uint8_t *b, size_t n) {
  b[n - 2] = foCrc8(b, n - 2);
  b[n - 1] = foSum8(b, n - 1);
}

static size_t hex(const char *h, uint8_t *out) {
  size_t n = 0;
  for (; *h; h++) {
    if (*h == ' ')
      continue;
    int v = *h <= '9' ? *h - '0' : (*h | 0x20) - 'a' + 10;
    if (n % 2 == 0)
      out[n / 2] = (uint8_t) (v << 4);
    else
      out[n / 2] |= (uint8_t) v;
    n++;
  }
  return n / 2;
}

static bool decode_hex(const FineOffsetProtocol &p, const char *h, Reading &r, uint32_t options = 0) {
  uint8_t buf[FO_MAX_FRAME_LEN];
  for (size_t i = 0; i < sizeof(buf); i++)
    buf[i] = (uint8_t) (0x5A ^ (i * 37));
  hex(h, buf);
  return p.decode(buf, sizeof(buf), r, options);
}

int main() {
  FineOffsetProtocol p;
  Reading r;
  CHECK(!strcmp(p.name(), "fine_offset"));

  // ---- WH65 (WS-2000 outdoor array) ----
  uint8_t wh65[17] = {0x24, 0x5A, 0x0E, 0x82, 0x65, 55, 24, 5, 0x04, 0xD2, 0x05, 0x14, 0x01, 0xE2, 0x40, 0, 0};
  seal(wh65, sizeof(wh65));
  CHECK(p.decode(wh65, sizeof(wh65), r, 0));
  CHECK(!strcmp(r.protocol, "fine_offset") && r.kind == 0x24 && r.id == 0x5A && !strcmp(r.model, "WH65"));
  CHECK(near(r.get(M_TEMPERATURE), 21.3f) && r.get(M_HUMIDITY) == 55.0f);
  CHECK(near(r.get(M_WIND_SPEED), 1.53f) && near(r.get(M_WIND_GUST), 2.55f) && r.get(M_WIND_DIRECTION) == 270.0f);
  CHECK(near(r.get(M_RAIN_TOTAL), 313.436f, 0.01f) && r.get(M_UV_INDEX) == 3.0f);
  CHECK(near(r.get(M_ILLUMINANCE), 12345.6f, 0.05f));
  CHECK(r.battery_low == Flag::OFF && r.leak == Flag::UNKNOWN);
  CHECK(!r.has(M_PRESSURE) && !r.has(M_BATTERY_VOLTAGE) && !r.has(M_PM2_5) && std::isnan(r.rssi));
  // WH24 units through the decode option
  CHECK(p.decode(wh65, sizeof(wh65), r, FO_OPT_WH24_UNITS) && !strcmp(r.model, "WH24"));
  CHECK(near(r.get(M_RAIN_TOTAL), 370.2f, 0.01f) && near(r.get(M_WIND_SPEED), 3.36f));
  // the station converts a table counter decoded with WH65 units
  CHECK(near(p.convert_rain(0x24, 313.436f, FO_OPT_WH24_UNITS), 370.2f, 0.01f));
  CHECK(p.convert_rain(0x24, 313.436f, 0) == 313.436f && p.convert_rain(0x90, 5.0f, FO_OPT_WH24_UNITS) == 5.0f);
  // invalid markers: only rain left, battery low
  uint8_t inv[17];
  memcpy(inv, wh65, sizeof(inv));
  inv[3] = 0x80 | 0x10 | 0x08 | 0x07; inv[4] = 0xff; inv[2] = 0xff; inv[6] = 0xff; inv[5] = 0xff;
  inv[10] = inv[11] = 0xff; inv[12] = inv[13] = inv[14] = 0xff;
  seal(inv, sizeof(inv));
  CHECK(p.decode(inv, sizeof(inv), r, 0) && r.battery_low == Flag::ON);
  CHECK(!r.has(M_TEMPERATURE) && !r.has(M_HUMIDITY) && !r.has(M_WIND_SPEED) && !r.has(M_WIND_DIRECTION));
  CHECK(!r.has(M_UV_INDEX) && !r.has(M_ILLUMINANCE) && r.has(M_RAIN_TOTAL));

  // ---- WH32B (WS-2000 indoor sensor) ----
  uint8_t wh32b[8] = {0xEC, 0x32, 0x72, 45, 0x27, 0x8B, 0, 0};
  wh32b[6] = foSum8(wh32b, 6);
  CHECK(p.decode(wh32b, sizeof(wh32b), r, 0));
  CHECK(r.kind == FO_FAMILY_WH25 && r.id == 0x3C && !strcmp(r.model, "WN32P"));
  CHECK(near(r.get(M_TEMPERATURE), 22.6f) && r.get(M_HUMIDITY) == 45.0f && near(r.get(M_PRESSURE), 1012.3f, 0.01f));
  CHECK(!r.has(M_RAIN_TOTAL) && r.battery_low == Flag::OFF);

  // ---- WS90: battery voltage, super capacitor, rain 0.1 mm ----
  CHECK(decode_hex(p, "900181A20000A089C25908F00C003FFFB4E50F01965D0A4F943737F3FDA315D9", r));
  CHECK(r.kind == 0x90 && r.id == 0x0181A2 && near(r.get(M_BATTERY_VOLTAGE), 3.2f) && near(r.get(M_SUPERCAP_VOLTAGE), 2.9f));
  CHECK(near(r.get(M_RAIN_TOTAL), 40.6f, 0.05f) && r.get(M_WIND_DIRECTION) == 240.0f && r.battery_low == Flag::OFF);

  // ---- WH31: channel; WH45 air quality; WH55 leak; WH57 lightning; WH52 battery unknown; LDS01 ----
  CHECK(decode_hex(p, "30DBB2812970D7", r) && r.channel == 4 && r.id == 0xDB && r.kind == 0x30);
  CHECK(decode_hex(p, "4500394902662B4014801B0201B0FC", r) && r.get(M_CO2) == 513.0f && r.has(M_PM2_5) && r.has(M_PM10));
  CHECK(!r.has(M_PM1));
  CHECK(decode_hex(p, "5510cf5503010bfe1eb418", r) && r.leak == Flag::ON && r.channel == 2);
  CHECK(decode_hex(p, "5510cf5503029abe503610", r) && r.leak == Flag::OFF);
  CHECK(decode_hex(p, "57413CFF033F5968D6", r) && r.get(M_LIGHTNING_COUNT) == 89.0f && !r.has(M_LIGHTNING_DISTANCE));
  CHECK(decode_hex(p, "5781 05c8 0581 01df 0b", r) && r.get(M_LIGHTNING_DISTANCE) == 1.0f);
  CHECK(decode_hex(p, "a2005d8d026f5b166040562668459358805e7b2941088471", r) && r.battery_low == Flag::UNKNOWN);
  CHECK(r.get(M_SOIL_MOISTURE) == 91.0f && near(r.get(M_CONDUCTIVITY), 643.4f, 0.1f));
  CHECK(decode_hex(p, "548028018C6401F04000001015CA502566220A", r) && r.get(M_DISTANCE) == 496.0f);
  CHECK(r.battery_low == Flag::UNKNOWN);
  // WS90 on external power (battery 0 V): no voltage, not low
  uint8_t ws90[32];
  hex("900181A20000A089C25908F00C003FFFB4E50F01965D0A4F943737F3FDA315D9", ws90);
  ws90[6] = 0;
  seal(ws90, 32);
  CHECK(p.decode(ws90, 32, r, 0) && !r.has(M_BATTERY_VOLTAGE) && r.battery_low == Flag::OFF);
  // radio-clock time frame: no sensor values, not a reading
  CHECK(!decode_hex(p, "52801226112313432103B8", r));
  // noise
  uint8_t noise[32] = {0x11, 0x22, 0x33};
  CHECK(!p.decode(noise, sizeof(noise), r, 0));

  // ---- intervals and freshness ----
  CHECK(p.nominal_interval_ms(0x24) == 16000 && p.fixed_interval_ms(0x24) == 16000);
  CHECK(p.nominal_interval_ms(FO_FAMILY_WH25) == 64000 && p.fixed_interval_ms(FO_FAMILY_WH25) == 64000);
  CHECK(p.fixed_interval_ms(0x90) == 0 && p.fixed_interval_ms(0x45) == 0 && p.nominal_interval_ms(0x45) == 600000);
  CHECK(fresh_ms_for(16000) == 300000 && fresh_ms_for(600000) == 1500000 && fresh_ms_for(0) == 300000);
  CHECK(p.same_kind(0x24, 0x24) && !p.same_kind(0x24, 0x25));

  // ---- ID format (what station_id takes) ----
  char buf[16];
  p.format_id(0x24, 0x5A, buf, sizeof(buf));
  CHECK(!strcmp(buf, "0x5A"));
  p.format_id(FO_FAMILY_WH25, 0x3C, buf, sizeof(buf));
  CHECK(!strcmp(buf, "0x3C"));
  p.format_id(0x90, 0x0181A2, buf, sizeof(buf));
  CHECK(!strcmp(buf, "0x0181A2"));
  CHECK(!strcmp(measurement_key(M_RAIN_TOTAL), "rain_total") && !strcmp(measurement_unit(M_RAIN_TOTAL), "mm"));
  return test_result("test_mapping");
}
