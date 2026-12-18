#include <gtest/gtest.h>

#include "activities/reader/AdaptiveAaPolicy.h"

using namespace reader_aa;

TEST(AdaptiveAaPolicy, ProgressSaveDeferralAndFlushRules) {
  // Single normal turn with no pending turns saves immediately.
  EXPECT_FALSE(shouldDeferProgressSave(false, false, 0, false, false));
  // Queued turns or rapid-flip states defer SD write.
  EXPECT_TRUE(shouldDeferProgressSave(true, false, 0, false, false));
  EXPECT_TRUE(shouldDeferProgressSave(false, true, 0, false, false));
  EXPECT_TRUE(shouldDeferProgressSave(false, false, 1, false, false));
  // Chapter boundaries and end-of-book always flush immediately.
  EXPECT_FALSE(shouldDeferProgressSave(true, true, 2, true, false));
  EXPECT_FALSE(shouldDeferProgressSave(true, true, 2, false, true));

  // Flush only once idle, not busy, no pending AA, no queued turns, after dwell.
  EXPECT_FALSE(isProgressSaveDue(false, 5000, 1000, false, false, 0));
  EXPECT_FALSE(isProgressSaveDue(true, 1000 + kProgressSaveDwellMs - 1, 1000, false, false, 0));
  EXPECT_FALSE(isProgressSaveDue(true, 1000 + kProgressSaveDwellMs, 1000, /*aaPending=*/true, false, 0));
  EXPECT_FALSE(isProgressSaveDue(true, 1000 + kProgressSaveDwellMs, 1000, false, /*renderBusy=*/true, 0));
  EXPECT_FALSE(isProgressSaveDue(true, 1000 + kProgressSaveDwellMs, 1000, false, false, /*pendingTurns=*/-1));
  EXPECT_TRUE(isProgressSaveDue(true, 1000 + kProgressSaveDwellMs, 1000, false, false, 0));
}
