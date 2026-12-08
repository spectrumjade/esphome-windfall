#pragma once
#include "esphome/core/defines.h"

#ifdef USE_BUTTON
#include "esphome/components/button/button.h"
#include "esphome/core/helpers.h"
#include "windfall_station.h"

namespace esphome {
namespace windfall {

enum class StationAction : uint8_t { ACCEPT_REPLACEMENT, FORGET_LEARNED_ID };

class WindfallButton : public button::Button, public Parented<WindfallStation> {
 public:
  void set_action(StationAction action) { this->action_ = action; }

 protected:
  void press_action() override {
    if (this->action_ == StationAction::ACCEPT_REPLACEMENT)
      this->parent_->accept_replacement();
    else
      this->parent_->forget_learned_id();
  }
  StationAction action_{StationAction::ACCEPT_REPLACEMENT};
};

}  // namespace windfall
}  // namespace esphome
#endif
