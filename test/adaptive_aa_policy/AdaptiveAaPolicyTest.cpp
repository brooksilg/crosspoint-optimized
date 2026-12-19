#include <gtest/gtest.h>

#include "activities/reader/AdaptiveAaPolicy.h"

using namespace reader_aa;


TEST(AdaptiveAaPolicy, FirstTurnIsNotBurstSecondQuickTurnIsBurst) {
  DeferredAaState state;
  EXPECT_FALSE(state.recordManualTurn(1000));
  EXPECT_TRUE(state.recordManualTurn(1500));
  EXPECT_TRUE(state.recordManualTurn(2000));
  EXPECT_FALSE(state.recordManualTurn(2000 + kBurstTurnWindowMs));
}

TEST(AdaptiveAaPolicy, BurstScheduleWaitsFullDwellBeforeTriggering) {
  DeferredAaState state;
  state.schedule(2, 10, 5000, /*burstMode=*/true, /*hasQueuedTurns=*/false, /*precond=*/true);
  EXPECT_TRUE(state.pending);
  EXPECT_TRUE(state.needsPrecondition);

  EXPECT_FALSE(state.isDue(5000 + kBurstAaDwellMs - 1, 2, 10, false, false, 0));
  EXPECT_TRUE(state.isDue(5000 + kBurstAaDwellMs, 2, 10, false, false, 0));
}

TEST(AdaptiveAaPolicy, DeferredAaBlockedWhileBusyOrInputActiveOrPageMoved) {
  DeferredAaState state;
  state.schedule(2, 10, 5000, /*burstMode=*/true, false, false);
  const unsigned long dueMs = 5000 + kBurstAaDwellMs + 50;

  EXPECT_FALSE(state.isDue(dueMs, 2, 10, /*renderBusy=*/true, false, 0));
  EXPECT_FALSE(state.isDue(dueMs, 2, 10, false, /*inputActive=*/true, 0));
  EXPECT_FALSE(state.isDue(dueMs, 2, 10, false, false, /*pendingTurns=*/1));
  EXPECT_FALSE(state.isDue(dueMs, 2, 11, false, false, 0));
  EXPECT_FALSE(state.isDue(dueMs, 3, 10, false, false, 0));
  EXPECT_TRUE(state.isDue(dueMs, 2, 10, false, false, 0));
}

TEST(AdaptiveAaPolicy, NonBurstWithoutQueuedTurnsIsImmediatelyDue) {
  DeferredAaState state;
  state.schedule(0, 1, 1000, /*burstMode=*/false, /*hasQueuedTurns=*/false, false);
  EXPECT_TRUE(state.isDue(1000, 0, 1, false, false, 0));
}

TEST(AdaptiveAaPolicy, HandlesMillisWraparoundCleanly) {
  DeferredAaState state;
  const unsigned long nearMax = ~0UL - 100UL;
  state.schedule(1, 5, nearMax, /*burstMode=*/true, false, false);
  EXPECT_FALSE(state.isDue(nearMax + 200UL, 1, 5, false, false, 0));
  EXPECT_TRUE(state.isDue(nearMax + kBurstAaDwellMs, 1, 5, false, false, 0));
}

TEST(AdaptiveAaPolicy, DynamicX3BurstLutAndPeriodicCleanDeferral) {
  EXPECT_TRUE(shouldUsePreBwMidForBurst(/*isX3=*/true, /*needsAnyGrayscale=*/true));
  EXPECT_FALSE(shouldUsePreBwMidForBurst(/*isX3=*/true, /*needsAnyGrayscale=*/false));
  EXPECT_FALSE(shouldUsePreBwMidForBurst(/*isX3=*/false, /*needsAnyGrayscale=*/true));

  EXPECT_TRUE(shouldDeferPeriodicFullRefresh(true, 1));
  EXPECT_TRUE(shouldDeferPeriodicFullRefresh(true, 0));
  EXPECT_FALSE(shouldDeferPeriodicFullRefresh(true, 2));
  EXPECT_FALSE(shouldDeferPeriodicFullRefresh(false, 1));

  DeferredAaState state;
  state.schedule(1, 15, 2000, /*burstMode=*/true, false, /*precond=*/false, /*fullClean=*/true);
  EXPECT_TRUE(state.needsFullClean);
  EXPECT_FALSE(state.needsPrecondition);
  state.clear();
  EXPECT_FALSE(state.needsFullClean);
}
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

TEST(AdaptiveAaPolicy, SmartFadingFixIdlePowerOffTiming) {
  EXPECT_EQ(kSmartFadingFixIdleMs, 1500UL);
  EXPECT_FALSE(isSmartPowerOffDue(false, 5000, 1000, false, false));
  EXPECT_FALSE(isSmartPowerOffDue(true, 1000 + kSmartFadingFixIdleMs - 1, 1000, false, false));
  EXPECT_FALSE(isSmartPowerOffDue(true, 1000 + kSmartFadingFixIdleMs, 1000, /*renderBusy=*/true, false));
  EXPECT_FALSE(isSmartPowerOffDue(true, 1000 + kSmartFadingFixIdleMs, 1000, false, /*deferredWorkPending=*/true));
  EXPECT_TRUE(isSmartPowerOffDue(true, 1000 + kSmartFadingFixIdleMs, 1000, false, false));
}

TEST(AdaptiveAaPolicy, AdaptiveBurstWindowFollowsMeasuredAaTurn) {
  // Clamped to [kMinBurstTurnWindowMs, kBurstTurnWindowMs], margin added.
  EXPECT_EQ(adaptiveBurstWindowMs(860), 960u);    // X4: a 1 s reading gap is not a burst
  EXPECT_EQ(adaptiveBurstWindowMs(1100), 1200u);  // X3
  EXPECT_EQ(adaptiveBurstWindowMs(200), kMinBurstTurnWindowMs);
  EXPECT_EQ(adaptiveBurstWindowMs(5000), kBurstTurnWindowMs);

  DeferredAaState state;
  EXPECT_EQ(state.burstWindowMs, kBurstTurnWindowMs);  // conservative until measured
  state.noteFullAaTurn(860);
  EXPECT_FALSE(state.recordManualTurn(10000));
  EXPECT_FALSE(state.recordManualTurn(11000));  // 1000 ms gap > 960 ms window
  EXPECT_TRUE(state.recordManualTurn(11500));   // 500 ms gap is a burst
}

TEST(AdaptiveAaPolicy, BurstSettleDoesNotRunDeferredClean) {
  EXPECT_FALSE(kCleanOnBurstSettle);
  // The clean is still deferred during the burst itself (counter stays clamped).
  EXPECT_TRUE(shouldDeferPeriodicFullRefresh(true, 1));
}
