#pragma once

#include "esphome/components/number/number.h"
#include "esphome/core/component.h"
#include "esphome/core/preferences.h"
#include "../hlink_ac.h"

namespace esphome {
namespace hlink_ac {

// Offset (C) applied to the climate current temperature reported by the indoor unit sensor.
// The value set from Home Assistant is persisted; on first boot the climate `current_temperature_offset` is used.
class CurrentTemperatureOffsetNumber : public number::Number, public Component, public Parented<HlinkAc> {
 public:
  void setup() override;
  void dump_config() override;
  // After the climate component, so that its YAML offset is already set when it is used as the initial value.
  float get_setup_priority() const override { return setup_priority::DATA - 1.0f; }

 protected:
  void control(float value) override;
  ESPPreferenceObject pref_;
};

}  // namespace hlink_ac
}  // namespace esphome
