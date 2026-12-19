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

// Adaptive burst window: a turn only counts as a burst if it arrives before the previous full AA
// turn (base + gray pass) could have finished plus this margin. Panels whose AA turn fits inside a
// brisk reading gap (X4: ~860 ms) keep full AA on every page; slower panels keep a wider window.
constexpr unsigned long kBurstWindowMarginMs = 100;
constexpr unsigned long kMinBurstTurnWindowMs = 700;

inline unsigned long adaptiveBurstWindowMs(const unsigned long fullAaTurnMs) {
  const unsigned long w = fullAaTurnMs + kBurstWindowMarginMs;
  if (w < kMinBurstTurnWindowMs) return kMinBurstTurnWindowMs;
  if (w > kBurstTurnWindowMs) return kBurstTurnWindowMs;
  return w;
}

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
  // Starts at the conservative maximum until a full AA turn has been measured on this panel.
  unsigned long burstWindowMs = kBurstTurnWindowMs;

  // Feed the duration of a completed full AA turn (no periodic clean) to adapt the burst window.
  void noteFullAaTurn(const unsigned long turnMs) { burstWindowMs = adaptiveBurstWindowMs(turnMs); }

  // Record a manual page turn; returns true if this turn is part of a rapid-flip burst.
  bool recordManualTurn(const unsigned long nowMs) {
    const bool burst = hasLastManualTurn && (nowMs - lastManualTurnAtMs) < burstWindowMs;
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

// During rapid burst flipping, defer periodic full refreshes so bursts never stall for ~2.3s.
// The refresh counter stays clamped at 1, so the clean is paid by the next *regular* (non-burst)
// turn rather than the burst's resting page: the settle stays a single dwell + AA pass instead of
// clean + AA (~1.7 s on X4, ~1.8 s on X3).
inline bool shouldDeferPeriodicFullRefresh(const bool deferAaNow, const int pagesUntilFullRefresh) {
  return deferAaNow && pagesUntilFullRefresh <= 1;
}

// Whether the burst's resting page should run the deferred periodic clean itself. False: carry it
// to the next regular turn (see shouldDeferPeriodicFullRefresh).
constexpr bool kCleanOnBurstSettle = false;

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
