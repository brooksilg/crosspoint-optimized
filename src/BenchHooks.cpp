#include "BenchHooks.h"

#ifdef CROSSPOINT_SERIAL_TEST_HOOKS

#include <GfxRenderer.h>
#include <Logging.h>

#include <atomic>
#include <cstdlib>
#include <cstring>
#include <string>

#include "CrossPointSettings.h"
#include "SdCardFontSystem.h"
#include "SettingsList.h"
#include "activities/RenderLock.h"

namespace {

std::atomic<bool> refreshResetRequested{false};

bool parseValue(const String& text, long& out) {
  if (text.length() == 0) return false;
  char* end = nullptr;
  out = strtol(text.c_str(), &end, 10);
  return end && *end == '\0';
}

// Highest valid value for a TOGGLE/ENUM/VALUE setting; -1 if not settable here.
int maxValueFor(const SettingInfo& s) {
  switch (s.type) {
    case SettingType::TOGGLE:
      return 1;
    case SettingType::ENUM: {
      const size_t n = s.enumStringValues.empty() ? s.enumLabels().size() : s.enumStringValues.size();
      return n == 0 ? -1 : static_cast<int>(n) - 1;
    }
    case SettingType::VALUE:
      return s.valueRange.max;
    default:
      return -1;
  }
}

bool readSetting(const SettingInfo& s, long& out) {
  if (s.valuePtr) {
    out = SETTINGS.*(s.valuePtr);
    return true;
  }
  if (s.valueGetter) {
    out = s.valueGetter();
    return true;
  }
  return false;
}

// Visits the one setting whose JSON key matches; returns false if none matched.
template <typename Fn>
bool withSetting(const char* key, Fn fn) {
  bool found = false;
  forEachSetting(
      &sdFontSystem.registry(), nullptr, [key](const char* k) { return k && strcmp(k, key) == 0; },
      [&](SettingInfo& s) {
        if (found) return;
        found = true;
        fn(s);
      });
  return found;
}

void reloadFonts(GfxRenderer& renderer) {
  // Same contract as TextSettingsActivity::applyFamily/applySize: ensureLoaded() frees the resident
  // SD font, so the render task must not be walking it.
  RenderLock lock;
  sdFontSystem.ensureLoaded(renderer, /*retryUnavailable=*/false);
}

void handleSet(const String& args, GfxRenderer& renderer, Print& out) {
  const int sp = args.indexOf(' ');
  if (sp <= 0) {
    out.print("SET_ERR usage: CMD:SET <key> <value>\n");
    return;
  }
  String key = args.substring(0, sp);
  String value = args.substring(sp + 1);
  key.trim();
  value.trim();

  if (key == "font") {
    if (value.equalsIgnoreCase("builtin")) {
      SETTINGS.sdFontFamilyName[0] = '\0';
    } else if (sdFontSystem.registry().findFamily(value.c_str())) {
      strncpy(SETTINGS.sdFontFamilyName, value.c_str(), sizeof(SETTINGS.sdFontFamilyName) - 1);
      SETTINGS.sdFontFamilyName[sizeof(SETTINGS.sdFontFamilyName) - 1] = '\0';
    } else {
      out.printf("SET_ERR unknown SD font family '%s'\n", value.c_str());
      return;
    }
    reloadFonts(renderer);
    SETTINGS.saveToFile();
    out.printf("SET_OK font=%s size=%u\n", SETTINGS.sdFontFamilyName[0] ? SETTINGS.sdFontFamilyName : "builtin",
               SETTINGS.fontPointSize);
    return;
  }

  long v = 0;
  if (!parseValue(value, v) || v < 0 || v > 255) {
    out.printf("SET_ERR bad value '%s'\n", value.c_str());
    return;
  }

  if (key == "fontSize") {
    SETTINGS.fontPointSize = static_cast<uint8_t>(v);
    reloadFonts(renderer);  // snaps to the nearest size the family ships
    SETTINGS.saveToFile();
    out.printf("SET_OK fontSize=%u (requested %ld)\n", SETTINGS.fontPointSize, v);
    return;
  }

  bool ok = false;
  String err = "not a settable key";
  const bool found = withSetting(key.c_str(), [&](SettingInfo& s) {
    const int maxV = maxValueFor(s);
    if (maxV < 0) return;
    if (s.type == SettingType::VALUE && v < s.valueRange.min) {
      err = "below minimum";
      return;
    }
    if (v > maxV) {
      err = "above maximum " + String(maxV);
      return;
    }
    if (s.valuePtr) {
      SETTINGS.*(s.valuePtr) = static_cast<uint8_t>(v);
    } else if (s.valueSetter) {
      s.valueSetter(static_cast<uint8_t>(v));
    } else {
      return;
    }
    ok = true;
  });
  if (!found) {
    out.printf("SET_ERR unknown key '%s'\n", key.c_str());
  } else if (!ok) {
    out.printf("SET_ERR %s: %s\n", key.c_str(), err.c_str());
  } else {
    SETTINGS.saveToFile();
    out.printf("SET_OK %s=%ld\n", key.c_str(), v);
  }
}

void handleGet(const String& key, Print& out) {
  if (key == "font") {
    out.printf("GET_OK font=%s\n", SETTINGS.sdFontFamilyName[0] ? SETTINGS.sdFontFamilyName : "builtin");
    return;
  }
  if (key == "fontSize") {
    out.printf("GET_OK fontSize=%u\n", SETTINGS.fontPointSize);
    return;
  }
  long v = 0;
  bool ok = false;
  const bool found = withSetting(key.c_str(), [&](SettingInfo& s) { ok = readSetting(s, v); });
  if (found && ok) {
    out.printf("GET_OK %s=%ld\n", key.c_str(), v);
  } else {
    out.printf("GET_ERR unknown key '%s'\n", key.c_str());
  }
}

}  // namespace

bool benchHandleCommand(const String& cmd, GfxRenderer& renderer, Print& out) {
  if (cmd.startsWith("SET ")) {
    handleSet(cmd.substring(4), renderer, out);
    return true;
  }
  if (cmd.startsWith("GET ")) {
    String key = cmd.substring(4);
    key.trim();
    handleGet(key, out);
    return true;
  }
  if (cmd == "BENCHINFO") {
#ifdef CROSSPOINT_VERSION
    const char* version = CROSSPOINT_VERSION;
#else
    const char* version = "unknown";
#endif
    out.printf(
        "BENCHINFO version=%s fadingFix=%u textAntiAliasing=%u refreshFrequency=%u font=%s fontSize=%u "
        "hyphenation=%u freeHeap=%u maxAlloc=%u\n",
        version, SETTINGS.fadingFix, SETTINGS.textAntiAliasing, SETTINGS.refreshFrequency,
        SETTINGS.sdFontFamilyName[0] ? SETTINGS.sdFontFamilyName : "builtin", SETTINGS.fontPointSize,
        SETTINGS.hyphenationEnabled, static_cast<unsigned>(ESP.getFreeHeap()),
        static_cast<unsigned>(ESP.getMaxAllocHeap()));
    return true;
  }
  if (cmd == "RESETREFRESH") {
    refreshResetRequested.store(true, std::memory_order_release);
    out.print("RESETREFRESH_OK\n");
    return true;
  }
  if (cmd == "REBOOT") {
    SETTINGS.saveToFile();
    out.print("REBOOT_OK\n");
    out.flush();
    delay(100);
    ESP.restart();
    return true;
  }
  return false;
}

bool benchTakeRefreshReset() { return refreshResetRequested.exchange(false, std::memory_order_acq_rel); }

#else

bool benchHandleCommand(const String&, GfxRenderer&, Print&) { return false; }
bool benchTakeRefreshReset() { return false; }

#endif  // CROSSPOINT_SERIAL_TEST_HOOKS
