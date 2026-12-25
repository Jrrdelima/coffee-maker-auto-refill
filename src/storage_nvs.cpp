#include "storage_nvs.h"

#include <Preferences.h>

namespace {

constexpr const char* kNvsNamespace = "refiller";

// NVS key names must remain <= 15 characters.
constexpr const char* kKeyTimeoutAuto = "t_auto";
constexpr const char* kKeyTimeoutManual = "t_manual";
constexpr const char* kKeyPumpDuty = "duty_pct";
constexpr const char* kKeyDriverActiveHigh = "drv_high";
constexpr const char* kKeyDebounceStart = "deb_start";
constexpr const char* kKeyCooldown = "cooldown";
constexpr const char* kKeyScreenDim = "scr_dim";
constexpr const char* kKeyCalOk = "cal_ok";
constexpr const char* kKeyTouchCal = "tcal";

}  // namespace

RefillerConfig loadConfigNvs() {
  RefillerConfig cfg = defaultConfig();
  Preferences prefs;
  if (!prefs.begin(kNvsNamespace, true)) {
    return cfg;
  }

  cfg.timeoutAutoSec = prefs.getUShort(kKeyTimeoutAuto, cfg.timeoutAutoSec);
  cfg.timeoutManualSec = prefs.getUShort(kKeyTimeoutManual, cfg.timeoutManualSec);
  cfg.pumpDutyPct = prefs.getUChar(kKeyPumpDuty, cfg.pumpDutyPct);
  cfg.driverActiveHigh = prefs.getBool(kKeyDriverActiveHigh, cfg.driverActiveHigh);
  cfg.debounceStartTenths = prefs.getUChar(kKeyDebounceStart, cfg.debounceStartTenths);
  cfg.cooldownSec = prefs.getUShort(kKeyCooldown, cfg.cooldownSec);
  cfg.screenDimSec = prefs.getUShort(kKeyScreenDim, cfg.screenDimSec);

  prefs.end();
  return clampConfig(cfg);
}

void saveConfigNvs(const RefillerConfig& cfg) {
  const RefillerConfig safe = clampConfig(cfg);
  Preferences prefs;
  if (!prefs.begin(kNvsNamespace, false)) {
    return;
  }

  prefs.putUShort(kKeyTimeoutAuto, safe.timeoutAutoSec);
  prefs.putUShort(kKeyTimeoutManual, safe.timeoutManualSec);
  prefs.putUChar(kKeyPumpDuty, safe.pumpDutyPct);
  prefs.putBool(kKeyDriverActiveHigh, safe.driverActiveHigh);
  prefs.putUChar(kKeyDebounceStart, safe.debounceStartTenths);
  prefs.putUShort(kKeyCooldown, safe.cooldownSec);
  prefs.putUShort(kKeyScreenDim, safe.screenDimSec);

  prefs.end();
}

TouchCalibration loadTouchCalNvs() {
  TouchCalibration cal{};
  Preferences prefs;
  if (!prefs.begin(kNvsNamespace, true)) {
    return cal;
  }

  const bool calOk = prefs.getBool(kKeyCalOk, false);
  const size_t bytesLen = prefs.getBytesLength(kKeyTouchCal);
  if (!calOk || bytesLen != sizeof(cal.data)) {
    prefs.end();
    return cal;
  }

  const size_t readLen = prefs.getBytes(kKeyTouchCal, cal.data, sizeof(cal.data));
  prefs.end();

  if (readLen != sizeof(cal.data)) {
    return TouchCalibration{};
  }

  cal.valid = true;
  return cal;
}

void saveTouchCalNvs(const TouchCalibration& cal) {
  Preferences prefs;
  if (!prefs.begin(kNvsNamespace, false)) {
    return;
  }

  const size_t written = prefs.putBytes(kKeyTouchCal, cal.data, sizeof(cal.data));
  prefs.putBool(kKeyCalOk, cal.valid && (written == sizeof(cal.data)));

  prefs.end();
}

void clearAllNvs() {
  Preferences prefs;
  if (!prefs.begin(kNvsNamespace, false)) {
    return;
  }

  prefs.clear();
  prefs.end();
}
