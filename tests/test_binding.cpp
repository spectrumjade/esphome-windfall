// Saved-ID boot rules, sensor table and the replacement candidate (battery change).
#include "check.h"
#include "proto_fine_offset.h"
#include "wf_binding.h"

using namespace esphome::windfall;

static Reading reading(uint8_t kind, uint32_t id, float rain = NAN) {
  Reading r;
  r.kind = kind;
  r.id = id;
  r.model = kind == 0x24 ? "WH65" : "WN32P";
  r.rssi = -80.0f;
  if (!std::isnan(rain))
    r.set(M_RAIN_TOTAL, rain);
  return r;
}

static void boot_rules() {
  SavedBinding s;
  s.magic = SAVED_BINDING_MAGIC;
  s.learned_id = 0x77;
  s.yaml_id_at_adoption = 0x5A;
  s.rain_offset = 12.5f;
  // nothing saved -> the YAML station_id
  CHECK(decide_boot_binding(0x5A, nullptr) == BootDecision::USE_YAML);
  SavedBinding invalid = s;
  invalid.magic = 0;
  CHECK(decide_boot_binding(0x5A, &invalid) == BootDecision::USE_YAML);
  // YAML == learned: the user updated the config, no warning
  CHECK(decide_boot_binding(0x77, &s) == BootDecision::USE_LEARNED);
  // YAML == the ID at adoption: use the learned one and warn
  CHECK(decide_boot_binding(0x5A, &s) == BootDecision::USE_LEARNED_WARN);
  // YAML equals neither: the YAML wins (record cleared by the station)
  CHECK(decide_boot_binding(0x10, &s) == BootDecision::YAML_WINS);
  CHECK(decide_boot_binding(NO_ID, &s) == BootDecision::YAML_WINS);  // station_id removed from the YAML
  // model-only station: learned silently
  SavedBinding m = s;
  m.yaml_id_at_adoption = NO_ID;
  CHECK(decide_boot_binding(NO_ID, &m) == BootDecision::USE_LEARNED);
  CHECK(decide_boot_binding(0x77, &m) == BootDecision::USE_LEARNED);   // station_id added = the learned ID
  CHECK(decide_boot_binding(0x10, &m) == BootDecision::YAML_WINS);     // station_id added = another ID
}

static void table() {
  SensorTable t;
  SeenSensor *e = t.observe(0, reading(0x24, 0x5A, 3.0f), 1000);
  CHECK(e != nullptr && e->frames == 1 && e->first_ms == 1000 && e->last_rain_mm == 3.0f);
  e = t.observe(0, reading(0x24, 0x5A), 17000);
  CHECK(e->frames == 2 && e->first_ms == 1000 && e->last_ms == 17000 && e->last_rain_mm == 3.0f);
  CHECK(t.find(0, 0x24, 0x5A) == e && t.find(0, 0x25, 0x5A) == nullptr && t.find(1, 0x24, 0x5A) == nullptr);
  // full: the entry heard longest ago is replaced
  for (uint32_t i = 0; i < SensorTable::SIZE; i++)
    t.observe(0, reading(0x25, 0x100 + i), 20000 + i);
  CHECK(t.find(0, 0x24, 0x5A) == nullptr && t.find(0, 0x25, 0x100) != nullptr);
  // expiry
  t.expire(20000 + SensorTable::MAX_AGE_MS + 100);
  CHECK(t.find(0, 0x25, 0x100) == nullptr);
}

static void candidates() {
  FineOffsetProtocol p;
  const uint32_t fresh = fresh_ms_for(p.nominal_interval_ms(0x24));  // 300 s
  auto none = [](const SeenSensor &) { return false; };
  const SeenSensor *out[4];

  SensorTable t;
  // the station's own sensor 0x5A and a neighbour 0x11 (same kind) heard together
  t.observe(0, reading(0x24, 0x5A), 1000);
  t.observe(0, reading(0x24, 0x11), 2000);
  t.observe(0, reading(0x24, 0x5A), 17000);
  t.observe(0, reading(0x24, 0x11), 18000);
  // station last heard at 17000; battery change: new ID 0x77 appears at 60000
  CandidateQuery q;
  q.protocol = &p;
  q.protocol_index = 0;
  q.kind = 0x24;
  q.has_bound = true;
  q.bound_id = 0x5A;
  q.last_ms = 17000;
  q.fresh_ms = fresh;
  t.observe(0, reading(0x24, 0x77), 60000);
  // not silent yet
  q.now = 17000 + fresh;
  for (uint32_t ms = 18000; ms <= q.now; ms += 16000)
    t.observe(0, reading(0x24, 0x11), ms);  // the neighbour keeps sending
  t.observe(0, reading(0x24, 0x77), 76000);
  CHECK(find_replacement_candidates(t, q, none, out, 4) == 0);
  // silent: exactly one candidate (the neighbour was heard before the station's last packet)
  q.now = 17000 + fresh + 1;
  t.observe(0, reading(0x24, 0x77), q.now - 1000);
  CHECK(find_replacement_candidates(t, q, none, out, 4) == 1 && out[0]->id == 0x77);
  // another kind is no candidate
  t.observe(0, reading(0x25, 0x3C), 70000);
  t.observe(0, reading(0x25, 0x3C), 130000);
  CHECK(find_replacement_candidates(t, q, none, out, 4) == 1);
  // bound to another station: no candidate
  auto bound77 = [](const SeenSensor &c) { return c.id == 0x77; };
  CHECK(find_replacement_candidates(t, q, bound77, out, 4) == 0);
  // a single frame is not enough (noise guard)
  t.observe(0, reading(0x24, 0x99), q.now - 500);
  CHECK(find_replacement_candidates(t, q, none, out, 4) == 1);
  // two new sensors: several candidates, none chosen
  t.observe(0, reading(0x24, 0x99), q.now - 100);
  CHECK(find_replacement_candidates(t, q, none, out, 4) == 2);
  // a candidate not heard within the freshness window is ignored
  q.now += fresh + 2000;
  CHECK(find_replacement_candidates(t, q, none, out, 4) == 0);

  // never heard since boot: silent once the window has passed since boot,
  // and every sensor heard since boot is first heard after it
  SensorTable t2;
  CandidateQuery b = q;
  b.last_ms = 500;  // boot time
  t2.observe(0, reading(0x24, 0x42), 10000);
  t2.observe(0, reading(0x24, 0x42), 26000);
  b.now = 200000;
  CHECK(find_replacement_candidates(t2, b, none, out, 4) == 0);  // window not over yet
  b.now = 500 + fresh + 1;
  t2.observe(0, reading(0x24, 0x42), b.now - 10);
  CHECK(find_replacement_candidates(t2, b, none, out, 4) == 1 && out[0]->id == 0x42);

  // millis() wrap: station last heard just before the wrap, new sensor after it
  SensorTable t3;
  CandidateQuery w = q;
  w.last_ms = 0xFFFFF000UL;
  t3.observe(0, reading(0x24, 0x5A), 0xFFFF0000UL);  // own sensor, before
  t3.observe(0, reading(0x24, 0x33), 0x00001000UL);  // new, after the wrap
  w.now = 0xFFFFF000UL + fresh + 1;                    // wraps around
  t3.observe(0, reading(0x24, 0x33), w.now - 5);
  CHECK(find_replacement_candidates(t3, w, none, out, 4) == 1 && out[0]->id == 0x33);
}

int main() {
  boot_rules();
  table();
  candidates();
  return test_result("test_binding");
}
