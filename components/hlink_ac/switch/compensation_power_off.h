#pragma once

#include "esphome/components/switch/switch.h"
#include "esphome/core/component.h"
#include "../hlink_ac.h"

namespace esphome {
namespace hlink_ac {

// Room compensation power off: when on, the compensation may switch the AC off while the room stays past the target
// at the stop level, and back on when the room needs it. The state is restored after a reboot (default off).
class CompensationPowerOffSwitch : public switch_::Switch, public Component, public Parented<HlinkAc> {
 public:
  void setup() override;
  void dump_config() override;
  float get_setup_priority() const override { return setup_priority::DATA - 1.0f; }

 protected:
  void write_state(bool state) override;
};

}  // namespace hlink_ac
}  // namespace esphome
