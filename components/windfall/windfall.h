#pragma once
// Windfall hub: receives packets from ESPHome's sx126x (SX1261/2/8) or sx127x
// (SX1272/6/7/8) component, decodes them with the enabled protocols, routes them
// to the stations and runs discovery. The radio is chosen at compile time
// (WINDFALL_RADIO_SX126X / WINDFALL_RADIO_SX127X, set by __init__.py): only the
// configured radio's component is part of the build, so only its header exists.
#include "esphome/core/component.h"
#include "esphome/core/defines.h"
#include "esphome/core/version.h"
#if defined(WINDFALL_RADIO_SX126X)
#include "esphome/components/sx126x/sx126x.h"
#elif defined(WINDFALL_RADIO_SX127X)
#include "esphome/components/sx127x/sx127x.h"
#else
#error "windfall: no radio (WINDFALL_RADIO_SX126X or WINDFALL_RADIO_SX127X)"
#endif

#include "wf_protocol.h"
#include "wf_sensor_table.h"

#include <cmath>
#include <vector>
#if ESPHOME_VERSION_CODE >= VERSION_CODE(2026, 12, 0)
#include <span>
#endif

namespace esphome {
namespace windfall {

class WindfallStation;

#if defined(WINDFALL_RADIO_SX126X)
using Radio = sx126x::SX126x;
using RadioListener = sx126x::SX126xListener;
#elif defined(WINDFALL_RADIO_SX127X)
using Radio = sx127x::SX127x;
using RadioListener = sx127x::SX127xListener;
#endif

class Windfall : public Component, public RadioListener {
 public:
  Windfall();

  void set_radio(Radio *radio) { this->radio_ = radio; }
  void set_dump_raw(bool dump_raw) { this->dump_raw_ = dump_raw; }
  void set_discovery_interval(uint32_t ms) { this->discovery_interval_ms_ = ms; }
  void add_station(WindfallStation *station) { this->stations_.push_back(station); }

  void setup() override;
  void dump_config() override;
  float get_setup_priority() const override { return setup_priority::DATA; }

  // The radio delivers received packets from its loop(). Both listeners changed
  // their signature in ESPHome 2026.12 (std::span; the std::vector form is
  // deprecated).
#if ESPHOME_VERSION_CODE >= VERSION_CODE(2026, 12, 0)
  void on_packet(std::span<const uint8_t> packet, float rssi, float snr) override {
    this->handle_packet(packet.data(), packet.size(), radio_rssi(rssi));
  }
#else
  void on_packet(const std::vector<uint8_t> &packet, float rssi, float snr) override {
    this->handle_packet(packet.data(), packet.size(), radio_rssi(rssi));
  }
#endif

  // RSSI as the radio reports it, NAN when it has none: sx127x before ESPHome
  // 2026.12 doesn't measure it in FSK mode and reports 0 dBm for every packet.
  static float radio_rssi(float rssi) {
#if defined(WINDFALL_RADIO_SX127X) && ESPHOME_VERSION_CODE < VERSION_CODE(2026, 12, 0)
    return NAN;
#else
    return rssi;
#endif
  }

  // One received packet (public for tests and lambdas).
  void handle_packet(const uint8_t *data, size_t len, float rssi);

  // For the stations.
  const Protocol *protocol(uint8_t index) const {
    return index < this->protocols_.size() ? this->protocols_[index] : nullptr;
  }
  int protocol_index(const char *name) const;
  const SensorTable &table() const { return this->table_; }
  // Another station than `self` is bound to this sensor.
  bool bound_elsewhere(const WindfallStation *self, uint8_t protocol, uint8_t kind, uint32_t id) const;

 protected:
  WindfallStation *match_(uint8_t protocol, const Reading &r, const SeenSensor &seen, float rssi);
  void log_unmatched_(uint8_t protocol, const Reading &r, SeenSensor &seen, uint32_t now);
  void tick_();

  Radio *radio_{nullptr};
  std::vector<Protocol *> protocols_;
  std::vector<WindfallStation *> stations_;
  SensorTable table_;
  uint32_t discovery_interval_ms_{60000};
  uint32_t packets_{0};
  uint32_t decoded_{0};
  bool dump_raw_{false};
};

// "temperature 12.3 °C, humidity 80 %, ..." of a reading (logs)
void format_values(const Reading &r, char *buf, size_t len);
// "-87.5 dBm", or "unknown" for NAN (logs)
const char *format_rssi(float rssi, char *buf, size_t len);

}  // namespace windfall
}  // namespace esphome
