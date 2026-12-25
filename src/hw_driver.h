#pragma once

#include <cstdint>
#include "config.h"
#include "refiller_fsm.h"

/**
 * @brief Initializes pump output in the safe inactive state before PWM attach,
 *        float switch inputs, backlight PWM, and the 8s Task Watchdog Timer.
 */
void hwInit(const RefillerConfig& cfg);

/**
 * @brief Reads both float switches (true when closed to GND / LOW).
 */
SensorInput hwReadSensors();

/**
 * @brief Drives the pump output according to state, duty (0..100%), and polarity.
 *        Uses full inactive logic level when off, and full active level at 100%.
 */
void hwApplyPump(bool on, uint8_t dutyPct, bool activeHigh);

/**
 * @brief Sets TFT backlight brightness percentage (0..100%).
 */
void hwSetBacklight(uint8_t pct);

/**
 * @brief Resets the ESP32 Task Watchdog Timer when currently subscribed.
 */
void hwFeedWatchdog();

/**
 * @brief Enables or pauses the Task Watchdog Timer (e.g. during blocking touch
 *        calibration). Always forces the pump OFF before disabling the WDT.
 */
void hwSetWatchdogEnabled(bool enabled);
