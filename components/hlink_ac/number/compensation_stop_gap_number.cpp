#include "compensation_stop_gap_number.h"
#include "esphome/core/log.h"

namespace esphome {
namespace hlink_ac {

static const char *const TAG = "hlink_ac.number";

void CompensationStopGapNumber::setup() {
  float value = this->parent_->get_compensation_stop_gap();
  this->pref_ = this->make_entity_preference<float>();
  float restored;
  if (this->pref_.load(&restored) && !std::isnan(restored) && restored >= ROOM_COMPENSATION_MIN_STOP_GAP &&
      restored <= ROOM_COMPENSATION_MAX_STOP_GAP) {
    value = restored;
  }
  this->parent_->set_compensation_stop_gap(static_cast<uint8_t>(std::lround(value)));
  this->publish_state(this->parent_->get_compensation_stop_gap());
}

void CompensationStopGapNumber::dump_config() { LOG_NUMBER("", "Hlink AC compensation stop gap", this); }

void CompensationStopGapNumber::control(float value) {
  this->parent_->set_compensation_stop_gap(static_cast<uint8_t>(std::lround(value)));
  const float applied = this->parent_->get_compensation_stop_gap();
  this->pref_.save(&applied);
  this->publish_state(applied);
}

}  // namespace hlink_ac
}  // namespace esphome
