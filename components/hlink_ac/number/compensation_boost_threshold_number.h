#pragma once

#include "esphome/components/number/number.h"
#include "esphome/core/component.h"
#include "esphome/core/preferences.h"
#include "../hlink_ac.h"

namespace esphome {
namespace hlink_ac {

// Room compensation: room error (C short of the target) from which the gap becomes +1 (0.1-3.0).
// The value set from Home Assistant is persisted; on first boot the `room_compensation: boost_threshold` key is used.
class CompensationBoostThresholdNumber : public number::Number, public Component, public Parented<HlinkAc> {
 public:
  void setup() override;
  void dump_config() override;
  // After the climate component, so that its YAML boost threshold is already set when it is used as the initial value.
  float get_setup_priority() const override { return setup_priority::DATA - 1.0f; }

 protected:
  void control(float value) override;
  ESPPreferenceObject pref_;
};

}  // namespace hlink_ac
}  // namespace esphome
