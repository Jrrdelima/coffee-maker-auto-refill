#include "config.h"

#include <cstddef>

namespace {

constexpr uint16_t kTimeoutAutoMin = 20;
constexpr uint16_t kTimeoutAutoMax = 180;
constexpr uint16_t kTimeoutManualMin = 5;
constexpr uint16_t kTimeoutManualMax = 60;
constexpr uint8_t kPumpDutyMin = 50;
constexpr uint8_t kPumpDutyMax = 100;
constexpr uint8_t kDebounceStartMin = 5;
constexpr uint8_t kDebounceStartMax = 50;
constexpr uint16_t kCooldownMin = 5;
constexpr uint16_t kCooldownMax = 60;
constexpr int32_t kConfigStep = 5;

constexpr uint16_t kDefaultScreenDimSec = 60;
constexpr uint16_t kScreenDimOptions[] = {0, 30, 60, 120};

template <typename T>
T clampRange(int32_t value, int32_t minVal, int32_t maxVal) {
  if (value < minVal) {
    return static_cast<T>(minVal);
  }
  if (value > maxVal) {
    return static_cast<T>(maxVal);
  }
  return static_cast<T>(value);
}

template <typename T>
void stepField(T& field, int32_t minVal, int32_t maxVal, int8_t dir) {
  const int32_t delta = (dir > 0) ? kConfigStep : ((dir < 0) ? -kConfigStep : 0);
  field = clampRange<T>(static_cast<int32_t>(field) + delta, minVal, maxVal);
}

uint16_t normalizeScreenDim(uint16_t value) {
  for (uint16_t option : kScreenDimOptions) {
    if (value == option) {
      return value;
    }
  }
  return kDefaultScreenDimSec;
}

}  // namespace

RefillerConfig defaultConfig() {
  return RefillerConfig{
      60,    // timeoutAutoSec
      20,    // timeoutManualSec
      80,    // pumpDutyPct
      true,  // driverActiveHigh
      15,    // debounceStartTenths
      10,    // cooldownSec
      kDefaultScreenDimSec,
  };
}

RefillerConfig clampConfig(RefillerConfig cfg) {
  cfg.timeoutAutoSec = clampRange<uint16_t>(cfg.timeoutAutoSec, kTimeoutAutoMin, kTimeoutAutoMax);
  cfg.timeoutManualSec =
      clampRange<uint16_t>(cfg.timeoutManualSec, kTimeoutManualMin, kTimeoutManualMax);
  cfg.pumpDutyPct = clampRange<uint8_t>(cfg.pumpDutyPct, kPumpDutyMin, kPumpDutyMax);
  cfg.debounceStartTenths =
      clampRange<uint8_t>(cfg.debounceStartTenths, kDebounceStartMin, kDebounceStartMax);
  cfg.cooldownSec = clampRange<uint16_t>(cfg.cooldownSec, kCooldownMin, kCooldownMax);
  cfg.screenDimSec = normalizeScreenDim(cfg.screenDimSec);
  return cfg;
}

void stepTimeoutAuto(RefillerConfig& cfg, int8_t dir) {
  stepField(cfg.timeoutAutoSec, kTimeoutAutoMin, kTimeoutAutoMax, dir);
}

void stepTimeoutManual(RefillerConfig& cfg, int8_t dir) {
  stepField(cfg.timeoutManualSec, kTimeoutManualMin, kTimeoutManualMax, dir);
}

void stepPumpDuty(RefillerConfig& cfg, int8_t dir) {
  stepField(cfg.pumpDutyPct, kPumpDutyMin, kPumpDutyMax, dir);
}

void toggleDriverPolarity(RefillerConfig& cfg) {
  cfg.driverActiveHigh = !cfg.driverActiveHigh;
}

void stepDebounceStart(RefillerConfig& cfg, int8_t dir) {
  stepField(cfg.debounceStartTenths, kDebounceStartMin, kDebounceStartMax, dir);
}

void stepCooldown(RefillerConfig& cfg, int8_t dir) {
  stepField(cfg.cooldownSec, kCooldownMin, kCooldownMax, dir);
}

void cycleScreenDim(RefillerConfig& cfg) {
  constexpr size_t count = sizeof(kScreenDimOptions) / sizeof(kScreenDimOptions[0]);
  for (size_t i = 0; i < count; ++i) {
    if (cfg.screenDimSec == kScreenDimOptions[i]) {
      cfg.screenDimSec = kScreenDimOptions[(i + 1) % count];
      return;
    }
  }
  cfg.screenDimSec = kDefaultScreenDimSec;
}
