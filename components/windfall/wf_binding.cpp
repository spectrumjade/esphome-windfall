#include "wf_binding.h"
#include "wf_protocol.h"

namespace esphome {
namespace windfall {

BootDecision decide_boot_binding(uint32_t yaml_id, const SavedBinding *saved) {
  if (saved == nullptr || saved->magic != SAVED_BINDING_MAGIC)
    return BootDecision::USE_YAML;
  if (yaml_id == saved->learned_id)
    return BootDecision::USE_LEARNED;  // the user updated the YAML
  if (yaml_id == saved->yaml_id_at_adoption)
    // model-only station (no ID in the YAML before or now): nothing to update
    return yaml_id == NO_ID ? BootDecision::USE_LEARNED : BootDecision::USE_LEARNED_WARN;
  return BootDecision::YAML_WINS;
}

size_t find_replacement_candidates(const SensorTable &table, const CandidateQuery &q,
                                   const std::function<bool(const SeenSensor &)> &bound_elsewhere,
                                   const SeenSensor **out, size_t max) {
  if (!station_silent(q) || q.protocol == nullptr)
    return 0;
  size_t n = 0;
  for (const SeenSensor *c = table.begin(); c != table.end(); c++) {
    if (!c->used || c->protocol != q.protocol_index || !q.protocol->same_kind(q.kind, c->kind))
      continue;
    if (q.has_bound && c->id == q.bound_id)
      continue;
    if (c->frames < 2)
      continue;  // a single frame may be noise (the WH25 family has only an 8-bit sum)
    if (q.now - c->last_ms > q.fresh_ms)
      continue;  // not heard recently
    // first heard after the station's last packet (wrap-safe)
    if ((int32_t) (c->first_ms - q.last_ms) <= 0)
      continue;
    if (bound_elsewhere && bound_elsewhere(*c))
      continue;
    if (n < max)
      out[n] = c;
    n++;
  }
  return n;
}

}  // namespace windfall
}  // namespace esphome
