#include "common.h"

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

}  // namespace esphome::hlink_ac::testing
