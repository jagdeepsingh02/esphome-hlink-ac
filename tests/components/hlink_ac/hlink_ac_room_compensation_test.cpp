#include "common.h"
#include "hlink_test_utils.h"

namespace esphome::hlink_ac::testing {

using room_compensation::compensated_target;
using room_compensation::hlink_target;
using room_compensation::level_for_error;
using room_compensation::next_boost;
using room_compensation::ReadingConfirmer;

constexpr float BOOST_THRESHOLD = 1.0f;
constexpr float STOP_THRESHOLD = 0.2f;
constexpr int8_t MAX_BOOST = 1;

// ----- level_for_error -----

TEST(HlinkRoomCompensationTest, LevelZeroNearTarget) {
  // Gap 0 keeps the compressor at minimum power: used from 0.2 past the target up to 1 degree short of it
  EXPECT_EQ(level_for_error(0.0f, BOOST_THRESHOLD, STOP_THRESHOLD, MAX_BOOST), 0);
  EXPECT_EQ(level_for_error(0.6f, BOOST_THRESHOLD, STOP_THRESHOLD, MAX_BOOST), 0);
  EXPECT_EQ(level_for_error(0.99f, BOOST_THRESHOLD, STOP_THRESHOLD, MAX_BOOST), 0);
  EXPECT_EQ(level_for_error(-0.19f, BOOST_THRESHOLD, STOP_THRESHOLD, MAX_BOOST), 0);
}

TEST(HlinkRoomCompensationTest, LevelOneFromBoostThreshold) {
  EXPECT_EQ(level_for_error(1.0f, BOOST_THRESHOLD, STOP_THRESHOLD, MAX_BOOST), 1);
  EXPECT_EQ(level_for_error(5.0f, BOOST_THRESHOLD, STOP_THRESHOLD, MAX_BOOST), 1);
}

TEST(HlinkRoomCompensationTest, HigherLevelsOnlyWithHigherMaxBoost) {
  EXPECT_EQ(level_for_error(1.69f, BOOST_THRESHOLD, STOP_THRESHOLD, 2), 1);
  EXPECT_EQ(level_for_error(1.75f, BOOST_THRESHOLD, STOP_THRESHOLD, 2), 2);
  EXPECT_EQ(level_for_error(5.0f, BOOST_THRESHOLD, STOP_THRESHOLD, 2), 2);
  EXPECT_EQ(level_for_error(5.0f, BOOST_THRESHOLD, STOP_THRESHOLD, 3), 3);
}

TEST(HlinkRoomCompensationTest, LevelMinusOnePastTarget) {
  EXPECT_EQ(level_for_error(-0.2f, BOOST_THRESHOLD, STOP_THRESHOLD, MAX_BOOST), -1);
  EXPECT_EQ(level_for_error(-2.0f, BOOST_THRESHOLD, STOP_THRESHOLD, MAX_BOOST), -1);
}

TEST(HlinkRoomCompensationTest, LevelNanErrorIsZero) {
  EXPECT_EQ(level_for_error(NAN, BOOST_THRESHOLD, STOP_THRESHOLD, MAX_BOOST), 0);
}

// ----- next_boost (hysteresis) -----

TEST(HlinkRoomCompensationTest, BoostGoesUpAtThreshold) {
  EXPECT_EQ(next_boost(0, 1.0f, BOOST_THRESHOLD, STOP_THRESHOLD, MAX_BOOST), 1);
  EXPECT_EQ(next_boost(-1, -0.1f, BOOST_THRESHOLD, STOP_THRESHOLD, MAX_BOOST), 0);
}

TEST(HlinkRoomCompensationTest, BoostLeavesPlusOneOnlyPastHysteresis) {
  // +1 entered at 1.0, left only below 0.8
  EXPECT_EQ(next_boost(1, 0.85f, BOOST_THRESHOLD, STOP_THRESHOLD, MAX_BOOST), 1);
  EXPECT_EQ(next_boost(1, 0.75f, BOOST_THRESHOLD, STOP_THRESHOLD, MAX_BOOST), 0);
}

TEST(HlinkRoomCompensationTest, BoostStopsOnlyPastHysteresis) {
  // -1 (compressor stop) is entered past -0.4 (stop threshold + hysteresis), left as soon as the error is above -0.2
  EXPECT_EQ(next_boost(0, -0.3f, BOOST_THRESHOLD, STOP_THRESHOLD, MAX_BOOST), 0);
  EXPECT_EQ(next_boost(0, -0.45f, BOOST_THRESHOLD, STOP_THRESHOLD, MAX_BOOST), -1);
  EXPECT_EQ(next_boost(-1, -0.3f, BOOST_THRESHOLD, STOP_THRESHOLD, MAX_BOOST), -1);
}

TEST(HlinkRoomCompensationTest, BoostDoesNotFlapAroundThreshold) {
  int8_t boost = 0;
  const float errors[] = {1.0f, 0.95f, 1.01f, 0.9f, 0.99f, 1.02f};
  for (float error : errors) {
    boost = next_boost(boost, error, BOOST_THRESHOLD, STOP_THRESHOLD, MAX_BOOST);
    EXPECT_EQ(boost, 1);
  }
}

// ----- compensated_target -----

TEST(HlinkRoomCompensationTest, TargetIsSensorPlusBoost) {
  EXPECT_FLOAT_EQ(compensated_target(26.0f, 1.0f, 22.0f, 6.0f), 27.0f);
  EXPECT_FLOAT_EQ(compensated_target(26.0f, 0.0f, 22.0f, 6.0f), 26.0f);
}

TEST(HlinkRoomCompensationTest, TargetIsSensorMinusBoostWhenCooling) {
  EXPECT_FLOAT_EQ(compensated_target(24.0f, -1.0f, 24.0f, 6.0f), 23.0f);
}

TEST(HlinkRoomCompensationTest, TargetFollowsSensorAtGapZero) {
  // History of 13/12/2026: the AC sensor moves 25 -> 26 -> 27 -> 28 while the room is near the target
  const float readings[] = {25.0f, 26.0f, 27.0f, 28.0f};
  for (float sensor : readings) {
    EXPECT_FLOAT_EQ(compensated_target(sensor, 0.0f, 22.0f, 6.0f), sensor);
  }
}

TEST(HlinkRoomCompensationTest, TargetIsCappedAroundDesired) {
  EXPECT_FLOAT_EQ(compensated_target(28.0f, 1.0f, 22.0f, 6.0f), 28.0f);
  EXPECT_FLOAT_EQ(compensated_target(14.0f, -1.0f, 22.0f, 6.0f), 16.0f);
  EXPECT_FLOAT_EQ(compensated_target(26.0f, 1.0f, 22.0f, 3.0f), 25.0f);
}

TEST(HlinkRoomCompensationTest, TargetIsKeptInAcRange) {
  EXPECT_FLOAT_EQ(compensated_target(32.0f, 1.0f, 30.0f, 6.0f), ROOM_COMPENSATION_TARGET_MAX);
  EXPECT_FLOAT_EQ(compensated_target(15.0f, -1.0f, 17.0f, 6.0f), ROOM_COMPENSATION_TARGET_MIN);
}

TEST(HlinkRoomCompensationTest, FractionalDesiredKeepsWholeTargetInsideBounds) {
  // desired 21.5 +- 6: bounds 27.5 / 15.5 rounded inwards to 27 / 16
  EXPECT_FLOAT_EQ(compensated_target(28.0f, 1.0f, 21.5f, 6.0f), 27.0f);
  EXPECT_FLOAT_EQ(compensated_target(25.0f, 0.0f, 21.5f, 6.0f), 25.0f);
  EXPECT_FLOAT_EQ(compensated_target(18.0f, -1.0f, 23.5f, 6.0f), 18.0f);
  EXPECT_FLOAT_EQ(compensated_target(17.0f, -1.0f, 23.5f, 6.0f), 18.0f);
}

// ----- hlink_target -----

TEST(HlinkRoomCompensationTest, HlinkTargetRoundsToNearestDegree) {
  EXPECT_FLOAT_EQ(hlink_target(21.4f), 21.0f);
  EXPECT_FLOAT_EQ(hlink_target(21.5f), 22.0f);
  EXPECT_FLOAT_EQ(hlink_target(21.6f), 22.0f);
  EXPECT_FLOAT_EQ(hlink_target(22.0f), 22.0f);
}

// ----- ReadingConfirmer -----

TEST(HlinkRoomCompensationTest, ConfirmerNeedsTwoConsecutiveReadings) {
  ReadingConfirmer confirmer;
  EXPECT_FALSE(confirmer.update(27.0f, ROOM_COMPENSATION_CONFIRM_READINGS));
  EXPECT_TRUE(confirmer.update(27.0f, ROOM_COMPENSATION_CONFIRM_READINGS));
  EXPECT_TRUE(confirmer.update(27.0f, ROOM_COMPENSATION_CONFIRM_READINGS));
}

TEST(HlinkRoomCompensationTest, ConfirmerDiscardsSingleBadReading) {
  // A single different reading between two good ones is never confirmed
  ReadingConfirmer confirmer;
  const float targets[] = {27.0f, 28.0f, 27.0f, 28.0f, 27.0f};
  for (float target : targets) {
    EXPECT_FALSE(confirmer.update(target, ROOM_COMPENSATION_CONFIRM_READINGS));
  }
}

TEST(HlinkRoomCompensationTest, ConfirmerResetRestartsConfirmation) {
  ReadingConfirmer confirmer;
  EXPECT_FALSE(confirmer.update(27.0f, ROOM_COMPENSATION_CONFIRM_READINGS));
  confirmer.reset();
  EXPECT_FALSE(confirmer.update(27.0f, ROOM_COMPENSATION_CONFIRM_READINGS));
  EXPECT_TRUE(confirmer.update(27.0f, ROOM_COMPENSATION_CONFIRM_READINGS));
}

TEST(HlinkRoomCompensationTest, ConfirmationIsFasterThanCompressorReaction) {
  // Two readings at the ~0.3 s alternating poll plus the 5 s write spacing stay well under the ~10 s in which the
  // compressor starts reacting to a gap change (measured on the history of 13/12/2026)
  EXPECT_LE(ROOM_COMPENSATION_CONFIRM_READINGS, 2);
  EXPECT_LE(ROOM_COMPENSATION_MIN_WRITE_INTERVAL_MS, 5000u);
}

// ----- stop gap (Revision 5) -----

using room_compensation::gap_for_level;

TEST(HlinkRoomCompensationTest, StopLevelUsesStopGap) {
  EXPECT_EQ(gap_for_level(-1, 1), -1);
  EXPECT_EQ(gap_for_level(-1, 2), -2);
  EXPECT_EQ(gap_for_level(-1, 3), -3);
}

TEST(HlinkRoomCompensationTest, OtherLevelsIgnoreStopGap) {
  EXPECT_EQ(gap_for_level(0, 2), 0);
  EXPECT_EQ(gap_for_level(1, 2), 1);
  EXPECT_EQ(gap_for_level(2, 3), 2);
}

TEST(HlinkRoomCompensationTest, StopGapTwoSendsSensorMinusTwo) {
  // Night of 13-14/12/2026: AC sensor 26, room past the target. Gap 1 sent 25 (real gap 0.5-1.4 C, not always past
  // the indoor unit switch off point), gap 2 sends 24 (real gap at least 1.5 C).
  EXPECT_FLOAT_EQ(compensated_target(26.0f, gap_for_level(-1, 1), 21.0f, 6.0f), 25.0f);
  EXPECT_FLOAT_EQ(compensated_target(26.0f, gap_for_level(-1, 2), 21.0f, 6.0f), 24.0f);
  // Cooling: the gap is signed the other way
  EXPECT_FLOAT_EQ(compensated_target(24.0f, -gap_for_level(-1, 2), 24.0f, 6.0f), 26.0f);
}

TEST(HlinkRoomCompensationTest, StopGapStaysInsideBounds) {
  // desired - max_offset bound still applies
  EXPECT_FLOAT_EQ(compensated_target(18.0f, gap_for_level(-1, 3), 20.0f, 4.0f), 16.0f);
  EXPECT_FLOAT_EQ(compensated_target(20.0f, gap_for_level(-1, 3), 21.0f, 2.0f), 19.0f);
}

// ----- power off -----

using room_compensation::should_power_off;
using room_compensation::should_power_on;

constexpr uint32_t DELAY_MS = 600000;
constexpr uint32_t MIN_OFF_MS = 300000;

TEST(HlinkRoomCompensationTest, PowerOffNeedsStopLevelHeldForTheDelay) {
  EXPECT_FALSE(should_power_off(-1, -0.7f, 0.5f, DELAY_MS - 1, DELAY_MS));
  EXPECT_TRUE(should_power_off(-1, -0.7f, 0.5f, DELAY_MS, DELAY_MS));
}

TEST(HlinkRoomCompensationTest, PowerOffNeedsRoomPastThreshold) {
  EXPECT_FALSE(should_power_off(-1, -0.4f, 0.5f, DELAY_MS, DELAY_MS));
  EXPECT_TRUE(should_power_off(-1, -0.5f, 0.5f, DELAY_MS, DELAY_MS));
}

TEST(HlinkRoomCompensationTest, NoPowerOffOutsideStopLevel) {
  EXPECT_FALSE(should_power_off(0, -0.7f, 0.5f, DELAY_MS, DELAY_MS));
  EXPECT_FALSE(should_power_off(1, -0.7f, 0.5f, DELAY_MS, DELAY_MS));
}

TEST(HlinkRoomCompensationTest, NoPowerOffWithoutRoomReading) {
  EXPECT_FALSE(should_power_off(-1, NAN, 0.5f, DELAY_MS, DELAY_MS));
}

TEST(HlinkRoomCompensationTest, PowerOnWhenRoomBackAtTarget) {
  EXPECT_FALSE(should_power_on(-0.1f, 0.0f, MIN_OFF_MS, MIN_OFF_MS));
  EXPECT_TRUE(should_power_on(0.0f, 0.0f, MIN_OFF_MS, MIN_OFF_MS));
  EXPECT_TRUE(should_power_on(0.3f, 0.0f, MIN_OFF_MS, MIN_OFF_MS));
  // power_on_threshold lets the AC back on while the room is still a little past the target
  EXPECT_TRUE(should_power_on(-0.2f, 0.2f, MIN_OFF_MS, MIN_OFF_MS));
}

TEST(HlinkRoomCompensationTest, PowerOnWaitsForMinimumOffTime) {
  EXPECT_FALSE(should_power_on(0.5f, 0.0f, MIN_OFF_MS - 1, MIN_OFF_MS));
  EXPECT_TRUE(should_power_on(0.5f, 0.0f, MIN_OFF_MS, MIN_OFF_MS));
}

TEST(HlinkRoomCompensationTest, PowerOnRightAwayWithoutRoomReading) {
  EXPECT_TRUE(should_power_on(NAN, 0.0f, 0, MIN_OFF_MS));
}

// ----- Boost threshold set from Home Assistant -----

using room_compensation::clamp_boost_threshold;

TEST(HlinkRoomCompensationTest, BoostThresholdKeptWithinRange) {
  EXPECT_FLOAT_EQ(clamp_boost_threshold(0.5f), 0.5f);
  EXPECT_FLOAT_EQ(clamp_boost_threshold(0.0f), ROOM_COMPENSATION_MIN_BOOST_THRESHOLD);
  EXPECT_FLOAT_EQ(clamp_boost_threshold(-1.0f), ROOM_COMPENSATION_MIN_BOOST_THRESHOLD);
  EXPECT_FLOAT_EQ(clamp_boost_threshold(5.0f), ROOM_COMPENSATION_MAX_BOOST_THRESHOLD);
  EXPECT_TRUE(std::isnan(clamp_boost_threshold(NAN)));
}

TEST(HlinkRoomCompensationTest, BoostThresholdInTenthsOfADegree) {
  EXPECT_FLOAT_EQ(clamp_boost_threshold(0.54f), 0.5f);
  EXPECT_FLOAT_EQ(clamp_boost_threshold(0.56f), 0.6f);
}

TEST(HlinkRoomCompensationTest, LowerBoostThresholdBoostsEarlier) {
  // Room 0.6 short of the target: level 0 with the default 1.0, boost +1 with 0.5
  EXPECT_EQ(level_for_error(0.6f, 1.0f, STOP_THRESHOLD, MAX_BOOST), 0);
  EXPECT_EQ(level_for_error(0.6f, clamp_boost_threshold(0.5f), STOP_THRESHOLD, MAX_BOOST), 1);
}

// ----- Room temperature missing (reboot before Home Assistant is connected, Home Assistant restart) -----

using room_compensation::room_missing_too_long;

TEST(HlinkRoomCompensationTest, RoomMissingHoldsWithinGraceTime) {
  // A reboot gets the room temperature a few seconds after the first AC reading: nothing is written meanwhile
  EXPECT_FALSE(room_missing_too_long(0, ROOM_COMPENSATION_ROOM_MISSING_GRACE_MS));
  EXPECT_FALSE(room_missing_too_long(5000, ROOM_COMPENSATION_ROOM_MISSING_GRACE_MS));
  EXPECT_FALSE(
      room_missing_too_long(ROOM_COMPENSATION_ROOM_MISSING_GRACE_MS - 1, ROOM_COMPENSATION_ROOM_MISSING_GRACE_MS));
}

TEST(HlinkRoomCompensationTest, RoomMissingFallsBackAfterGraceTime) {
  EXPECT_TRUE(room_missing_too_long(ROOM_COMPENSATION_ROOM_MISSING_GRACE_MS, ROOM_COMPENSATION_ROOM_MISSING_GRACE_MS));
  EXPECT_TRUE(room_missing_too_long(3600000, ROOM_COMPENSATION_ROOM_MISSING_GRACE_MS));
}

TEST(HlinkRoomCompensationTest, RoomMissingGraceCoversHomeAssistantRestart) {
  // Home Assistant restarts in one to two minutes: well within the grace time
  EXPECT_GE(ROOM_COMPENSATION_ROOM_MISSING_GRACE_MS, 180000u);
}

// ----- IR remote recognition while the AC is kept off -----

using room_compensation::AcSettingsSnapshot;
using room_compensation::snapshot_changed;
using room_compensation::snapshot_fill_missing;

TEST(HlinkRoomCompensationTest, SameSettingsAreNotTheRemote) {
  const AcSettingsSnapshot before{HLINK_MODE_HEAT, HLINK_FAN_AUTO, 30, HLINK_SWING_OFF};
  EXPECT_FALSE(snapshot_changed(before, before));
}

TEST(HlinkRoomCompensationTest, RemoteReplacesPlaceholderTarget) {
  // The remote "off" key sends its own target (22) over the placeholder (30)
  const AcSettingsSnapshot before{HLINK_MODE_HEAT, HLINK_FAN_AUTO, 30, HLINK_SWING_OFF};
  const AcSettingsSnapshot now{HLINK_MODE_HEAT, HLINK_FAN_AUTO, 22, HLINK_SWING_OFF};
  EXPECT_TRUE(snapshot_changed(before, now));
}

TEST(HlinkRoomCompensationTest, AnyChangedFieldIsTheRemote) {
  const AcSettingsSnapshot before{HLINK_MODE_HEAT, HLINK_FAN_AUTO, 30, HLINK_SWING_OFF};
  AcSettingsSnapshot mode = before;
  mode.mode = HLINK_MODE_COOL;
  AcSettingsSnapshot fan = before;
  fan.fan = HLINK_FAN_LOW;
  AcSettingsSnapshot swing = before;
  swing.swing = HLINK_SWING_VERTICAL;
  EXPECT_TRUE(snapshot_changed(before, mode));
  EXPECT_TRUE(snapshot_changed(before, fan));
  EXPECT_TRUE(snapshot_changed(before, swing));
}

TEST(HlinkRoomCompensationTest, MissingValuesAreNotAChange) {
  // Fan and swing are not read at boot; a failed read leaves a value missing
  const AcSettingsSnapshot before{HLINK_MODE_HEAT, {}, 30, {}};
  const AcSettingsSnapshot now{HLINK_MODE_HEAT, HLINK_FAN_LOW, 30, HLINK_SWING_BOTH};
  EXPECT_FALSE(snapshot_changed(before, now));
  EXPECT_FALSE(snapshot_changed(now, AcSettingsSnapshot{}));
}

TEST(HlinkRoomCompensationTest, SnapshotIsCompletedWithLaterReadings) {
  AcSettingsSnapshot before{HLINK_MODE_HEAT, {}, 30, {}};
  snapshot_fill_missing(before, AcSettingsSnapshot{HLINK_MODE_HEAT, HLINK_FAN_LOW, 30, HLINK_SWING_OFF});
  EXPECT_FALSE(snapshot_changed(before, AcSettingsSnapshot{HLINK_MODE_HEAT, HLINK_FAN_LOW, 30, HLINK_SWING_OFF}));
  EXPECT_TRUE(snapshot_changed(before, AcSettingsSnapshot{HLINK_MODE_HEAT, HLINK_FAN_AUTO, 30, HLINK_SWING_OFF}));
  // Values already known are not overwritten
  snapshot_fill_missing(before, AcSettingsSnapshot{HLINK_MODE_COOL, HLINK_FAN_HIGH, 22, HLINK_SWING_BOTH});
  EXPECT_EQ(before.mode.value(), HLINK_MODE_HEAT);
  EXPECT_EQ(before.target.value(), 30);
}

TEST(HlinkRoomCompensationTest, PlaceholdersAreNeverValidRemoteNightTargets) {
  EXPECT_FLOAT_EQ(ROOM_COMPENSATION_PLACEHOLDER_HEAT, 30.0f);
  EXPECT_FLOAT_EQ(ROOM_COMPENSATION_PLACEHOLDER_COOL, 18.0f);
  EXPECT_GE(ROOM_COMPENSATION_PLACEHOLDER_COOL, ROOM_COMPENSATION_TARGET_MIN);
  EXPECT_LE(ROOM_COMPENSATION_PLACEHOLDER_HEAT, ROOM_COMPENSATION_TARGET_MAX);
}

// ----- register probe request parsing -----

TEST(HlinkProbeTest, ParsesAddressList) {
  probe::ProbeRequest request;
  std::string error;
  ASSERT_TRUE(probe::parse_request("0007,0008;0202 0203", request, error));
  EXPECT_EQ(request.addresses, (std::vector<uint16_t>{0x0007, 0x0008, 0x0202, 0x0203}));
  EXPECT_EQ(request.repeat_s, 0U);
}

TEST(HlinkProbeTest, ParsesRepeatPeriod) {
  probe::ProbeRequest request;
  std::string error;
  ASSERT_TRUE(probe::parse_request("0007,0008@10", request, error));
  EXPECT_EQ(request.addresses.size(), 2U);
  EXPECT_EQ(request.repeat_s, 10U);
}

TEST(HlinkProbeTest, AcceptsLowerCaseHex) {
  probe::ProbeRequest request;
  std::string error;
  ASSERT_TRUE(probe::parse_request("0a0f", request, error));
  EXPECT_EQ(request.addresses, (std::vector<uint16_t>{0x0A0F}));
}

TEST(HlinkProbeTest, StopAndEmptyGiveNoAddresses) {
  probe::ProbeRequest request;
  std::string error;
  ASSERT_TRUE(probe::parse_request("stop", request, error));
  EXPECT_TRUE(request.addresses.empty());
  ASSERT_TRUE(probe::parse_request("", request, error));
  EXPECT_TRUE(request.addresses.empty());
}

TEST(HlinkProbeTest, RejectsMalformedRequests) {
  probe::ProbeRequest request;
  std::string error;
  EXPECT_FALSE(probe::parse_request("007", request, error));
  EXPECT_FALSE(probe::parse_request("00G7", request, error));
  EXPECT_FALSE(probe::parse_request("0007@", request, error));
  EXPECT_FALSE(probe::parse_request("0007@x", request, error));
  EXPECT_FALSE(probe::parse_request("0007@4", request, error));
  EXPECT_FALSE(error.empty());
}

TEST(HlinkProbeTest, NoWayToWriteAValue) {
  // "ST" style requests ("0007,01" would be a 2-digit token) are rejected
  probe::ProbeRequest request;
  std::string error;
  EXPECT_FALSE(probe::parse_request("0007,01", request, error));
  EXPECT_FALSE(probe::parse_request("ST 0007", request, error));
}

TEST(HlinkProbeTest, RejectsMoreThanSixteenAddresses) {
  probe::ProbeRequest request;
  std::string error;
  std::string list;
  for (int i = 0; i < 17; i++) {
    list += (i ? "," : "") + to_hex_u16(static_cast<uint16_t>(i));
  }
  EXPECT_FALSE(probe::parse_request(list, request, error));
}

// ----- Revision 7: compensation state text, H-Link watchdog -----

using room_compensation::compensation_state_text;
using room_compensation::CompensationStateInputs;

static CompensationStateInputs heating_inputs(int8_t level) {
  CompensationStateInputs in;
  in.has_status = true;
  in.power_on = true;
  in.mode = climate::ClimateMode::CLIMATE_MODE_HEAT;
  in.eligible = true;
  in.level = level;
  return in;
}

TEST(HlinkRoomCompensationTest, StateTextFollowsTheLevel) {
  EXPECT_EQ(compensation_state_text(heating_inputs(0)), "normal");
  EXPECT_EQ(compensation_state_text(heating_inputs(-1)), "stop");
  EXPECT_EQ(compensation_state_text(heating_inputs(1)), "boost +1");
  EXPECT_EQ(compensation_state_text(heating_inputs(2)), "boost +2");
}

TEST(HlinkRoomCompensationTest, StateTextWhenInactive) {
  CompensationStateInputs in = heating_inputs(0);
  in.mode = climate::ClimateMode::CLIMATE_MODE_HEAT_COOL;
  in.eligible = false;
  EXPECT_EQ(compensation_state_text(in), "inactive (mode AUTO)");
  in.mode = climate::ClimateMode::CLIMATE_MODE_HEAT;  // HEAT with the away target
  EXPECT_EQ(compensation_state_text(in), "inactive (away)");
  in.power_on = false;
  EXPECT_EQ(compensation_state_text(in), "inactive (AC off)");
  in.has_status = false;
  EXPECT_EQ(compensation_state_text(in), "starting");
}

TEST(HlinkRoomCompensationTest, StateTextWithoutRoomTemperature) {
  CompensationStateInputs in = heating_inputs(0);
  in.room_missing = true;
  EXPECT_EQ(compensation_state_text(in), "waiting for room temperature");
  in.room_missing_too_long = true;
  EXPECT_EQ(compensation_state_text(in), "no room temperature (desired target sent)");
}

TEST(HlinkRoomCompensationTest, StateTextPausedAndLinkLostWin) {
  CompensationStateInputs in = heating_inputs(-1);
  in.power_on = false;
  in.paused = true;
  EXPECT_EQ(compensation_state_text(in), "paused (AC off)");
  in.link_lost = true;
  EXPECT_EQ(compensation_state_text(in), "H-Link lost");
}

TEST(HlinkRoomCompensationTest, LinkLostOnlyAfterTheTimeout) {
  EXPECT_FALSE(hlink_link_lost(1000 + 119999, 1000, 120000));
  EXPECT_TRUE(hlink_link_lost(1000 + 120000, 1000, 120000));
  // millis() wraps after ~49 days
  EXPECT_FALSE(hlink_link_lost(1000, 0xFFFFFF00U, 120000));
}

}  // namespace esphome::hlink_ac::testing
