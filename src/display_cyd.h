#pragma once

#include <cstdint>

#include "config.h"
#include "refiller_fsm.h"
#include "ui_model.h"

/**
 * @brief Initializes the CYD LovyanGFX display (ILI9341 or ST7789) and XPT2046
 *        touch controller in 320x240 landscape orientation.
 *        Backlight PWM on GPIO 21 remains exclusively owned by hw_driver.
 */
void displayInit(const TouchCalibration& cal);

/**
 * @brief Reads a debounced touch press (edge-triggered with 200 ms cooldown)
 *        in 320x240 landscape pixel coordinates.
 */
bool displayReadTouch(int16_t& x, int16_t& y);

/**
 * @brief Runs LovyanGFX 4-corner XPT2046 touch calibration.
 *        Caller MUST ensure pump is OFF and hwSetWatchdogEnabled(false) before
 *        calling, then re-enable the watchdog afterwards.
 */
TouchCalibration displayRunCalibration();

/**
 * @brief Renders the active UI screen (MAIN, CONFIG, or CALIBRATE) with
 *        change-detection caching to avoid flicker on unchanged frames.
 */
void displayRender(const UiController& ui, const FsmSnapshot& fsm,
                   const RefillerConfig& cfg, bool forceRedraw);
