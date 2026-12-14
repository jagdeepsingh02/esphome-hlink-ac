#include "compensation_power_off.h"
#include "esphome/core/log.h"

namespace esphome {
namespace hlink_ac {

static const char *const TAG = "hlink_ac.switch";

void CompensationPowerOffSwitch::setup() {
  optional<bool> initial_state = this->get_initial_state_with_restore_mode();
  this->write_state(initial_state.value_or(false));
}

void CompensationPowerOffSwitch::dump_config() { LOG_SWITCH("", "Hlink AC compensation power off", this); }

void CompensationPowerOffSwitch::write_state(bool state) {
  this->parent_->set_compensation_power_off_enabled(state);
  this->publish_state(state);
}

}  // namespace hlink_ac
}  // namespace esphome
