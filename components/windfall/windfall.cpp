#include "windfall.h"
#include "windfall_station.h"

#include "esphome/core/hal.h"
#include "esphome/core/log.h"

#ifdef WINDFALL_PROTOCOL_FINE_OFFSET
#include "proto_fine_offset.h"
#endif

#include <cinttypes>
#include <cmath>
#include <cstdio>
#include <cstring>

namespace esphome {
namespace windfall {

static const char *const TAG = "windfall";

Windfall::Windfall() {
#ifdef WINDFALL_PROTOCOL_FINE_OFFSET
  static FineOffsetProtocol fine_offset;
  this->protocols_.push_back(&fine_offset);
#endif
}

int Windfall::protocol_index(const char *name) const {
  for (size_t i = 0; i < this->protocols_.size(); i++)
    if (strcmp(this->protocols_[i]->name(), name) == 0)
      return (int) i;
  return -1;
}

void Windfall::setup() {
  const uint32_t now = millis();
  for (WindfallStation *s : this->stations_) {
    if (!s->setup(now)) {
      ESP_LOGE(TAG, "Station '%s': protocol not enabled", s->key());
      this->mark_failed();
      return;
    }
  }
  this->radio_->register_listener(this);
  this->set_interval(1000, [this]() { this->tick_(); });
}

void Windfall::dump_config() {
  ESP_LOGCONFIG(TAG, "Windfall:");
#if defined(WINDFALL_RADIO_SX126X)
  ESP_LOGCONFIG(TAG, "  Radio: sx126x");
#else
  ESP_LOGCONFIG(TAG, "  Radio: sx127x");
#endif
  for (const Protocol *p : this->protocols_)
    ESP_LOGCONFIG(TAG, "  Protocol: %s", p->name());
  ESP_LOGCONFIG(TAG, "  Dump raw packets: %s", YESNO(this->dump_raw_));
  if (this->stations_.empty()) {
    ESP_LOGCONFIG(TAG, "  No stations: discovery mode (decoded sensors are logged at INFO level)");
  }
  for (WindfallStation *s : this->stations_)
    s->dump_config();
}

bool Windfall::bound_elsewhere(const WindfallStation *self, uint8_t protocol, uint8_t kind, uint32_t id) const {
  for (const WindfallStation *s : this->stations_) {
    if (s == self || !s->has_bound() || s->protocol_index() != protocol)
      continue;
    if (s->bound_id() == id && this->protocols_[protocol]->same_kind(s->kind(), kind))
      return true;
  }
  return false;
}

void Windfall::handle_packet(const uint8_t *data, size_t len, float rssi) {
  const uint32_t now = millis();
  this->packets_++;
  if (this->dump_raw_) {
    char hex[2 * 64 + 1];
    const size_t n = len < 64 ? len : 64;
    for (size_t i = 0; i < n; i++)
      snprintf(hex + 2 * i, 3, "%02X", data[i]);
    hex[2 * n] = '\0';
    char rs[16];
    ESP_LOGI(TAG, "Raw packet, %u bytes, RSSI %s: %s%s", (unsigned) len, format_rssi(rssi, rs, sizeof(rs)), hex,
             len > n ? "..." : "");
  }
  for (size_t i = 0; i < this->protocols_.size(); i++) {
    const Protocol *p = this->protocols_[i];
    Reading r;
    if (!p->decode(data, len, r, 0))
      continue;
    r.rssi = rssi;
    this->decoded_++;
    SeenSensor *seen = this->table_.observe((uint8_t) i, r, now);
    WindfallStation *station = this->match_((uint8_t) i, r, *seen, rssi);
    if (station == nullptr) {
      this->log_unmatched_((uint8_t) i, r, *seen, now);
      return;
    }
    if (station->decode_options() != 0) {
      Reading again;
      if (p->decode(data, len, again, station->decode_options())) {
        again.rssi = rssi;
        r = again;
      }
    }
    station->handle_reading(r, *seen, now);
    return;
  }
  if (this->dump_raw_)
    ESP_LOGI(TAG, "  (not decoded by any enabled protocol)");
}

WindfallStation *Windfall::match_(uint8_t protocol, const Reading &r, const SeenSensor &seen, float rssi) {
  const Protocol *p = this->protocols_[protocol];
  WindfallStation *match = nullptr;
  // stations bound to this radio ID first
  for (WindfallStation *s : this->stations_) {
    if (s->protocol_index() == protocol && s->has_bound() && s->bound_id() == r.id && p->same_kind(s->kind(), r.kind)) {
      match = s;
      break;
    }
  }
  // then a model-only station of this kind, unless the ID belongs to another station
  if (match == nullptr) {
    for (WindfallStation *s : this->stations_) {
      if (!s->model_only() || s->protocol_index() != protocol || !p->same_kind(s->kind(), r.kind))
        continue;
      if (this->bound_elsewhere(s, protocol, r.kind, r.id))
        continue;
      // a new ID for a model-only station (first binding or an ID change):
      // wait for a second frame (noise guard)
      if ((!s->has_bound() || s->bound_id() != r.id) && seen.frames < 2)
        return nullptr;
      match = s;
      break;
    }
  }
  if (match != nullptr && !std::isnan(match->min_rssi()) && rssi < match->min_rssi()) {
    ESP_LOGD(TAG, "Station '%s': frame at %.1f dBm below min_rssi %.0f dBm, ignored", match->key(), rssi,
             match->min_rssi());
    return nullptr;
  }
  return match;
}

const char *format_rssi(float rssi, char *buf, size_t len) {
  if (std::isnan(rssi))
    snprintf(buf, len, "unknown");
  else
    snprintf(buf, len, "%.1f dBm", rssi);
  return buf;
}

void format_values(const Reading &r, char *buf, size_t len) {
  size_t pos = 0;
  buf[0] = '\0';
  auto add = [&](const char *fmt, auto... args) {
    if (pos >= len)
      return;
    const int n = snprintf(buf + pos, len - pos, fmt, args...);
    if (n > 0)
      pos += (size_t) n;
  };
  for (uint8_t m = 0; m < M_COUNT; m++) {
    if (!r.has((Measurement) m))
      continue;
    const float v = r.get((Measurement) m);
    const int decimals = (v == (float) (int) v) ? 0 : (m == M_RAIN_TOTAL || m >= M_BATTERY_VOLTAGE) ? 2 : 1;
    add("%s%s %.*f %s", pos ? ", " : "", measurement_key((Measurement) m), decimals, v,
        measurement_unit((Measurement) m));
  }
  if (r.battery_low != Flag::UNKNOWN)
    add("%sbattery %s", pos ? ", " : "", r.battery_low == Flag::ON ? "LOW" : "ok");
  if (r.leak != Flag::UNKNOWN)
    add("%sleak %s", pos ? ", " : "", r.leak == Flag::ON ? "YES" : "no");
}

void Windfall::log_unmatched_(uint8_t protocol, const Reading &r, SeenSensor &seen, uint32_t now) {
  // A sensor is announced only after 2 valid frames with the same protocol,
  // kind and ID (a single frame may be noise), then at most once per interval.
  if (seen.frames < 2)
    return;
  if (seen.logged && now - seen.last_log_ms < this->discovery_interval_ms_)
    return;
  seen.logged = true;
  seen.last_log_ms = now;
  const Protocol *p = this->protocols_[protocol];
  char id[16], values[384], channel[24] = "", rs[16];
  format_rssi(r.rssi, rs, sizeof(rs));
  p->format_id(r.kind, r.id, id, sizeof(id));
  format_values(r, values, sizeof(values));
  if (r.channel)
    snprintf(channel, sizeof(channel), ", channel %u", r.channel);
  if (!this->stations_.empty()) {
    ESP_LOGD(TAG, "Unassigned %s %s, ID %s%s, RSSI %s: %s", p->name(), r.model, id, channel, rs, values);
    return;
  }
  char lower_id[16];
  snprintf(lower_id, sizeof(lower_id), "%s", id + 2);
  for (char *c = lower_id; *c; c++)
    if (*c >= 'A' && *c <= 'Z')
      *c = (char) (*c - 'A' + 'a');
  char model[16];
  snprintf(model, sizeof(model), "%s", r.model);
  for (char *c = model; *c; c++)
    if (*c >= 'A' && *c <= 'Z')
      *c = (char) (*c - 'A' + 'a');
  ESP_LOGI(TAG,
           "Found %s %s, ID %s%s, RSSI %s (%" PRIu32 " frames): %s\n"
           "  Add to windfall: stations:\n"
           "    - id: %s_%s\n"
           "      protocol: %s\n"
           "      model: %s\n"
           "      station_id: %s",
           p->name(), r.model, id, channel, rs, seen.frames, values, model, lower_id, p->name(), r.model, id);
}

void Windfall::tick_() {
  const uint32_t now = millis();
  this->table_.expire(now);
  for (WindfallStation *s : this->stations_)
    s->tick(now);
}

}  // namespace windfall
}  // namespace esphome
