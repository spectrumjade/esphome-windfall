#include "wf_collision.h"

namespace esphome {
namespace windfall {

void CollisionDetector::reset() { *this = CollisionDetector(); }

void CollisionDetector::start_(uint32_t now_ms) {
  for (int i = 0; i < BUCKETS; i++) {
    this->packets_[i] = 0;
    this->gaps_[i] = 0;
  }
  this->newest_ = 0;
  this->newest_start_ms_ = now_ms;
  this->last_counted_ms_ = now_ms;
  this->packets_[0] = 1;
  this->covered_ = 1;
  this->latched_ = false;
}

void CollisionDetector::advance_(uint32_t now_ms) {
  const uint32_t since = now_ms - this->newest_start_ms_;
  const uint32_t passed = since / BUCKET_MS;
  if (passed == 0)
    return;
  const uint32_t clear = passed < (uint32_t) BUCKETS ? passed : BUCKETS;
  for (uint32_t k = 0; k < clear; k++) {
    this->newest_ = (uint8_t) ((this->newest_ + 1) % BUCKETS);
    this->packets_[this->newest_] = 0;
    this->gaps_[this->newest_] = 0;
  }
  const uint32_t covered = this->covered_ + clear;
  this->covered_ = (uint8_t) (covered < (uint32_t) BUCKETS ? covered : BUCKETS);
  this->newest_start_ms_ = now_ms - since % BUCKET_MS;
}

uint32_t CollisionDetector::sum_(const uint8_t *ring, uint32_t buckets_passed, uint32_t buckets_in_window) const {
  uint32_t sum = 0;
  for (uint32_t age = 0; age + buckets_passed < buckets_in_window; age++)
    sum += ring[(this->newest_ + BUCKETS - age) % BUCKETS];
  return sum;
}

void CollisionDetector::on_packet(uint32_t now_ms, uint32_t fixed_interval_ms, bool values_differ) {
  const bool impossible =
      this->has_last_ && gap_impossible(now_ms - this->last_packet_ms_, fixed_interval_ms, values_differ);
  this->has_last_ = true;
  this->last_packet_ms_ = now_ms;
  if (this->covered_ == 0 || now_ms - this->last_counted_ms_ >= SILENCE_MS) {
    this->start_(now_ms);
    return;
  }
  this->advance_(now_ms);
  if (impossible && this->gaps_[this->newest_] < 255)
    this->gaps_[this->newest_]++;
  if (now_ms - this->last_counted_ms_ >= REPEAT_MS) {
    if (this->packets_[this->newest_] < 255)
      this->packets_[this->newest_]++;
    this->last_counted_ms_ = now_ms;
  }
  const uint32_t gaps = this->sum_(this->gaps_, 0, this->covered_);
  if (gaps == 0)
    this->latched_ = false;
  else if (thresholds_(gaps, this->sum_(this->packets_, 0, this->covered_)))
    this->latched_ = true;
}

bool CollisionDetector::collision(uint32_t now_ms) const {
  if (this->covered_ == 0 || now_ms - this->last_counted_ms_ >= SILENCE_MS)
    return false;
  const uint32_t since = now_ms - this->newest_start_ms_;
  const uint32_t passed = since / BUCKET_MS;
  if (passed >= (uint32_t) BUCKETS)
    return false;
  const uint32_t covered_now = this->covered_ + passed;
  const uint32_t in_window = covered_now < (uint32_t) BUCKETS ? covered_now : BUCKETS;
  const uint32_t gaps = this->sum_(this->gaps_, passed, in_window);
  if (gaps == 0)
    return false;  // an hour without an impossible gap: cleared
  return this->latched_ || thresholds_(gaps, this->sum_(this->packets_, passed, in_window));
}

}  // namespace windfall
}  // namespace esphome
