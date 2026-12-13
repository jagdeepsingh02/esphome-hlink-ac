#include "current_temperature_offset_number.h"
#include "esphome/core/log.h"

namespace esphome {
namespace hlink_ac {

static const char *const TAG = "hlink_ac.number";

void CurrentTemperatureOffsetNumber::setup() {
  float value = this->parent_->get_current_temperature_offset();
  this->pref_ = this->make_entity_preference<float>();
  float restored;
  if (this->pref_.load(&restored) && !std::isnan(restored)) {
    value = restored;
  }
  this->parent_->set_current_temperature_offset(value);
  this->publish_state(value);
}

void CurrentTemperatureOffsetNumber::dump_config() { LOG_NUMBER("", "Hlink AC current temperature offset", this); }

void CurrentTemperatureOffsetNumber::control(float value) {
  this->parent_->set_current_temperature_offset(value);
  this->pref_.save(&value);
  this->publish_state(value);
}

}  // namespace hlink_ac
}  // namespace esphome
