#pragma once
// A Windfall station: a logical sensor. Its ESPHome id and entities are
// permanent; the radio ID is only its current binding (re-bound after a
// battery change, saved in the preferences).
#include "esphome/core/defines.h"
#include "esphome/core/preferences.h"

#include "wf_binding.h"
#include "wf_collision.h"
#include "wf_protocol.h"
#include "wf_rain.h"
#include "wf_reading.h"

#ifdef USE_SENSOR
#include "esphome/components/sensor/sensor.h"
#endif
#ifdef USE_BINARY_SENSOR
#include "esphome/components/binary_sensor/binary_sensor.h"
#endif
#ifdef USE_TEXT_SENSOR
#include "esphome/components/text_sensor/text_sensor.h"
#endif

#include <string>

namespace esphome {
namespace windfall {

class Windfall;

class WindfallStation {
 public:
  WindfallStation(Windfall *hub, const char *key) : hub_(hub), key_(key) {}

  // configuration (codegen)
  void set_protocol_name(const char *name) { this->protocol_name_ = name; }
  void set_kind(uint8_t kind) { this->kind_ = kind; }
  void set_model(const char *model) { this->model_ = model; }
  void set_station_id(uint32_t id) { this->yaml_id_ = id; }
  void set_decode_options(uint32_t options) { this->decode_options_ = options; }
  void set_follow(bool follow) { this->follow_ = follow; }
  void set_min_rssi(float dbm) { this->min_rssi_ = dbm; }
#ifdef USE_SENSOR
  void set_sensor(Measurement m, sensor::Sensor *s) { this->sensors_[m] = s; }
  void set_rssi_sensor(sensor::Sensor *s) { this->rssi_sensor_ = s; }
#endif
#ifdef USE_BINARY_SENSOR
  void set_battery_low_binary_sensor(binary_sensor::BinarySensor *s) { this->battery_low_ = s; }
  void set_leak_binary_sensor(binary_sensor::BinarySensor *s) { this->leak_ = s; }
  void set_id_collision_binary_sensor(binary_sensor::BinarySensor *s) { this->id_collision_ = s; }
#endif
#ifdef USE_TEXT_SENSOR
  void set_radio_id_text_sensor(text_sensor::TextSensor *s) { this->radio_id_text_ = s; }
  void set_replacement_candidate_text_sensor(text_sensor::TextSensor *s) { this->candidate_text_ = s; }
#endif

  // called by the hub
  bool setup(uint32_t now);  // false: the protocol is not enabled
  void dump_config();
  void handle_reading(const Reading &r, const SeenSensor &seen, uint32_t now);
  void tick(uint32_t now);

  // buttons
  void accept_replacement();
  void forget_learned_id();

  const char *key() const { return this->key_; }
  uint8_t protocol_index() const { return this->protocol_index_; }
  uint8_t kind() const { return this->kind_; }
  bool model_only() const { return this->yaml_id_ == NO_ID; }
  bool has_bound() const { return this->has_bound_; }
  uint32_t bound_id() const { return this->bound_id_; }
  uint32_t decode_options() const { return this->decode_options_; }
  float min_rssi() const { return this->min_rssi_; }

 protected:
  void adopt_(const SeenSensor &seen, uint32_t now, const char *how);
  void save_record_();
  void clear_record_();
  void publish_radio_id_();
  void publish_candidate_(bool has, uint32_t id);
  void publish_stale_();
  size_t candidates_(uint32_t now, const SeenSensor **out, size_t max) const;
  void fmt_id_(uint32_t id, char *buf, size_t len) const;

  Windfall *hub_;
  const char *key_;
  const char *protocol_name_{"fine_offset"};
  const Protocol *protocol_{nullptr};
  uint8_t protocol_index_{0};
  uint8_t kind_{0};
  const char *model_{""};
  uint32_t yaml_id_{NO_ID};
  uint32_t decode_options_{0};
  bool follow_{false};
  float min_rssi_{NAN};

  uint32_t fresh_ms_{MIN_FRESH_MS};
  uint32_t fixed_interval_ms_{0};

  // binding
  bool has_bound_{false};
  uint32_t bound_id_{0};
  bool boot_warning_{false};      // learned ID differs from the unchanged YAML
  uint32_t boot_warning_from_{0};
  ESPPreferenceObject pref_;
  SavedBinding record_;
  bool has_record_{false};

  // reception
  bool heard_{false};             // a packet since boot
  uint32_t boot_ms_{0};
  uint32_t last_ms_{0};
  bool stale_{false};
  float prev_temp_{NAN};
  float prev_hum_{NAN};
  CollisionDetector collision_;
  bool collision_state_{false};
  RainTracker rain_;

  // replacement candidate
  bool has_candidate_{false};
  uint32_t candidate_id_{0};
  size_t last_candidate_count_{0};

#ifdef USE_SENSOR
  sensor::Sensor *sensors_[M_COUNT]{};
  sensor::Sensor *rssi_sensor_{nullptr};
#endif
#ifdef USE_BINARY_SENSOR
  binary_sensor::BinarySensor *battery_low_{nullptr};
  binary_sensor::BinarySensor *leak_{nullptr};
  binary_sensor::BinarySensor *id_collision_{nullptr};
#endif
#ifdef USE_TEXT_SENSOR
  text_sensor::TextSensor *radio_id_text_{nullptr};
  text_sensor::TextSensor *candidate_text_{nullptr};
#endif
};

}  // namespace windfall
}  // namespace esphome
