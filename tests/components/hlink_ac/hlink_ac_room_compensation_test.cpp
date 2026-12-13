#include "common.h"

namespace esphome::hlink_ac::testing {

using room_compensation::compensated_target;
using room_compensation::smooth_offset;

// ----- smooth_offset -----

TEST(HlinkRoomCompensationTest, SmoothOffsetFirstSampleIsTakenAsIs) { EXPECT_FLOAT_EQ(smooth_offset(NAN, 4.0f, 0.3f), 4.0f); }

TEST(HlinkRoomCompensationTest, SmoothOffsetMovesTowardsSample) {
  // 2 + 0.3 * (4 - 2) = 2.6
  EXPECT_FLOAT_EQ(smooth_offset(2.0f, 4.0f, 0.3f), 2.6f);
}

TEST(HlinkRoomCompensationTest, SmoothOffsetFullWeightReplacesPrevious) {
  EXPECT_FLOAT_EQ(smooth_offset(2.0f, 5.0f, 1.0f), 5.0f);
}

TEST(HlinkRoomCompensationTest, SmoothOffsetIgnoresNanSample) { EXPECT_FLOAT_EQ(smooth_offset(3.0f, NAN, 0.3f), 3.0f); }

TEST(HlinkRoomCompensationTest, SmoothOffsetConvergesToConstantSample) {
  float offset = 0.0f;
  for (int i = 0; i < 50; i++) {
    offset = smooth_offset(offset, 4.0f, 0.3f);
  }
  EXPECT_NEAR(offset, 4.0f, 0.001f);
}

// ----- compensated_target -----

TEST(HlinkRoomCompensationTest, TargetAddsOffset) {
  // Desired 21, indoor unit sensor reads 4 degrees more than the room -> send 25
  EXPECT_FLOAT_EQ(compensated_target(21.0f, 4.0f, 6.0f), 25.0f);
}

TEST(HlinkRoomCompensationTest, TargetSupportsNegativeOffset) { EXPECT_FLOAT_EQ(compensated_target(24.0f, -2.0f, 6.0f), 22.0f); }

TEST(HlinkRoomCompensationTest, TargetIsRoundedToWholeDegree) {
  EXPECT_FLOAT_EQ(compensated_target(21.0f, 2.4f, 6.0f), 23.0f);
  EXPECT_FLOAT_EQ(compensated_target(21.0f, 2.6f, 6.0f), 24.0f);
}

TEST(HlinkRoomCompensationTest, TargetOffsetIsLimitedToMaxOffset) {
  EXPECT_FLOAT_EQ(compensated_target(21.0f, 9.0f, 6.0f), 27.0f);
  EXPECT_FLOAT_EQ(compensated_target(24.0f, -9.0f, 6.0f), 18.0f);
}

TEST(HlinkRoomCompensationTest, TargetIsKeptInAcRange) {
  EXPECT_FLOAT_EQ(compensated_target(30.0f, 5.0f, 6.0f), ROOM_COMPENSATION_TARGET_MAX);
  EXPECT_FLOAT_EQ(compensated_target(17.0f, -4.0f, 6.0f), ROOM_COMPENSATION_TARGET_MIN);
}

TEST(HlinkRoomCompensationTest, TargetWithoutOffsetIsDesired) {
  // No room reading yet (NAN offset): the desired target is sent unchanged
  EXPECT_FLOAT_EQ(compensated_target(21.0f, NAN, 6.0f), 21.0f);
}

TEST(HlinkRoomCompensationTest, TargetWithZeroMaxOffsetIsDesired) { EXPECT_FLOAT_EQ(compensated_target(21.0f, 4.0f, 0.0f), 21.0f); }

}  // namespace esphome::hlink_ac::testing
