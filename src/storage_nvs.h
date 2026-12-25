#pragma once

#include "config.h"

/**
 * @brief Loads persistent configuration from NVS ("refiller"), falling back
 *        to defaultConfig() for missing keys and clamping all values.
 */
RefillerConfig loadConfigNvs();

/**
 * @brief Saves configuration to NVS ("refiller") after clamping to valid bounds.
 */
void saveConfigNvs(const RefillerConfig& cfg);

/**
 * @brief Loads XPT2046 touch calibration from NVS ("refiller").
 *        Returns {false, {0}} if missing, invalid, or size-mismatched.
 */
TouchCalibration loadTouchCalNvs();

/**
 * @brief Saves XPT2046 touch calibration coefficients and validity flag to NVS.
 */
void saveTouchCalNvs(const TouchCalibration& cal);

/**
 * @brief Clears all stored keys in the "refiller" NVS namespace.
 */
void clearAllNvs();
