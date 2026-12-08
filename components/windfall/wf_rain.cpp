#include "wf_rain.h"

namespace esphome {
namespace windfall {

RainTracker::Result RainTracker::take_(float counter_mm, uint32_t now_ms, Event event, bool offset_changed) {
  this->has_accepted_ = true;
  this->accepted_ = counter_mm;
  this->accepted_ms_ = now_ms;
  this->has_held_ = false;
  this->has_published_ = true;
  this->last_published_ = counter_mm + this->offset_;
  if (this->last_published_ < 0.0f)  // float rounding of a re-based offset
    this->last_published_ = 0.0f;
  return {event, true, this->last_published_, offset_changed};
}

RainTracker::Result RainTracker::update(float counter_mm, uint32_t now_ms) {
  if (!this->has_accepted_)
    return this->take_(counter_mm, now_ms, Event::FIRST, false);

  const float step = counter_mm - this->accepted_;
  if (step >= 0.0f && step <= plausible_step_mm(now_ms - this->accepted_ms_))
    return this->take_(counter_mm, now_ms, Event::ACCEPTED, false);  // (a held value was a glitch: dropped)

  if (step < 0.0f && counter_mm <= NEAR_ZERO_MM) {
    // the sensor's counter restarted (battery change, 16-bit wrap): a new meter cycle
    const bool changed = this->offset_ != 0.0f;
    this->offset_ = 0.0f;
    return this->take_(counter_mm, now_ms, Event::RESET, changed);
  }

  if (this->has_held_) {
    const float from_held = counter_mm - this->held_;
    if (from_held >= 0.0f && from_held <= plausible_step_mm(now_ms - this->held_ms_)) {
      if (this->held_ < this->accepted_) {
        // a confirmed decrease to a value clearly above 0: continue the total
        // from where it was, so Home Assistant sees neither a reset nor phantom rain
        this->offset_ = this->last_published_ - this->held_;
        return this->take_(counter_mm, now_ms, Event::REBASED, true);
      }
      return this->take_(counter_mm, now_ms, Event::CONFIRMED_JUMP, false);
    }
  }
  this->has_held_ = true;  // (another implausible value replaces a held one)
  this->held_ = counter_mm;
  this->held_ms_ = now_ms;
  return {Event::HELD, false, 0.0f, false};
}

RainTracker::AdoptRain RainTracker::adopt(float new_counter_mm) {
  this->reset_filter();
  if (std::isnan(new_counter_mm)) {
    this->offset_ = 0.0f;
    return AdoptRain::NO_RAIN;
  }
  if (new_counter_mm <= NEAR_ZERO_MM) {
    this->offset_ = 0.0f;
    return AdoptRain::RESET;
  }
  if (!this->has_published_) {
    this->offset_ = 0.0f;
    return AdoptRain::PREVIOUS_UNKNOWN;
  }
  this->offset_ = this->last_published_ - new_counter_mm;
  return AdoptRain::CONTINUED;
}

}  // namespace windfall
}  // namespace esphome
