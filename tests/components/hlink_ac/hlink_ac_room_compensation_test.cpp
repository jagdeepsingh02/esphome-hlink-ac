#include "common.h"

namespace esphome::hlink_ac::testing {

using room_compensation::compensated_target;
using room_compensation::Debouncer;
using room_compensation::level_for_error;
using room_compensation::next_boost;
using room_compensation::step_towards;

constexpr float DEADBAND = 0.3f;
constexpr int8_t MAX_BOOST = 2;

// ----- level_for_error -----

TEST(HlinkRoomCompensationTest, LevelInsideDeadbandIsHold) {
  EXPECT_EQ(level_for_error(0.0f, DEADBAND, MAX_BOOST), 0);
  EXPECT_EQ(level_for_error(0.29f, DEADBAND, MAX_BOOST), 0);
  EXPECT_EQ(level_for_error(-0.29f, DEADBAND, MAX_BOOST), 0);
}

TEST(HlinkRoomCompensationTest, LevelOneFromDeadband) {
  EXPECT_EQ(level_for_error(0.3f, DEADBAND, MAX_BOOST), 1);
  EXPECT_EQ(level_for_error(0.9f, DEADBAND, MAX_BOOST), 1);
}

TEST(HlinkRoomCompensationTest, LevelTwoFromOneDegree) { EXPECT_EQ(level_for_error(1.0f, DEADBAND, MAX_BOOST), 2); }

TEST(HlinkRoomCompensationTest, LevelIsLimitedToMaxBoost) {
  EXPECT_EQ(level_for_error(5.0f, DEADBAND, MAX_BOOST), 2);
  EXPECT_EQ(level_for_error(5.0f, DEADBAND, 3), 3);
}

TEST(HlinkRoomCompensationTest, LevelMinusOneBeyondTarget) { EXPECT_EQ(level_for_error(-0.3f, DEADBAND, MAX_BOOST), -1); }

TEST(HlinkRoomCompensationTest, LevelNanErrorIsHold) { EXPECT_EQ(level_for_error(NAN, DEADBAND, MAX_BOOST), 0); }

// ----- next_boost (hysteresis) -----

TEST(HlinkRoomCompensationTest, BoostGoesUpAtThreshold) {
  EXPECT_EQ(next_boost(0, 0.3f, DEADBAND, MAX_BOOST), 1);
  EXPECT_EQ(next_boost(1, 1.0f, DEADBAND, MAX_BOOST), 2);
}

TEST(HlinkRoomCompensationTest, BoostStaysInsideHysteresisBand) {
  // +2 entered at 1.0, left only below 0.8
  EXPECT_EQ(next_boost(2, 0.85f, DEADBAND, MAX_BOOST), 2);
  EXPECT_EQ(next_boost(2, 0.75f, DEADBAND, MAX_BOOST), 1);
}

TEST(HlinkRoomCompensationTest, BoostLeavesHoldOnlyPastHysteresisWhenBeyondTarget) {
  // -1 is entered past -0.5 (deadband + hysteresis) and left as soon as the error is above -0.3
  EXPECT_EQ(next_boost(0, -0.4f, DEADBAND, MAX_BOOST), 0);
  EXPECT_EQ(next_boost(0, -0.55f, DEADBAND, MAX_BOOST), -1);
  EXPECT_EQ(next_boost(-1, -0.4f, DEADBAND, MAX_BOOST), -1);
  EXPECT_EQ(next_boost(-1, -0.2f, DEADBAND, MAX_BOOST), 0);
}

TEST(HlinkRoomCompensationTest, BoostDoesNotFlapAroundThreshold) {
  int8_t boost = 0;
  const float errors[] = {0.3f, 0.25f, 0.31f, 0.2f, 0.29f, 0.32f};
  for (float error : errors) {
    boost = next_boost(boost, error, DEADBAND, MAX_BOOST);
    EXPECT_EQ(boost, 1);
  }
}

// ----- compensated_target -----

TEST(HlinkRoomCompensationTest, TargetIsSensorPlusBoost) { EXPECT_FLOAT_EQ(compensated_target(26.0f, 2.0f, 22.0f, 6.0f), 28.0f); }

TEST(HlinkRoomCompensationTest, TargetIsSensorMinusBoostWhenCooling) {
  EXPECT_FLOAT_EQ(compensated_target(24.0f, -2.0f, 24.0f, 6.0f), 22.0f);
}

TEST(HlinkRoomCompensationTest, TargetIsCappedAroundDesired) {
  EXPECT_FLOAT_EQ(compensated_target(27.0f, 2.0f, 22.0f, 6.0f), 28.0f);
  EXPECT_FLOAT_EQ(compensated_target(14.0f, -1.0f, 22.0f, 6.0f), 16.0f);
  EXPECT_FLOAT_EQ(compensated_target(26.0f, 2.0f, 22.0f, 3.0f), 25.0f);
}

TEST(HlinkRoomCompensationTest, TargetIsKeptInAcRange) {
  EXPECT_FLOAT_EQ(compensated_target(31.0f, 2.0f, 30.0f, 6.0f), ROOM_COMPENSATION_TARGET_MAX);
  EXPECT_FLOAT_EQ(compensated_target(15.0f, -1.0f, 17.0f, 6.0f), ROOM_COMPENSATION_TARGET_MIN);
}

// ----- step_towards -----

TEST(HlinkRoomCompensationTest, StepIsLimitedToOneDegree) {
  EXPECT_FLOAT_EQ(step_towards(22.0f, 28.0f, 1.0f), 23.0f);
  EXPECT_FLOAT_EQ(step_towards(28.0f, 25.0f, 1.0f), 27.0f);
  EXPECT_FLOAT_EQ(step_towards(22.0f, 23.0f, 1.0f), 23.0f);
}

// ----- Debouncer -----

TEST(HlinkRoomCompensationTest, DebouncerConfirmsStableValue) {
  Debouncer debouncer;
  EXPECT_FALSE(debouncer.update(27.0f, 0, 60000));
  EXPECT_FALSE(debouncer.update(27.0f, 30000, 60000));
  EXPECT_TRUE(debouncer.update(27.0f, 60000, 60000));
}

TEST(HlinkRoomCompensationTest, DebouncerIgnoresFlickeringSensor) {
  // AC sensor flickers 25/26/25 every 30 s: the target 27/28/27 is never confirmed, no command is sent
  Debouncer debouncer;
  const float targets[] = {27.0f, 28.0f, 27.0f, 28.0f, 27.0f, 28.0f};
  uint32_t now = 0;
  for (float target : targets) {
    EXPECT_FALSE(debouncer.update(target, now, 60000));
    now += 30000;
  }
}

TEST(HlinkRoomCompensationTest, DebouncerResetRestartsConfirmation) {
  Debouncer debouncer;
  EXPECT_FALSE(debouncer.update(27.0f, 0, 60000));
  debouncer.reset();
  EXPECT_FALSE(debouncer.update(27.0f, 60000, 60000));
  EXPECT_TRUE(debouncer.update(27.0f, 120000, 60000));
}

}  // namespace esphome::hlink_ac::testing
