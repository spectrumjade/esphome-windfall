#include "windfall_station.h"
#include "windfall.h"

#include "esphome/core/hal.h"
#include "esphome/core/helpers.h"
#include "esphome/core/log.h"

#include <cinttypes>
#include <cstdio>
#include <string>

namespace esphome {
namespace windfall {

static const char *const TAG = "windfall.station";

void WindfallStation::fmt_id_(uint32_t id, char *buf, size_t len) const {
  if (id == NO_ID || this->protocol_ == nullptr) {
    snprintf(buf, len, "none");
    return;
  }
  this->protocol_->format_id(this->kind_, id, buf, len);
}

bool WindfallStation::setup(uint32_t now) {
  const int idx = this->hub_->protocol_index(this->protocol_name_);
  if (idx < 0)
    return false;
  this->protocol_index_ = (uint8_t) idx;
  this->protocol_ = this->hub_->protocol(this->protocol_index_);
  this->fresh_ms_ = fresh_ms_for(this->protocol_->nominal_interval_ms(this->kind_));
  this->fixed_interval_ms_ = this->protocol_->fixed_interval_ms(this->kind_);
  this->boot_ms_ = now;

  // Saved learned ID (key from the station's YAML id)
  const std::string pref_name = std::string("windfall_station_") + this->key_;
  this->pref_ = global_preferences->make_preference<SavedBinding>(fnv1_hash(pref_name));
  SavedBinding saved;
  const bool loaded = this->pref_.load(&saved) && saved.magic == SAVED_BINDING_MAGIC;
  char yaml[16], learned[16], at[16];
  this->fmt_id_(this->yaml_id_, yaml, sizeof(yaml));
  this->fmt_id_(saved.learned_id, learned, sizeof(learned));
  this->fmt_id_(saved.yaml_id_at_adoption, at, sizeof(at));

  switch (decide_boot_binding(this->yaml_id_, loaded ? &saved : nullptr)) {
    case BootDecision::USE_YAML:
      this->has_bound_ = this->yaml_id_ != NO_ID;
      this->bound_id_ = this->yaml_id_;
      break;
    case BootDecision::USE_LEARNED:
      this->record_ = saved;
      this->has_record_ = true;
      this->has_bound_ = true;
      this->bound_id_ = saved.learned_id;
      this->rain_.set_offset(saved.rain_offset);
      break;
    case BootDecision::USE_LEARNED_WARN:
      this->record_ = saved;
      this->has_record_ = true;
      this->has_bound_ = true;
      this->bound_id_ = saved.learned_id;
      this->rain_.set_offset(saved.rain_offset);
      this->boot_warning_ = true;
      this->boot_warning_from_ = this->yaml_id_;
      ESP_LOGW(TAG,
               "Station '%s': its radio ID changed from %s to %s (likely a battery change). "
               "Update 'station_id: %s' in the YAML to silence this warning.",
               this->key_, yaml, learned, learned);
      break;
    case BootDecision::YAML_WINS:
      ESP_LOGI(TAG,
               "Station '%s': station_id in the YAML (%s) differs from the saved learned ID %s (adopted while the "
               "YAML said %s): the YAML wins, saved record cleared (rain offset 0)",
               this->key_, yaml, learned, at);
      this->has_bound_ = this->yaml_id_ != NO_ID;
      this->bound_id_ = this->yaml_id_;
      this->clear_record_();
      break;
  }
  this->publish_radio_id_();
  this->publish_candidate_(false, 0);
#ifdef USE_BINARY_SENSOR
  if (this->id_collision_ != nullptr)
    this->id_collision_->publish_initial_state(false);
#endif
  return true;
}

void WindfallStation::dump_config() {
  char yaml[16], bound[16];
  this->fmt_id_(this->yaml_id_, yaml, sizeof(yaml));
  this->fmt_id_(this->has_bound_ ? this->bound_id_ : NO_ID, bound, sizeof(bound));
  ESP_LOGCONFIG(TAG,
                "  Station '%s':\n"
                "    Protocol: %s, model: %s\n"
                "    station_id (YAML): %s%s\n"
                "    Bound radio ID: %s\n"
                "    On ID change: %s\n"
                "    Freshness window: %" PRIu32 " s\n"
                "    Rain offset: %.2f mm",
                this->key_, this->protocol_name_, this->model_, yaml,
                this->model_only() ? " (model-only: matches any sensor of this model)" : "", bound,
                this->follow_ ? "follow" : "suggest", this->fresh_ms_ / 1000, this->rain_.offset());
  if (!std::isnan(this->min_rssi_))
    ESP_LOGCONFIG(TAG, "    Minimum RSSI: %.0f dBm", this->min_rssi_);
  if (this->decode_options_)
    ESP_LOGCONFIG(TAG, "    Decode options: 0x%02" PRIX32, this->decode_options_);
  if (this->boot_warning_)
    ESP_LOGW(TAG, "    Radio ID changed from %s to %s (likely a battery change): update 'station_id: %s' in the YAML",
             yaml, bound, bound);
}

void WindfallStation::publish_radio_id_() {
#ifdef USE_TEXT_SENSOR
  if (this->radio_id_text_ == nullptr)
    return;
  char id[16];
  this->fmt_id_(this->has_bound_ ? this->bound_id_ : NO_ID, id, sizeof(id));
  this->radio_id_text_->publish_state(std::string(id));
#endif
}

void WindfallStation::publish_candidate_(bool has, uint32_t id) {
  this->has_candidate_ = has;
  this->candidate_id_ = id;
#ifdef USE_TEXT_SENSOR
  if (this->candidate_text_ == nullptr)
    return;
  char buf[16] = "";
  if (has)
    this->fmt_id_(id, buf, sizeof(buf));
  this->candidate_text_->publish_state(std::string(buf));
#endif
}

void WindfallStation::publish_stale_() {
#ifdef USE_SENSOR
  for (sensor::Sensor *s : this->sensors_)
    if (s != nullptr)
      s->publish_state(NAN);
  if (this->rssi_sensor_ != nullptr)
    this->rssi_sensor_->publish_state(NAN);
#endif
}

void WindfallStation::save_record_() {
  this->record_.magic = SAVED_BINDING_MAGIC;
  this->has_record_ = true;
  this->pref_.save(&this->record_);
  global_preferences->sync();
}

void WindfallStation::clear_record_() {
  this->record_ = SavedBinding();
  this->has_record_ = false;
  this->rain_.set_offset(0.0f);
  this->pref_.save(&this->record_);  // magic 0 = no record
  global_preferences->sync();
}

void WindfallStation::handle_reading(const Reading &r, const SeenSensor &seen, uint32_t now) {
  if (this->model_only() && (!this->has_bound_ || r.id != this->bound_id_)) {
    if (this->has_bound_) {
      this->adopt_(seen, now, "model-only station, new ID");
    } else {
      // first sensor of this model: bind it (saved, to recognise an ID change across reboots)
      this->has_bound_ = true;
      this->bound_id_ = r.id;
      this->record_.learned_id = r.id;
      this->record_.yaml_id_at_adoption = NO_ID;
      this->record_.rain_offset = this->rain_.offset();
      this->save_record_();
      char id[16];
      this->fmt_id_(r.id, id, sizeof(id));
      ESP_LOGI(TAG, "Station '%s' (model-only): bound to %s %s", this->key_, r.model, id);
      this->publish_radio_id_();
    }
  }

  // ID collision detector (timing; "repeats" with other values count too)
  const bool values_differ =
      (r.has(M_TEMPERATURE) && !std::isnan(this->prev_temp_) && fabsf(r.get(M_TEMPERATURE) - this->prev_temp_) >= 0.05f) ||
      (r.has(M_HUMIDITY) && !std::isnan(this->prev_hum_) && r.get(M_HUMIDITY) != this->prev_hum_);
  if (r.has(M_TEMPERATURE))
    this->prev_temp_ = r.get(M_TEMPERATURE);
  if (r.has(M_HUMIDITY))
    this->prev_hum_ = r.get(M_HUMIDITY);
  this->collision_.on_packet(now, this->fixed_interval_ms_, values_differ);

  if (this->stale_)
    ESP_LOGI(TAG, "Station '%s': received again", this->key_);
  this->heard_ = true;
  this->last_ms_ = now;
  this->stale_ = false;
  if (this->has_candidate_ || this->last_candidate_count_ > 0) {
    this->last_candidate_count_ = 0;
    this->publish_candidate_(false, 0);
  }

  // rain: counter + offset, glitch filter
  float rain_total = NAN;
  if (r.has(M_RAIN_TOTAL)) {
    const float counter = r.get(M_RAIN_TOTAL);
    const RainTracker::Result res = this->rain_.update(counter, now);
    switch (res.event) {
      case RainTracker::Event::HELD:
        ESP_LOGD(TAG, "Station '%s': rain counter %.2f mm implausible, held until the next frame", this->key_,
                 counter);
        break;
      case RainTracker::Event::CONFIRMED_JUMP:
        ESP_LOGI(TAG, "Station '%s': rain counter jump to %.2f mm confirmed", this->key_, counter);
        break;
      case RainTracker::Event::RESET:
        ESP_LOGI(TAG, "Station '%s': rain counter restarted at %.2f mm (battery change or wrap)", this->key_, counter);
        break;
      case RainTracker::Event::REBASED:
        ESP_LOGW(TAG, "Station '%s': rain counter dropped to %.2f mm (confirmed); total continues, offset %.2f mm",
                 this->key_, counter, this->rain_.offset());
        break;
      default:
        break;
    }
    if (res.offset_changed && (this->has_record_ || this->rain_.offset() != 0.0f)) {
      if (!this->has_record_) {
        this->record_.learned_id = this->bound_id_;
        this->record_.yaml_id_at_adoption = this->yaml_id_;
      }
      this->record_.rain_offset = this->rain_.offset();
      this->save_record_();
    }
    if (res.publish)
      rain_total = res.total;
  }

#ifdef USE_SENSOR
  for (uint8_t m = 0; m < M_COUNT; m++) {
    sensor::Sensor *s = this->sensors_[m];
    if (s == nullptr)
      continue;
    if (m == M_RAIN_TOTAL) {
      if (!std::isnan(rain_total))
        s->publish_state(rain_total);
    } else if (r.has((Measurement) m)) {
      s->publish_state(r.get((Measurement) m));
    }
  }
  if (this->rssi_sensor_ != nullptr && !std::isnan(r.rssi))
    this->rssi_sensor_->publish_state(r.rssi);
#endif
#ifdef USE_BINARY_SENSOR
  if (this->battery_low_ != nullptr && r.battery_low != Flag::UNKNOWN)
    this->battery_low_->publish_state(r.battery_low == Flag::ON);
  if (this->leak_ != nullptr && r.leak != Flag::UNKNOWN)
    this->leak_->publish_state(r.leak == Flag::ON);
#endif
  char values[384];
  format_values(r, values, sizeof(values));
  char rs[16];
  ESP_LOGD(TAG, "Station '%s' (%s, RSSI %s): %s", this->key_, r.model, format_rssi(r.rssi, rs, sizeof(rs)), values);
}

size_t WindfallStation::candidates_(uint32_t now, const SeenSensor **out, size_t max) const {
  CandidateQuery q;
  q.protocol = this->protocol_;
  q.protocol_index = this->protocol_index_;
  q.kind = this->kind_;
  q.has_bound = this->has_bound_;
  q.bound_id = this->bound_id_;
  q.last_ms = this->heard_ ? this->last_ms_ : this->boot_ms_;
  q.fresh_ms = this->fresh_ms_;
  q.now = now;
  return find_replacement_candidates(
      this->hub_->table(), q,
      [this](const SeenSensor &c) { return this->hub_->bound_elsewhere(this, c.protocol, c.kind, c.id); }, out, max);
}

void WindfallStation::tick(uint32_t now) {
  // freshness: a silent station publishes unknown instead of old values
  if (this->heard_ && !this->stale_ && now - this->last_ms_ > this->fresh_ms_) {
    this->stale_ = true;
    ESP_LOGW(TAG, "Station '%s': nothing received for %" PRIu32 " s, values now unknown", this->key_,
             (now - this->last_ms_) / 1000);
    this->publish_stale_();
  }

  // ID collision
  const bool collision = this->collision_.collision(now);
  if (collision != this->collision_state_) {
    this->collision_state_ = collision;
    char id[16];
    this->fmt_id_(this->bound_id_, id, sizeof(id));
    if (collision) {
      ESP_LOGW(TAG,
               "Station '%s': two sensors seem to send with radio ID %s (packets closer than the send interval allows); "
               "values are mixed. Fix: re-insert your sensor's battery so it picks a new ID, then accept it as the "
               "replacement.",
               this->key_, id);
    } else {
      ESP_LOGI(TAG, "Station '%s': ID collision cleared", this->key_);
    }
#ifdef USE_BINARY_SENSOR
    if (this->id_collision_ != nullptr)
      this->id_collision_->publish_state(collision);
#endif
  }

  // replacement candidate (battery change); a model-only station follows its model anyway
  if (this->model_only())
    return;
  const SeenSensor *found[4];
  const size_t n = this->candidates_(now, found, 4);
  if (n == 1) {
    if (this->follow_) {
      this->adopt_(*found[0], now, "on_id_change: follow");
      return;
    }
    if (!this->has_candidate_ || this->candidate_id_ != found[0]->id) {
      char old_id[16], new_id[16];
      this->fmt_id_(this->bound_id_, old_id, sizeof(old_id));
      this->fmt_id_(found[0]->id, new_id, sizeof(new_id));
      ESP_LOGW(TAG,
               "Station '%s' (ID %s) is silent and a new %s sensor with ID %s has appeared since: likely its "
               "replacement after a battery change. Press 'accept replacement' to re-bind it.",
               this->key_, old_id, found[0]->model, new_id);
      this->publish_candidate_(true, found[0]->id);
    }
  } else if (this->has_candidate_) {
    this->publish_candidate_(false, 0);
  }
  if (n > 1 && n != this->last_candidate_count_) {
    std::string list;
    for (size_t i = 0; i < n && i < 4; i++) {
      char id[16];
      this->fmt_id_(found[i]->id, id, sizeof(id));
      if (!list.empty())
        list += ", ";
      list += id;
    }
    ESP_LOGW(TAG, "Station '%s' is silent; %u new sensors of its kind have appeared (%s%s): no single replacement, "
             "set station_id in the YAML", this->key_, (unsigned) n, list.c_str(), n > 4 ? ", ..." : "");
  }
  this->last_candidate_count_ = n;
}

void WindfallStation::adopt_(const SeenSensor &seen, uint32_t now, const char *how) {
  char old_id[16], new_id[16];
  this->fmt_id_(this->has_bound_ ? this->bound_id_ : NO_ID, old_id, sizeof(old_id));
  this->fmt_id_(seen.id, new_id, sizeof(new_id));
  this->has_bound_ = true;
  this->bound_id_ = seen.id;

  const float counter = this->protocol_->convert_rain(this->kind_, seen.last_rain_mm, this->decode_options_);
  const float previous = this->rain_.has_published() ? this->rain_.last_published() : NAN;
  switch (this->rain_.adopt(counter)) {
    case RainTracker::AdoptRain::RESET:
      ESP_LOGI(TAG, "Station '%s': new sensor's rain counter %.2f mm (reset): the total restarts from it", this->key_,
               counter);
      break;
    case RainTracker::AdoptRain::CONTINUED:
      ESP_LOGW(TAG,
               "Station '%s': new sensor's rain counter %.2f mm is not a fresh reset; the total continues from %.2f mm "
               "(offset %.2f mm)",
               this->key_, counter, previous, this->rain_.offset());
      break;
    case RainTracker::AdoptRain::PREVIOUS_UNKNOWN:
      ESP_LOGW(TAG,
               "Station '%s': new sensor's rain counter %.2f mm, but no total was published since boot: taken as it "
               "is (offset 0)",
               this->key_, counter);
      break;
    default:
      break;
  }

  this->record_.learned_id = seen.id;
  this->record_.yaml_id_at_adoption = this->yaml_id_;
  this->record_.rain_offset = this->rain_.offset();
  this->save_record_();

  this->collision_.reset();
  this->collision_state_ = false;
#ifdef USE_BINARY_SENSOR
  if (this->id_collision_ != nullptr)
    this->id_collision_->publish_state(false);
#endif
  this->prev_temp_ = NAN;
  this->prev_hum_ = NAN;
  this->heard_ = true;
  this->last_ms_ = seen.last_ms;
  this->boot_warning_ = false;
  this->last_candidate_count_ = 0;
  this->publish_candidate_(false, 0);
  this->publish_radio_id_();
  if (this->model_only()) {
    ESP_LOGW(TAG, "Station '%s': adopted %s %s (was %s, %s)", this->key_, seen.model, new_id, old_id, how);
  } else {
    ESP_LOGW(TAG,
             "Station '%s': adopted %s %s as the replacement of %s (%s). Saved; update 'station_id: %s' in the YAML.",
             this->key_, seen.model, new_id, old_id, how, new_id);
  }
}

void WindfallStation::accept_replacement() {
  if (this->model_only()) {
    ESP_LOGW(TAG, "Station '%s' is model-only: it follows its model's ID by itself", this->key_);
    return;
  }
  const uint32_t now = millis();
  const SeenSensor *found[4];
  const size_t n = this->candidates_(now, found, 4);
  if (n != 1) {
    ESP_LOGW(TAG, "Station '%s': accept replacement ignored, %s", this->key_,
             n == 0 ? "no replacement candidate" : "more than one candidate");
    return;
  }
  this->adopt_(*found[0], now, "accepted");
}

void WindfallStation::forget_learned_id() {
  char learned[16], yaml[16];
  this->fmt_id_(this->has_record_ ? this->record_.learned_id : NO_ID, learned, sizeof(learned));
  this->fmt_id_(this->yaml_id_, yaml, sizeof(yaml));
  this->clear_record_();
  this->rain_.reset_filter();
  this->has_bound_ = this->yaml_id_ != NO_ID;
  this->bound_id_ = this->yaml_id_;
  this->boot_warning_ = false;
  this->collision_.reset();
  this->prev_temp_ = NAN;
  this->prev_hum_ = NAN;
  this->publish_candidate_(false, 0);
  this->publish_radio_id_();
  ESP_LOGW(TAG, "Station '%s': learned ID %s forgotten, back to the YAML station_id %s (rain offset 0)", this->key_,
           learned, yaml);
}

}  // namespace windfall
}  // namespace esphome
