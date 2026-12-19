#pragma once

#include <Arduino.h>

class GfxRenderer;

// Benchmark-only serial commands (compiled in only with CROSSPOINT_SERIAL_TEST_HOOKS).
//
//   CMD:SET <key> <value>  Set a TOGGLE/ENUM/VALUE setting by its JSON key (e.g. fadingFix,
//                          textAntiAliasing, refreshFrequency) and save. Special keys:
//                            font builtin|<SD family name>  reader font family (reloads fonts)
//                            fontSize <pt>                  reader font size (reloads fonts)
//                          Replies SET_OK <key>=<value> or SET_ERR <reason>.
//   CMD:GET <key>          Replies GET_OK <key>=<value> or GET_ERR.
//   CMD:BENCHINFO          One line with build + the settings a benchmark run depends on.
//   CMD:REBOOT             Save settings and restart (clean reader state after a font change).
//
// Returns true if `cmd` (without the "CMD:" prefix) was one of these commands.
bool benchHandleCommand(const String& cmd, GfxRenderer& renderer, Print& out);
