#pragma once

#include <cstdint>

namespace reader_aa {

// Minimum gap between consecutive manual page turns. InputManager already debounces hardware
// switches (5 ms), and RenderLock serializes overlapping display passes; 60 ms prevents
// accidental mechanical double-triggers without throttling fast single taps.
constexpr unsigned long kMinManualTurnGapMs = 60;

// If a manual page turn occurs within this window of the previous manual turn, treat it as
// burst flipping (deferring the second-pass AA overlay until the user stops on a page).
constexpr unsigned long kBurstTurnWindowMs = 1500;

// Idle dwell after a burst B/W page renders before running the deferred AA overlay pass.
constexpr unsigned long kBurstAaDwellMs = 350;

// Unsigned wrap-safe elapsed check: true when nowMs >= targetMs (mod 2^32).
inline bool timeReached(const unsigned long nowMs, const unsigned long targetMs) {
  return static_cast<unsigned long>(nowMs - targetMs) < (1UL << 31);
}

struct DeferredAaState {
  bool pending = false;
  bool needsPrecondition = false;
  bool needsFullClean = false;
  int spineIndex = -1;
  int pageNumber = -1;
  unsigned long readyAtMs = 0;

  bool hasLastManualTurn = false;
  unsigned long lastManualTurnAtMs = 0;

  // Record a manual page turn; returns true if this turn is part of a rapid-flip burst.
  bool recordManualTurn(const unsigned long nowMs) {
    const bool burst = hasLastManualTurn && (nowMs - lastManualTurnAtMs) < kBurstTurnWindowMs;
    lastManualTurnAtMs = nowMs;
    hasLastManualTurn = true;
    return burst;
  }

  void schedule(const int spine, const int page, const unsigned long nowMs, const bool burstMode,
                const bool hasQueuedTurns, const bool precond, const bool fullClean = false) {
    pending = true;
    needsPrecondition = precond;
    needsFullClean = fullClean;
    spineIndex = spine;
    pageNumber = page;
    const unsigned long dwell = (burstMode || hasQueuedTurns) ? kBurstAaDwellMs : 0;
    readyAtMs = nowMs + dwell;
  }

  void clear() {
    pending = false;
    needsPrecondition = false;
    needsFullClean = false;
    spineIndex = -1;
    pageNumber = -1;
    readyAtMs = 0;
  }

  // Returns true when the deferred AA overlay should be triggered for the current resting page.
  bool isDue(const unsigned long nowMs, const int currentSpine, const int currentPage, const bool renderBusy,
             const bool inputActive, const int8_t pendingTurns) const {
    if (!pending) return false;
    if (spineIndex != currentSpine || pageNumber != currentPage) return false;
    if (renderBusy || inputActive || pendingTurns != 0) return false;
    return timeReached(nowMs, readyAtMs);
  }
};

// On X3 (UC8253), AA-ON bursts use preBwMid (27 frames) so stopping settles in one clean
// gray pass without a second preconditionGrayscale() pulse; AA-OFF keeps 19-frame _fast.
inline bool shouldUsePreBwMidForBurst(const bool isX3, const bool needsAnyGrayscale) {
  return isX3 && needsAnyGrayscale;
}

// During rapid burst flipping, defer periodic full refreshes so bursts never stall for ~2.3s;
// the resting page runs the clean refresh once flipping stops.
inline bool shouldDeferPeriodicFullRefresh(const bool deferAaNow, const int pagesUntilFullRefresh) {
  return deferAaNow && pagesUntilFullRefresh <= 1;
}

// Idle dwell before flushing deferred SD progress writes after rapid page flipping.
constexpr unsigned long kProgressSaveDwellMs = 1200;

// Idle delay before Smart Sunlight Fading Fix powers off panel rails (well under ~5 s fade onset).
constexpr unsigned long kSmartFadingFixIdleMs = 1500;

// Returns true if the SD card progress write should be deferred until flipping settles.
inline bool shouldDeferProgressSave(const bool burstMode, const bool aaPending, const int8_t pendingTurns,
                                    const bool chapterChanged, const bool atEndOfBook) {
  if (chapterChanged || atEndOfBook) return false;
  return burstMode || aaPending || pendingTurns != 0;
}

// Returns true when a previously deferred SD card progress write should be flushed.
inline bool isProgressSaveDue(const bool dirty, const unsigned long nowMs, const unsigned long dirtySinceMs,
                              const bool aaPending, const bool renderBusy, const int8_t pendingTurns) {
  if (!dirty || aaPending || renderBusy || pendingTurns != 0) return false;
  return (nowMs - dirtySinceMs) >= kProgressSaveDwellMs;
}

// Smart fadingFix powers off rails after kSmartFadingFixIdleMs of display inactivity.
inline bool isSmartPowerOffDue(const bool armed, const unsigned long nowMs, const unsigned long lastRefreshMs,
                               const bool renderBusy, const bool deferredWorkPending) {
  if (!armed || renderBusy || deferredWorkPending) return false;
  return (nowMs - lastRefreshMs) >= kSmartFadingFixIdleMs;
}

}  // namespace reader_aa
