#pragma once

#include "esphome/components/number/number.h"
#include "esphome/core/component.h"
#include "esphome/core/preferences.h"
#include "../hlink_ac.h"

namespace esphome {
namespace hlink_ac {

// Room compensation: distance (C) from the indoor unit sensor sent at the stop level (1-3).
// The value set from Home Assistant is persisted; on first boot the `room_compensation: stop_gap` key is used.
class CompensationStopGapNumber : public number::Number, public Component, public Parented<HlinkAc> {
 public:
  void setup() override;
  void dump_config() override;
  // After the climate component, so that its YAML stop gap is already set when it is used as the initial value.
  float get_setup_priority() const override { return setup_priority::DATA - 1.0f; }

 protected:
  void control(float value) override;
  ESPPreferenceObject pref_;
};

}  // namespace hlink_ac
}  // namespace esphome
