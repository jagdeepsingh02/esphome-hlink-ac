#pragma once

#include <cmath>
#include <string>
#include <vector>

#include "esphome/core/component.h"
#include "esphome/components/uart/uart.h"
#include "esphome/components/climate/climate.h"

#ifdef USE_SENSOR
#include "esphome/components/sensor/sensor.h"
#endif
#ifdef USE_BINARY_SENSOR
#include "esphome/components/binary_sensor/binary_sensor.h"
#endif
#ifdef USE_SWITCH
#include "esphome/components/switch/switch.h"
#endif
#ifdef USE_TEXT_SENSOR
#include "esphome/components/text_sensor/text_sensor.h"
#endif

namespace esphome {
namespace hlink_ac {

constexpr uint8_t HLINK_MSG_READ_BUFFER_SIZE = 64;
constexpr uint8_t ASCII_CR = 0x0D;

static const std::string HLINK_MSG_OK_TOKEN = "OK";
static const std::string HLINK_MSG_NG_TOKEN = "NG";

static const std::string TIMEOUT = "TIMEOUT";

constexpr uint8_t PROTOCOL_TARGET_TEMP_MIN = 10;
constexpr uint8_t PROTOCOL_TARGET_TEMP_MAX = 32;
constexpr float AUTO_MODE_TARGET_TEMPERATURE_DELTA_MIN = -3.0f;
constexpr float AUTO_MODE_TARGET_TEMPERATURE_DELTA_MAX = 3.0f;

constexpr uint32_t MIN_INTERVAL_BETWEEN_REQUESTS = 60;

constexpr uint32_t DEFAULT_STATUS_UPDATE_INTERVAL = 5000;

// Range of targets the compensation is allowed to send (same as the climate visual range).
constexpr float ROOM_COMPENSATION_TARGET_MIN = 16.0f;
constexpr float ROOM_COMPENSATION_TARGET_MAX = 32.0f;
// Room error span between two consecutive positive boost levels (+1 at boost_threshold, +2 at boost_threshold + 0.7)
constexpr float ROOM_COMPENSATION_LEVEL_SPAN = 0.7f;
// Hysteresis on the room error before dropping to a lower boost level
constexpr float ROOM_COMPENSATION_HYSTERESIS = 0.2f;
// A new target is sent once two consecutive AC sensor readings give it (discards a single bad reading)
constexpr uint8_t ROOM_COMPENSATION_CONFIRM_READINGS = 2;
// Minimum time between two automatic target writes
constexpr uint32_t ROOM_COMPENSATION_MIN_WRITE_INTERVAL_MS = 5000;
// Debug log of the compensation state at most this often (it is evaluated on every AC sensor reading)
constexpr uint32_t ROOM_COMPENSATION_LOG_INTERVAL_MS = 30000;
// Distance from the AC sensor sent at the stop level. H-Link reports the sensor in whole degrees (26 = 25.5-26.4)
// and the indoor unit switches off at its target + OFTMPW (~1 C, service manual): a gap of 2 always gets past it.
constexpr uint8_t ROOM_COMPENSATION_DEFAULT_STOP_GAP = 2;
constexpr uint8_t ROOM_COMPENSATION_MIN_STOP_GAP = 1;
constexpr uint8_t ROOM_COMPENSATION_MAX_STOP_GAP = 3;
// Room error (C short of the target) from which the gap becomes +1, also settable from Home Assistant
constexpr float ROOM_COMPENSATION_MIN_BOOST_THRESHOLD = 0.1f;
constexpr float ROOM_COMPENSATION_MAX_BOOST_THRESHOLD = 3.0f;
// Room temperature missing (Home Assistant not connected yet after a reboot, restarting, sensor unavailable): the
// compensation keeps what it has (last target sent, AC kept off) and acts without it only once it has been missing
// this long. Avoids writing the desired target to the AC for the few seconds after every boot.
constexpr uint32_t ROOM_COMPENSATION_ROOM_MISSING_GRACE_MS = 300000;
// Targets written before the compensation switches the AC off. The IR remote sends its whole state (target included)
// with every key, so a remote key pressed while the AC is kept off replaces them and can be told apart.
constexpr float ROOM_COMPENSATION_PLACEHOLDER_HEAT = 30.0f;
constexpr float ROOM_COMPENSATION_PLACEHOLDER_COOL = 18.0f;

// Pure helpers of the room temperature compensation (kept free of component state so they can be unit tested).
//
// The inverter AC modulates its compressor on the gap between its target and its own sensor: gap 0 keeps it running at
// minimum power, +1 drives it near full power, a negative gap stops it within about a minute. The compensation
// therefore drives that gap ("boost"): target = AC sensor + boost, re-sent within seconds whenever the AC sensor
// changes, where the boost level is chosen from how far the room is from the desired temperature.
namespace room_compensation {

// Boost level for a room error without hysteresis. `error` is positive when the room needs the AC to work
// (below the target when heating, above it when cooling).
//   error >= boost_threshold      -> +1 (+2 from boost_threshold + 0.7, ... up to max_boost)
//   error <= -stop_threshold      -> -1 (room past the target: let the compressor stop)
//   otherwise                     ->  0 (compressor at minimum power, no stop)
inline int8_t level_for_error(float error, float boost_threshold, float stop_threshold, int8_t max_boost) {
  if (std::isnan(error)) {
    return 0;
  }
  if (error >= boost_threshold) {
    const int level = 1 + static_cast<int>(std::floor((error - boost_threshold) / ROOM_COMPENSATION_LEVEL_SPAN));
    return static_cast<int8_t>(level > max_boost ? max_boost : level);
  }
  if (error <= -stop_threshold) {
    return -1;
  }
  return 0;
}

// Next boost level with hysteresis: a higher level is entered as soon as its threshold is reached, a lower level
// only once the error is `hysteresis` past the threshold. Avoids flapping between two levels.
inline int8_t next_boost(int8_t current, float error, float boost_threshold, float stop_threshold, int8_t max_boost,
                         float hysteresis = ROOM_COMPENSATION_HYSTERESIS) {
  const int8_t up = level_for_error(error, boost_threshold, stop_threshold, max_boost);
  if (up > current) {
    return up;
  }
  const int8_t down = level_for_error(error + hysteresis, boost_threshold, stop_threshold, max_boost);
  if (down < current) {
    return down;
  }
  return current;
}

// H-Link targets are whole degrees: round to the nearest one (a desired room target may have decimals).
inline float hlink_target(float temperature) { return std::round(temperature); }

// Gap between the target and the AC sensor for a boost level: the stop level (-1) uses stop_gap degrees, the other
// levels their own value.
inline int8_t gap_for_level(int8_t level, uint8_t stop_gap) {
  return level < 0 ? static_cast<int8_t>(-static_cast<int8_t>(stop_gap)) : level;
}

// Boost threshold set from Home Assistant: kept within the YAML range, in steps of 0.1 C.
inline float clamp_boost_threshold(float boost_threshold) {
  if (std::isnan(boost_threshold)) {
    return NAN;
  }
  float value = std::round(boost_threshold * 10.0f) / 10.0f;
  if (value < ROOM_COMPENSATION_MIN_BOOST_THRESHOLD) {
    value = ROOM_COMPENSATION_MIN_BOOST_THRESHOLD;
  } else if (value > ROOM_COMPENSATION_MAX_BOOST_THRESHOLD) {
    value = ROOM_COMPENSATION_MAX_BOOST_THRESHOLD;
  }
  return value;
}

// Room temperature missing for missing_ms: hold (write nothing) until grace_ms, then act without it.
inline bool room_missing_too_long(uint32_t missing_ms, uint32_t grace_ms) { return missing_ms >= grace_ms; }

// Power off: the stop level has been held for power_off_delay and the room is still at least power_off_threshold past
// the target (error <= -threshold). In a multi-split the stopped indoor unit still gets some hot gas and its fan keeps
// running, so the room may keep warming up at the stop level.
inline bool should_power_off(int8_t level, float error, float power_off_threshold, uint32_t stop_level_ms,
                             uint32_t power_off_delay_ms) {
  return level < 0 && !std::isnan(error) && error <= -power_off_threshold && stop_level_ms >= power_off_delay_ms;
}

// Power back on: the room is back within power_on_threshold of the target and the AC has been off for at least
// min_off_ms. Without a room reading there is nothing to decide on: the AC is given back (the caller waits
// ROOM_COMPENSATION_ROOM_MISSING_GRACE_MS first, so that a reboot or a Home Assistant restart does not switch it on).
inline bool should_power_on(float error, float power_on_threshold, uint32_t off_ms, uint32_t min_off_ms) {
  if (std::isnan(error)) {
    return true;
  }
  return error >= -power_on_threshold && off_ms >= min_off_ms;
}

// Settings read from the AC while the compensation keeps it off (raw H-Link values). A change nobody wrote over
// H-Link comes from the IR remote.
struct AcSettingsSnapshot {
  optional<uint16_t> mode;
  optional<uint16_t> fan;
  optional<uint16_t> target;
  optional<uint16_t> swing;
};

inline bool snapshot_field_changed(const optional<uint16_t> &before, const optional<uint16_t> &now) {
  return before.has_value() && now.has_value() && before.value() != now.value();
}

inline bool snapshot_changed(const AcSettingsSnapshot &before, const AcSettingsSnapshot &now) {
  return snapshot_field_changed(before.mode, now.mode) || snapshot_field_changed(before.fan, now.fan) ||
         snapshot_field_changed(before.target, now.target) || snapshot_field_changed(before.swing, now.swing);
}

// Completes the reference snapshot with values read for the first time (e.g. fan and swing, not read at boot).
inline void snapshot_fill_missing(AcSettingsSnapshot &before, const AcSettingsSnapshot &now) {
  if (!before.mode.has_value()) {
    before.mode = now.mode;
  }
  if (!before.fan.has_value()) {
    before.fan = now.fan;
  }
  if (!before.target.has_value()) {
    before.target = now.target;
  }
  if (!before.swing.has_value()) {
    before.swing = now.swing;
  }
}

// What the compensation is doing, shown in Home Assistant (text sensor "Compensation State").
struct CompensationStateInputs {
  bool link_lost{false};
  bool paused{false};
  bool has_status{false};  // power state and mode read from the AC at least once
  bool power_on{false};
  climate::ClimateMode mode{climate::ClimateMode::CLIMATE_MODE_OFF};
  bool eligible{false};  // plain HEAT or COOL with an absolute target
  bool room_missing{false};
  bool room_missing_too_long{false};
  int8_t level{0};
};

inline const char *mode_name(climate::ClimateMode mode) {
  switch (mode) {
    case climate::ClimateMode::CLIMATE_MODE_HEAT:
      return "HEAT";
    case climate::ClimateMode::CLIMATE_MODE_COOL:
      return "COOL";
    case climate::ClimateMode::CLIMATE_MODE_HEAT_COOL:
    case climate::ClimateMode::CLIMATE_MODE_AUTO:
      return "AUTO";
    case climate::ClimateMode::CLIMATE_MODE_DRY:
      return "DRY";
    case climate::ClimateMode::CLIMATE_MODE_FAN_ONLY:
      return "FAN";
    default:
      return "OFF";
  }
}

inline std::string compensation_state_text(const CompensationStateInputs &in) {
  if (in.link_lost) {
    return "H-Link lost";
  }
  if (in.paused) {
    return "paused (AC off)";
  }
  if (!in.has_status) {
    return "starting";
  }
  if (!in.power_on) {
    return "inactive (AC off)";
  }
  if (!in.eligible) {
    if (in.mode == climate::ClimateMode::CLIMATE_MODE_HEAT || in.mode == climate::ClimateMode::CLIMATE_MODE_COOL) {
      return "inactive (away)";
    }
    return std::string("inactive (mode ") + mode_name(in.mode) + ")";
  }
  if (in.room_missing) {
    return in.room_missing_too_long ? "no room temperature (desired target sent)" : "waiting for room temperature";
  }
  if (in.level > 0) {
    return "boost +" + std::to_string(in.level);
  }
  return in.level < 0 ? "stop" : "normal";
}

}  // namespace room_compensation

// H-Link watchdog: the AC is considered silent when no reply (OK or NG) arrived for the timeout. Before the first reply
// the time is counted from boot.
constexpr uint32_t HLINK_DEFAULT_TIMEOUT_MS = 120000;
// While the AC stays silent the error is logged again this often
constexpr uint32_t HLINK_LOST_REMINDER_MS = 600000;
// Diagnostic counters (timeouts, errors) are published at most this often
constexpr uint32_t DIAGNOSTICS_COUNTERS_PUBLISH_INTERVAL_MS = 60000;
// Compensation level and state are refreshed at most this often
constexpr uint32_t DIAGNOSTICS_STATE_PUBLISH_INTERVAL_MS = 1000;

inline bool hlink_link_lost(uint32_t now_ms, uint32_t last_reply_ms, uint32_t timeout_ms) {
  return now_ms - last_reply_ms >= timeout_ms;
}

// Register probe: reads of arbitrary H-Link addresses, sent only while the bus is idle (debugging aid).
namespace probe {

constexpr size_t MAX_ADDRESSES = 16;
// At most one probe read per second
constexpr uint32_t MIN_INTERVAL_MS = 1000;
// Shortest repeat period of a probe list
constexpr uint32_t MIN_REPEAT_S = 5;

struct ProbeRequest {
  std::vector<uint16_t> addresses;
  uint32_t repeat_s{0};  // 0 = read the list once
};

inline int hex_digit_value(char c) {
  if (c >= '0' && c <= '9') {
    return c - '0';
  }
  if (c >= 'A' && c <= 'F') {
    return c - 'A' + 10;
  }
  if (c >= 'a' && c <= 'f') {
    return c - 'a' + 10;
  }
  return -1;
}

// Parses "0007,0008,0202@10": up to MAX_ADDRESSES four-digit hex addresses separated by commas, semicolons or
// spaces, and an optional "@seconds" repeat period (at least MIN_REPEAT_S). An empty text or "stop" gives an empty
// list. Returns false with a message on a malformed request. Reads only: there is no way to write a value.
inline bool parse_request(const std::string &text, ProbeRequest &out, std::string &error) {
  out = ProbeRequest{};
  std::string list = text;
  const size_t at = text.find('@');
  if (at != std::string::npos) {
    list = text.substr(0, at);
    const std::string repeat = text.substr(at + 1);
    if (repeat.empty() || repeat.size() > 5) {
      error = "invalid repeat period";
      return false;
    }
    uint32_t seconds = 0;
    for (const char c : repeat) {
      if (c < '0' || c > '9') {
        error = "invalid repeat period";
        return false;
      }
      seconds = seconds * 10 + static_cast<uint32_t>(c - '0');
    }
    if (seconds < MIN_REPEAT_S) {
      error = "repeat period shorter than 5 s";
      return false;
    }
    out.repeat_s = seconds;
  }
  std::string token;
  bool stop = false;
  auto flush_token = [&]() -> bool {
    if (token.empty()) {
      return true;
    }
    if (token == "stop" || token == "STOP") {
      stop = true;
      token.clear();
      return true;
    }
    if (token.size() != 4) {
      error = "address " + token + " is not 4 hex digits";
      return false;
    }
    uint16_t address = 0;
    for (const char c : token) {
      const int digit = hex_digit_value(c);
      if (digit < 0) {
        error = "address " + token + " is not 4 hex digits";
        return false;
      }
      address = static_cast<uint16_t>((address << 4) | digit);
    }
    if (out.addresses.size() >= MAX_ADDRESSES) {
      error = "more than 16 addresses";
      return false;
    }
    out.addresses.push_back(address);
    token.clear();
    return true;
  };
  for (const char c : list) {
    if (c == ',' || c == ';' || c == ' ') {
      if (!flush_token()) {
        return false;
      }
    } else {
      token += c;
    }
  }
  if (!flush_token()) {
    return false;
  }
  if (stop) {
    out.addresses.clear();
    out.repeat_s = 0;
  }
  return true;
}

}  // namespace probe

namespace room_compensation {

// Target to send: AC sensor + boost (boost already signed: negative when cooling), rounded to a whole degree,
// kept within desired +- max_offset (bounds rounded inwards, so a fractional desired target still gives a whole
// degree inside them) and the AC range.
inline float compensated_target(float ac_sensor, float boost, float desired, float max_offset) {
  float target = std::round(ac_sensor + boost);
  const float upper = std::floor(desired + max_offset);
  const float lower = std::ceil(desired - max_offset);
  if (target > upper) {
    target = upper;
  } else if (target < lower) {
    target = lower;
  }
  if (target < ROOM_COMPENSATION_TARGET_MIN) {
    target = ROOM_COMPENSATION_TARGET_MIN;
  } else if (target > ROOM_COMPENSATION_TARGET_MAX) {
    target = ROOM_COMPENSATION_TARGET_MAX;
  }
  return target;
}

// Confirms a value once it has been seen on `needed` consecutive readings.
class ReadingConfirmer {
 public:
  bool update(float value, uint8_t needed) {
    if (std::isnan(this->candidate_) || this->candidate_ != value) {
      this->candidate_ = value;
      this->count_ = 1;
    } else if (this->count_ < 255) {
      this->count_++;
    }
    return this->count_ >= needed;
  }
  void reset() {
    this->candidate_ = NAN;
    this->count_ = 0;
  }

 protected:
  float candidate_{NAN};
  uint8_t count_{0};
};

}  // namespace room_compensation

enum HlinkComponentState : uint8_t {
  INIT,
  IDLE,
  REQUEST_NEXT_STATUS_FEATURE,
  READ_FEATURE_RESPONSE,
  POLL_DONE,
  PUBLISH_UPDATE_IF_ANY,
  CAPTURE_TARGET_TEMPERATURE,
  APPLY_REQUEST,
  ACK_APPLIED_REQUEST
};

struct HlinkEntityStatus {
  optional<bool> power_state;
  optional<uint16_t> hlink_climate_mode;
  optional<esphome::climate::ClimateMode> mode;
  optional<esphome::climate::ClimateAction> action;
  optional<float> current_temperature;
  optional<float> target_temperature;
  optional<esphome::climate::ClimateFanMode> fan_mode;
  optional<esphome::climate::ClimateSwingMode> swing_mode;
  optional<bool> leave_home_enabled;
  optional<std::string> model_name;
  // Raw H-Link values of target, fan and swing, kept also while the AC is off (the parsed values are not)
  optional<uint16_t> raw_target_temperature;
  optional<uint16_t> raw_fan_mode;
  optional<uint16_t> raw_swing_mode;
#ifdef USE_SWITCH
  optional<bool> remote_control_lock;
#endif
  bool has_minimal_hvac_status() {
    return power_state.has_value() && current_temperature.has_value() && target_temperature.has_value() &&
           mode.has_value();
  }
};

enum FeatureType : uint16_t {
  POWER_STATE = 0x0000,
  MODE = 0x0001,
  FAN_MODE = 0x0002,
  TARGET_TEMP = 0x0003,
  REMOTE_CONTROL_LOCK = 0x0006,
  CLEAN_FILTER_WARNING_RESET = 0x0007,
  SWING_MODE = 0x0014,
  CURRENT_INDOOR_TEMP = 0x0100,
  CURRENT_OUTDOOR_TEMP = 0x0102,  // Available only when unit is working, otherwise might return 7E value
  LEAVE_HOME_STATUS_WRITE = 0x0300,
  ACTIVITY_STATUS = 0x0301,  // 0000=Stand-by FFFF=Active
  AIR_FILTER_WARNING = 0x302,
  LEAVE_HOME_STATUS_READ = 0x0304,
  BEEPER = 0x0800,  // Triggers beeper sound
  MODEL_NAME = 0x0900,
};

constexpr uint16_t HLINK_MODE_HEAT = 0x0010;
constexpr uint16_t HLINK_MODE_HEAT_AUTO = 0x8010;
constexpr uint16_t HLINK_MODE_COOL = 0x0040;
constexpr uint16_t HLINK_MODE_COOL_AUTO = 0x8040;
constexpr uint16_t HLINK_MODE_DRY = 0x0020;
constexpr uint16_t HLINK_MODE_DRY_AUTO = 0x8020;
constexpr uint16_t HLINK_MODE_FAN = 0x0050;
constexpr uint16_t HLINK_MODE_AUTO = 0x8000;

constexpr uint8_t HLINK_SWING_OFF = 0x00;
constexpr uint8_t HLINK_SWING_VERTICAL = 0x01;
constexpr uint8_t HLINK_SWING_HORIZONTAL = 0x02;
constexpr uint8_t HLINK_SWING_BOTH = 0x03;

constexpr uint8_t HLINK_FAN_AUTO = 0x00;
constexpr uint8_t HLINK_FAN_HIGH = 0x01;
constexpr uint8_t HLINK_FAN_MEDIUM = 0x02;
constexpr uint8_t HLINK_FAN_LOW = 0x03;
constexpr uint8_t HLINK_FAN_QUIET = 0x04;

constexpr uint16_t HLINK_REMOTE_LOCK_ON = 0x0001;
constexpr uint16_t HLINK_REMOTE_LOCK_OFF = 0x0000;

constexpr uint8_t HLINK_BEEP_ACTION = 0x07;

constexpr uint16_t HLINK_ACTIVE_ON = 0xFFFF;

const uint8_t HLINK_LEAVE_HOME_ENABLED = 0x80;
const uint8_t HLINK_LEAVE_HOME_DISABLED = 0x00;

const uint16_t HLINK_ENABLE_LEAVE_HOME = 0x0040;
const uint16_t HLINK_DISABLE_LEAVE_HOME = 0x0000;

struct HlinkRequestFrame {
  enum class Type { MT, ST };
  struct ProgramPayload {
    uint16_t address;
    optional<std::vector<uint8_t>> data;
  };
  Type type;
  ProgramPayload p;

  static HlinkRequestFrame with_uint8(HlinkRequestFrame::Type type, uint16_t address, uint8_t data) {
    return {type, {address, std::vector<uint8_t>{data}}};
  }

  static HlinkRequestFrame with_uint16(HlinkRequestFrame::Type type, uint16_t address, uint16_t data) {
    return {
        type,
        {address, std::vector<uint8_t>{static_cast<uint8_t>((data >> 8) & 0xFF), static_cast<uint8_t>(data & 0xFF)}}};
  }

  static HlinkRequestFrame with_string(HlinkRequestFrame::Type type, uint16_t address, const std::string &data) {
    std::vector<uint8_t> vector_data;
    for (size_t i = 0; i < data.length(); i += 2) {
      vector_data.push_back(static_cast<uint8_t>(std::stoi(data.substr(i, 2), nullptr, 16)));
    }
    return {type, {address, vector_data}};
  }
};
struct HlinkResponseFrame {
  enum class Status { NOTHING, PARTIAL, OK, NG, INVALID };
  Status status;
  optional<std::vector<uint8_t>> p_value;
  uint16_t checksum;

  optional<uint16_t> p_value_as_uint16() const {
    if (!p_value.has_value() || p_value->empty()) {
      return {};
    }
    if (p_value->size() == 1) {
      return static_cast<uint16_t>((*p_value)[0]);
    }
    return (static_cast<uint16_t>((*p_value)[0]) << 8) | static_cast<uint16_t>((*p_value)[1]);
  }

  optional<int8_t> p_value_as_int8() const {
    if (!p_value.has_value() || p_value->size() != 1) {
      return {};
    }
    return static_cast<int8_t>((*p_value)[0]);
  }

  optional<std::string> p_value_as_string() const {
    if (!p_value.has_value()) {
      return {};
    }
    std::string hex_string;
    for (const auto &byte : *p_value) {
      char buffer[3];
      sprintf(buffer, "%02X", byte);
      hex_string += buffer;
    }
    return hex_string;
  }
};

struct HlinkRequest {
  HlinkRequestFrame request_frame;
  std::function<void(const HlinkResponseFrame &response)> ok_callback;
  std::function<void()> ng_callback;
  std::function<void()> invalid_callback;
  std::function<void()> timeout_callback;
};

struct PollCycleDefinition {
  std::vector<HlinkRequest> features;
  // Invoked when all features of the cycle have been polled successfully.
  std::function<HlinkComponentState()> on_completed = {};
  // Invoked when the polling cycle cannot be completed (timeout or a failed feature).
  std::function<HlinkComponentState()> on_failure = {};
};

// Run state and lifecycle of a single polling cycle.
class PollingCycle {
 public:
  void start(PollCycleDefinition def) {
    this->def_ = std::move(def);
    this->requested_feature_index_ = 0;
    this->feature_failure_ = false;
    this->active_ = true;
  }

  void clear() {
    this->active_ = false;
    this->requested_feature_index_ = 0;
    this->feature_failure_ = false;
    this->def_ = {};
  }

  bool is_active() const { return this->active_; }

  const HlinkRequest &current_request() const { return this->def_.features[this->requested_feature_index_]; }

  bool has_more_features() const {
    return this->active_ && this->requested_feature_index_ + 1 < this->def_.features.size();
  }

  void advance() { this->requested_feature_index_++; }

  void mark_feature_failure() { this->feature_failure_ = true; }

  bool has_feature_failure() const { return this->feature_failure_; }

  HlinkComponentState dispatch_completion() const {
    return this->def_.on_completed ? this->def_.on_completed() : PUBLISH_UPDATE_IF_ANY;
  }

  HlinkComponentState dispatch_failure() const { return this->def_.on_failure ? this->def_.on_failure() : IDLE; }

  uint32_t timeout_ms() const { return this->def_.features.size() * 500; }

  int get_requested_feature_index_for_debug() const { return this->requested_feature_index_; }

 private:
  bool active_{false};
  uint16_t requested_feature_index_{0};
  bool feature_failure_{false};
  PollCycleDefinition def_;
};

struct ComponentStatus {
  HlinkComponentState state = IDLE;
  std::string hlink_response_buffer = std::string(HLINK_MSG_READ_BUFFER_SIZE, '\0');
  uint8_t hlink_response_buffer_index = 0;
  std::unique_ptr<HlinkRequest> current_request = nullptr;
  std::vector<HlinkRequest> polling_features = {};
  optional<HlinkRequest> low_priority_hlink_request = {};
  PollingCycle polling_cycle;
  uint32_t status_update_interval_ms = DEFAULT_STATUS_UPDATE_INTERVAL;
  uint32_t non_idle_timeout_limit_ms = 0;
  uint32_t last_status_polling_finished_at_ms = 0;
  uint32_t last_frame_received_at_ms = 0;
  uint32_t timeout_counter_started_at_ms = 0;
  uint8_t requests_left_to_apply = 0;

  void reset_state() {
    state = IDLE;
    timeout_counter_started_at_ms = 0;
    non_idle_timeout_limit_ms = 0;
    last_status_polling_finished_at_ms = 0;
    requests_left_to_apply = 0;
    current_request = nullptr;
    polling_cycle.clear();
  }

  void reset_response_buffer() {
    hlink_response_buffer_index = 0;
    hlink_response_buffer.assign(HLINK_MSG_READ_BUFFER_SIZE, '\0');
  }
};

struct SendHlinkCmdResult {
  std::string result_status;
  std::string cmd_type;
  std::string request_address;
  optional<std::string> request_data;
  optional<std::string> response_data;
};

#ifdef USE_SENSOR
enum class SensorType {
  OUTDOOR_TEMPERATURE = 0,
  INDOOR_TEMPERATURE = 1,
  // Target temperature actually set on the AC over H-Link (shifted by the room compensation, if enabled)
  AC_TARGET_TEMPERATURE = 2,
  // Requests the AC did not answer, since boot
  HLINK_TIMEOUTS = 3,
  // NG and invalid replies, since boot
  HLINK_ERRORS = 4,
  // Room compensation level: -1 stop, 0 normal, +1.. boost (unknown when the compensation is inactive)
  COMPENSATION_LEVEL = 5,
  // Used to count the number of sensors in the enum
  COUNT,
};
#endif
#ifdef USE_BINARY_SENSOR
enum class BinarySensorType {
  AIR_FILTER_WARNING = 0,
  // H-Link watchdog: off when the AC has not replied for hlink_timeout
  HLINK_CONNECTED = 1,
  COUNT,
};
#endif
#ifdef USE_TEXT_SENSOR
enum class TextSensorType {
  MODEL_NAME,
  // Results of the register probe
  PROBE,
  // What the room compensation is doing ("normal", "stop", "paused (AC off)", "H-Link lost", ...)
  COMPENSATION_STATE,
  COUNT,
};
#endif

struct StoredTargetTemperatures {
  optional<float> heat_target_temperature;
  optional<float> cool_target_temperature;
  optional<float> heat_cool_target_temperature;
  optional<float> dry_target_temperature;
};

struct HlinkAcSettings {
  bool beeper_enabled;
  // Last user-set target temperatures per mode. NAN means the temperature was never set.
  float heat_target_temperature;
  float cool_target_temperature;
  float heat_cool_target_temperature;
  float dry_target_temperature;
  // Room compensation: target wanted by the user and the (shifted) target last sent to the AC. NAN when unused.
  // Persisted so that after a reboot the shifted target read from the AC is not mistaken for the user's choice.
  float compensation_desired_target;
  float compensation_sent_target;
  // Room compensation power off: 1 while the compensation keeps the AC off, in mode 0 = heat / 1 = cool, and the
  // placeholder target written before switching it off (NAN when none).
  uint8_t compensation_paused;
  uint8_t compensation_pause_mode;
  float compensation_pause_placeholder;
};

// Layout of HlinkAcSettings before the power off fields, read once to migrate the stored settings.
struct HlinkAcSettingsV1 {
  bool beeper_enabled;
  float heat_target_temperature;
  float cool_target_temperature;
  float heat_cool_target_temperature;
  float dry_target_temperature;
  float compensation_desired_target;
  float compensation_sent_target;
};

static const uint8_t REQUESTS_QUEUE_SIZE = 16;
class CircularRequestsQueue {
 public:
  int8_t enqueue(std::unique_ptr<HlinkRequest> request);
  std::unique_ptr<HlinkRequest> dequeue();
  bool is_empty();
  bool is_full();
  uint8_t size();

 protected:
  int front_{-1};
  int rear_{-1};
  uint8_t size_{0};
  std::unique_ptr<HlinkRequest> requests_[REQUESTS_QUEUE_SIZE];
};

class HlinkAc : public Component, public uart::UARTDevice, public climate::Climate {
#ifdef USE_SWITCH
 public:
  void set_remote_lock_switch(switch_::Switch *sw);
  void set_remote_lock_state(bool state);
  void set_beeper_switch(switch_::Switch *sw);
  void handle_beep_state_change(bool state);

 protected:
  switch_::Switch *remote_lock_switch_{nullptr};
  switch_::Switch *beeper_switch_{nullptr};

 public:
  // Turned off by the watchdog when the H-Link is lost while the compensation keeps the AC off
  void set_compensation_power_off_switch(switch_::Switch *sw) { this->compensation_power_off_switch_ = sw; }

 protected:
  switch_::Switch *compensation_power_off_switch_{nullptr};
#endif
#ifdef USE_SENSOR
 public:
  void set_sensor(SensorType type, sensor::Sensor *s);

 protected:
  void update_sensor_state_(sensor::Sensor *sensor, float value);
  sensor::Sensor *indoor_temperature_sensor_{nullptr};
  sensor::Sensor *outdoor_temperature_sensor_{nullptr};
  sensor::Sensor *ac_target_temperature_sensor_{nullptr};
  sensor::Sensor *hlink_timeouts_sensor_{nullptr};
  sensor::Sensor *hlink_errors_sensor_{nullptr};
  sensor::Sensor *compensation_level_sensor_{nullptr};

 public:
  void set_room_temperature_sensor(sensor::Sensor *sensor, float max_offset, int max_boost, float boost_threshold,
                                   float stop_threshold, uint32_t level_hold_time_ms);

 protected:
  sensor::Sensor *room_temperature_sensor_{nullptr};
#endif
#ifdef USE_BINARY_SENSOR
 public:
  void set_binary_sensor(BinarySensorType type, binary_sensor::BinarySensor *s);

 protected:
  binary_sensor::BinarySensor *air_filter_warning_sensor_{nullptr};
  binary_sensor::BinarySensor *hlink_connected_sensor_{nullptr};
#endif
#ifdef USE_TEXT_SENSOR
 public:
  void set_text_sensor(TextSensorType type, text_sensor::TextSensor *sens);
  void set_debug_text_sensor(uint16_t address, text_sensor::TextSensor *sens);
  void set_debug_discovery_text_sensor(text_sensor::TextSensor *sens);

  void start_debug_discovery();
  void stop_debug_discovery();

 protected:
  bool debug_discovery_running_{false};
  text_sensor::TextSensor *model_name_text_sensor_{nullptr};
  text_sensor::TextSensor *debug_discovery_text_sensor_{nullptr};
  text_sensor::TextSensor *probe_text_sensor_{nullptr};
  text_sensor::TextSensor *compensation_state_text_sensor_{nullptr};
#endif
 public:
  HlinkAc();
  // ----- COMPONENT -----
  void setup() override;
  void loop() override;
  void dump_config() override;
  // ----- END COMPONENT -----
  // ----- CLIMATE -----
  void control(const climate::ClimateCall &call) override;
  climate::ClimateTraits traits() override;
  void set_supported_climate_modes(esphome::climate::ClimateModeMask modes);
  void set_supported_swing_modes(esphome::climate::ClimateSwingModeMask modes);
  void set_supported_fan_modes(esphome::climate::ClimateFanModeMask modes);
  void set_supported_climate_presets(esphome::climate::ClimatePresetMask presets);
  void set_support_hvac_actions(bool support_hvac_actions);
  // ----- END CLIMATE -----

  void reset_air_filter_clean_warning();
  void set_status_update_interval(uint32_t interval_ms);
  void set_reference_temperature(float reference_temperature);
  void set_remember_target_temperatures(bool remember);
  void set_current_temperature_offset(float offset);
  float get_current_temperature_offset() const { return this->current_temperature_offset_; }
  void send_hlink_cmd(std::string cmd_type, std::string address, optional<std::string> data);
  void add_send_hlink_cmd_result_callback(std::function<void(const SendHlinkCmdResult &)> &&callback);
  // Register probe: MT reads of the addresses in `request` ("0007,0008@10"), one per second while the bus is idle.
  void probe(const std::string &request);
  // Room compensation: distance from the AC sensor at the stop level (1-3) and power off on/off.
  void set_compensation_stop_gap(uint8_t stop_gap);
  uint8_t get_compensation_stop_gap() const { return this->compensation_stop_gap_; }
  // Room compensation: room error (C short of the target) from which the gap becomes +1 (0.1-3.0).
  void set_compensation_boost_threshold(float boost_threshold);
  float get_compensation_boost_threshold() const { return this->compensation_boost_threshold_; }
  void set_compensation_power_off_enabled(bool enabled);
  void set_compensation_power_off(float power_off_threshold, float power_on_threshold, uint32_t power_off_delay_ms,
                                  uint32_t power_off_min_time_ms, bool placeholder);
  bool is_compensation_paused() const { return this->compensation_paused_; }
  // H-Link watchdog: time without any reply after which the AC is reported as silent
  void set_hlink_timeout(uint32_t timeout_ms) { this->hlink_timeout_ms_ = timeout_ms; }
  // Unset until the first reply or the first timeout
  optional<bool> is_hlink_connected() const { return this->hlink_connected_; }
  uint32_t get_hlink_timeouts() const { return this->hlink_timeouts_; }
  uint32_t get_hlink_errors() const { return this->hlink_errors_; }

 protected:
  ComponentStatus status_ = ComponentStatus();
  HlinkEntityStatus hlink_entity_status_ = HlinkEntityStatus();
  climate::ClimateTraits traits_ = climate::ClimateTraits();
  float reference_temperature_{25.0f};
  bool remember_target_temperatures_{false};
  // Correction (in C) added to the indoor temperature reported by the AC
  float current_temperature_offset_{0.0f};
  // Indoor unit sensor reading without current_temperature_offset (the value the AC regulates on)
  optional<float> raw_indoor_temperature_;
  // ----- Room temperature compensation -----
  float compensation_max_offset_{6.0f};
  int8_t compensation_max_boost_{1};
  float compensation_boost_threshold_{1.0f};
  float compensation_stop_threshold_{0.2f};
  uint32_t compensation_level_hold_time_ms_{180000};
  // Target wanted by the user (shown in HA) and target last sent to the AC
  optional<float> compensation_desired_target_;
  optional<float> compensation_sent_target_;
  // Current boost level (gap between the target and the AC sensor), 0 = compressor at minimum power
  int8_t compensation_boost_{0};
  uint32_t compensation_level_changed_ms_{0};
  bool compensation_level_change_allowed_now_{true};
  uint32_t compensation_last_log_ms_{0};
  uint32_t compensation_last_write_ms_{0};
  bool compensation_has_written_{false};
  room_compensation::ReadingConfirmer compensation_confirmer_;
  bool compensation_recompute_now_{true};  // first calculation right after boot
  // Set by every AC sensor reading: the compensation is evaluated right after it
  bool compensation_new_reading_{false};
  // True while a target written by the compensation has not been acknowledged yet
  bool compensation_write_pending_{false};
  // Skip the beeper for the next batch of requests (automatic corrections must be silent)
  bool suppress_next_beep_{false};
  // Distance from the AC sensor sent at the stop level
  uint8_t compensation_stop_gap_{ROOM_COMPENSATION_DEFAULT_STOP_GAP};
  // Since when the room temperature (or the AC sensor) is missing, unset while both are known
  optional<uint32_t> compensation_room_missing_since_ms_;
  // Since when the stop level is held (unset at the other levels)
  optional<uint32_t> compensation_stop_level_since_ms_;
  // ----- Room compensation power off ("pause": the compensation switched the AC off) -----
  bool compensation_power_off_enabled_{false};
  float compensation_power_off_threshold_{0.5f};
  float compensation_power_on_threshold_{0.0f};
  uint32_t compensation_power_off_delay_ms_{600000};
  uint32_t compensation_power_off_min_time_ms_{300000};
  bool compensation_use_placeholder_{true};
  bool compensation_paused_{false};
  climate::ClimateMode compensation_pause_mode_{climate::ClimateMode::CLIMATE_MODE_HEAT};
  uint32_t compensation_paused_at_ms_{0};
  // Placeholder target written before the power off, until a later target write replaces it
  optional<float> compensation_placeholder_;
  // AC settings read at the start of the pause, compared on every polling cycle to spot the IR remote
  room_compensation::AcSettingsSnapshot compensation_pause_snapshot_;
  bool compensation_pause_snapshot_pending_{false};
  // The pause was restored after a reboot: the first snapshot also checks that the placeholder is still there
  bool compensation_pause_restored_{false};
  // The power off switch was turned off during the pause: power on at the next polling cycle
  bool compensation_pause_resume_requested_{false};
  void update_compensation_stop_level_since_(uint32_t now);
  // Tracks since when the room temperature is missing; true once it has been missing for the grace time.
  bool room_missing_too_long_(bool missing);
  void enter_compensation_pause_(climate::ClimateMode mode, float error);
  void resume_from_compensation_pause_(const char *reason);
  void end_compensation_pause_(const char *reason);
  void update_compensation_pause_();
  room_compensation::AcSettingsSnapshot read_ac_settings_snapshot_() const;
  float placeholder_for_(climate::ClimateMode mode) const {
    return mode == climate::ClimateMode::CLIMATE_MODE_COOL ? ROOM_COMPENSATION_PLACEHOLDER_COOL
                                                           : ROOM_COMPENSATION_PLACEHOLDER_HEAT;
  }
  // ----- H-Link watchdog and diagnostics -----
  uint32_t hlink_timeout_ms_{HLINK_DEFAULT_TIMEOUT_MS};
  // Time of boot (setup) and of the last OK/NG reply
  uint32_t hlink_watch_started_ms_{0};
  optional<uint32_t> hlink_last_reply_ms_;
  optional<bool> hlink_connected_;
  uint32_t hlink_lost_logged_ms_{0};
  uint32_t hlink_timeouts_{0};
  uint32_t hlink_errors_{0};
  uint32_t diagnostics_counters_published_ms_{0};
  uint32_t diagnostics_state_published_ms_{0};
  bool diagnostics_counters_published_{false};
  void update_hlink_connection_();
  void on_hlink_lost_(uint32_t silent_ms);
  void on_hlink_restored_(uint32_t silent_ms);
  void publish_diagnostics_(bool force);
  room_compensation::CompensationStateInputs compensation_state_inputs_() const;
  // ----- Register probe -----
  std::vector<uint16_t> probe_addresses_;
  size_t probe_index_{0};
  uint32_t probe_repeat_ms_{0};
  uint32_t probe_round_started_ms_{0};
  uint32_t probe_last_read_ms_{0};
  bool probe_has_read_{false};
  bool probe_active_{false};
  void schedule_probe_();
  void publish_probe_result_(uint16_t address, const std::string &result);
  bool has_room_compensation_() const;
  float room_temperature_() const;
  bool is_compensation_eligible_() const;
  float compensation_room_error_(float room, climate::ClimateMode mode) const;
  float compensation_target_for_(float desired, int8_t boost, climate::ClimateMode mode) const;
  void update_room_compensation_();
  void send_compensated_target_(float target, bool silent);
  void reset_room_compensation_();
  StoredTargetTemperatures stored_target_temperatures_;
  CircularRequestsQueue pending_action_requests_;
  ESPPreferenceObject rtc_;
  CallbackManager<void(const SendHlinkCmdResult &)> send_hlink_cmd_result_callback_{};
  virtual uint32_t current_time_ms() const { return millis(); }
  void refresh_non_idle_timeout_(uint32_t non_idle_timeout_limit_ms);
  void refresh_status_polling_finished_at_() {
    this->status_.last_status_polling_finished_at_ms = this->current_time_ms();
  }
  bool reached_timeout_threshold_() const;
  bool can_send_next_frame_() const;
  bool can_start_next_polling_() const;
  void request_status_update_();
  void start_poll_cycle_(PollCycleDefinition def);
  HlinkRequest make_power_state_request_();
  HlinkRequest make_mode_request_();
  HlinkRequest make_target_temp_request_();
  HlinkRequest make_current_temp_request_();
  HlinkRequest make_fan_mode_request_();
  HlinkRequest make_swing_mode_request_();
  HlinkRequest make_leave_home_request_();
  HlinkRequest make_activity_status_request_();
#ifdef USE_SWITCH
  HlinkRequest make_remote_control_lock_request_();
#endif
#ifdef USE_SENSOR
  HlinkRequest make_current_outdoor_temp_request_();
#endif
#ifdef USE_BINARY_SENSOR
  HlinkRequest make_air_filter_warning_request_();
#endif
#ifdef USE_TEXT_SENSOR
  HlinkRequest make_model_name_request_();
  HlinkRequest make_debug_request_(uint16_t address, text_sensor::TextSensor *sens);
#endif
  bool handle_hlink_request_response_(const HlinkRequest &request, const HlinkResponseFrame &response);
  void publish_updates_if_any_();
  void enqueue_remembered_target_temperature_(esphome::climate::ClimateMode mode);
  optional<float> *stored_target_temperature_for_(esphome::climate::ClimateMode mode);
  void capture_target_temperature_from_status_();
  optional<float> restore_target_temperature_(float value, float min_temperature, float max_temperature) const;
  HlinkResponseFrame read_hlink_frame_();
  void write_hlink_frame_(HlinkRequestFrame frame);
  void enqueue_request_(HlinkRequestFrame request_frame,
                        std::function<void(const HlinkResponseFrame &response)> ok_callback = nullptr,
                        std::function<void()> ng_callback = nullptr, std::function<void()> invalid_callback = nullptr,
                        std::function<void()> timeout_callback = nullptr);
  // ----- Utils -----
  bool is_nanable_equal_(float a, float b) { return (std::isnan(a) && std::isnan(b)) || (a == b); }
  bool is_auto_temperature_mode_(uint16_t mode) const {
    return mode == HLINK_MODE_AUTO || mode == HLINK_MODE_HEAT_AUTO || mode == HLINK_MODE_COOL_AUTO ||
           mode == HLINK_MODE_DRY_AUTO;
  }
  float auto_min_temperature_() const { return this->reference_temperature_ + AUTO_MODE_TARGET_TEMPERATURE_DELTA_MIN; }
  float auto_max_temperature_() const { return this->reference_temperature_ + AUTO_MODE_TARGET_TEMPERATURE_DELTA_MAX; }
  float clamp_auto_temperature_(float temperature) const {
    const float lo = this->auto_min_temperature_();
    const float hi = this->auto_max_temperature_();
    if (temperature < lo)
      return lo;
    if (temperature > hi)
      return hi;
    return temperature;
  }
  // Expects a value already clamped to the auto-mode range.
  uint16_t encode_auto_temperature_(float temperature) const {
    int8_t offset = static_cast<int8_t>(temperature - this->reference_temperature_);
    return static_cast<uint16_t>(static_cast<uint8_t>(offset)) + 0xFF00;
  }
  std::string format_target_temperature_log_(optional<float> target_temperature, bool show_auto_offset) const;
  virtual void save_settings_();
};
}  // namespace hlink_ac
}  // namespace esphome
