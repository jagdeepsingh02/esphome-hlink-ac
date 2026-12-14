#include "compensation_boost_threshold_number.h"
#include "esphome/core/log.h"

namespace esphome {
namespace hlink_ac {

static const char *const TAG = "hlink_ac.number";

void CompensationBoostThresholdNumber::setup() {
  float value = this->parent_->get_compensation_boost_threshold();
  this->pref_ = this->make_entity_preference<float>();
  float restored;
  if (this->pref_.load(&restored) && !std::isnan(restored) && restored >= ROOM_COMPENSATION_MIN_BOOST_THRESHOLD &&
      restored <= ROOM_COMPENSATION_MAX_BOOST_THRESHOLD) {
    value = restored;
  }
  this->parent_->set_compensation_boost_threshold(value);
  this->publish_state(this->parent_->get_compensation_boost_threshold());
}

void CompensationBoostThresholdNumber::dump_config() { LOG_NUMBER("", "Hlink AC compensation boost threshold", this); }

void CompensationBoostThresholdNumber::control(float value) {
  this->parent_->set_compensation_boost_threshold(value);
  const float applied = this->parent_->get_compensation_boost_threshold();
  this->pref_.save(&applied);
  this->publish_state(applied);
}

}  // namespace hlink_ac
}  // namespace esphome
