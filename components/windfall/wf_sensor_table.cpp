#include "wf_sensor_table.h"

namespace esphome {
namespace windfall {

SeenSensor *SensorTable::find(uint8_t protocol, uint8_t kind, uint32_t id) {
  for (SeenSensor &e : this->entries_)
    if (e.used && e.protocol == protocol && e.kind == kind && e.id == id)
      return &e;
  return nullptr;
}

const SeenSensor *SensorTable::find(uint8_t protocol, uint8_t kind, uint32_t id) const {
  return const_cast<SensorTable *>(this)->find(protocol, kind, id);
}

SeenSensor *SensorTable::observe(uint8_t protocol, const Reading &r, uint32_t now) {
  SeenSensor *e = this->find(protocol, r.kind, r.id);
  if (e == nullptr) {
    SeenSensor *oldest = nullptr;
    for (SeenSensor &x : this->entries_) {
      if (!x.used) {
        e = &x;
        break;
      }
      if (oldest == nullptr || now - x.last_ms > now - oldest->last_ms)
        oldest = &x;
    }
    if (e == nullptr)
      e = oldest;
    *e = SeenSensor();
    e->used = true;
    e->protocol = protocol;
    e->kind = r.kind;
    e->id = r.id;
    e->first_ms = now;
  }
  e->model = r.model;
  e->channel = r.channel;
  e->last_ms = now;
  e->frames++;
  e->last_rssi = r.rssi;
  if (r.has(M_RAIN_TOTAL))
    e->last_rain_mm = r.get(M_RAIN_TOTAL);
  return e;
}

void SensorTable::expire(uint32_t now) {
  for (SeenSensor &e : this->entries_)
    if (e.used && now - e.last_ms > MAX_AGE_MS)
      e = SeenSensor();
}

void SensorTable::clear() {
  for (SeenSensor &e : this->entries_)
    e = SeenSensor();
}

}  // namespace windfall
}  // namespace esphome
