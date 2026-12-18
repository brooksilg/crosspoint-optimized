#pragma once

#include <cstdint>

namespace reader_aa {

// Minimum gap between consecutive manual page turns. InputManager already debounces hardware
// switches (5 ms), and RenderLock serializes overlapping display passes; 60 ms prevents
// accidental mechanical double-triggers without throttling fast single taps.
constexpr unsigned long kMinManualTurnGapMs = 60;

// Idle dwell before flushing deferred SD progress writes after rapid page flipping.
constexpr unsigned long kProgressSaveDwellMs = 1200;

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

}  // namespace reader_aa
