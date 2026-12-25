#pragma once

#include <cstdint>

/**
 * @brief Persistent configuration parameters for the coffee-maker refiller.
 */
struct RefillerConfig {
  uint16_t timeoutAutoSec;
  uint16_t timeoutManualSec;
  uint8_t pumpDutyPct;
  bool driverActiveHigh;
  uint8_t debounceStartTenths;
  uint16_t cooldownSec;
  uint16_t screenDimSec;
};

/**
 * @brief Stored XPT2046 touchscreen calibration coefficients.
 */
struct TouchCalibration {
  bool valid;
  uint16_t data[8];
};

/** Returns a RefillerConfig populated with safe factory defaults. */
RefillerConfig defaultConfig();

/** Clamps all fields of cfg to valid bounds and normalizes discrete options. */
RefillerConfig clampConfig(RefillerConfig cfg);

/** Steps timeoutAutoSec by +/-5s within [20, 180] according to dir sign. */
void stepTimeoutAuto(RefillerConfig& cfg, int8_t dir);

/** Steps timeoutManualSec by +/-5s within [5, 60] according to dir sign. */
void stepTimeoutManual(RefillerConfig& cfg, int8_t dir);

/** Steps pumpDutyPct by +/-5% within [50, 100] according to dir sign. */
void stepPumpDuty(RefillerConfig& cfg, int8_t dir);

/** Toggles pump driver output polarity between active-high and active-low. */
void toggleDriverPolarity(RefillerConfig& cfg);

/** Steps debounceStartTenths by +/-0.5s (5 tenths) within [5, 50] according to dir sign. */
void stepDebounceStart(RefillerConfig& cfg, int8_t dir);

/** Steps cooldownSec by +/-5s within [5, 60] according to dir sign. */
void stepCooldown(RefillerConfig& cfg, int8_t dir);

/** Cycles screenDimSec through {0, 30, 60, 120}, normalizing invalid values to 60. */
void cycleScreenDim(RefillerConfig& cfg);
