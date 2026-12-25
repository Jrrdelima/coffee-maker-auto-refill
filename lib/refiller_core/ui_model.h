#pragma once

#include <cstddef>
#include <cstdint>

#include "config.h"
#include "refiller_fsm.h"

/**
 * @brief Active UI screen identifiers for the 320x240 landscape CYD display.
 */
enum class ScreenId : uint8_t {
  MAIN,
  CONFIG,
  CALIBRATE
};

/**
 * @brief High-level actions dispatched by touch interactions.
 */
enum class UiCommand : uint8_t {
  NONE,
  MANUAL_FILL,
  PAUSE_OR_STOP,
  RESUME,
  RESET_FAULT,
  ENTER_CONFIG,
  SAVE_AND_EXIT_CONFIG,
  TEST_PUMP_2S,
  START_CALIBRATE,
  FACTORY_RESET,
  CONFIG_CHANGED
};

/**
 * @brief Axis-aligned rectangle in display pixel coordinates.
 */
struct Rect {
  int16_t x;
  int16_t y;
  int16_t w;
  int16_t h;
};

/**
 * @brief Describes one touchable button returned by UiController::getActiveButtons().
 */
struct UiButton {
  Rect bounds;
  const char* label;
  UiCommand cmd;
  int8_t param;
};

constexpr int16_t SCREEN_W = 320;
constexpr int16_t SCREEN_H = 240;
constexpr uint8_t CONFIG_PAGE_COUNT = 3;

/**
 * @brief Pure C++11/17 touch UI layout, screen router, and backlight auto-dimmer.
 *
 * All button heights are >= 48 px and non-overlapping within 320x240:
 * - MAIN: top-right CFG button (y=4, h=48) and bottom primary/secondary actions (y=156, h=74).
 * - CONFIG Page 0: Timeout Auto (-/+), Timeout Manual (-/+), Pump PWM (-/+).
 * - CONFIG Page 1: Driver Polarity (toggle), Start Debounce (-/+), Cooldown (-/+).
 * - CONFIG Page 2: Screen Dim (cycle), Testar 2s, Calibrar, Padrao.
 * - CONFIG bottom bar on all pages: < ANT, PROX >, SALVAR (y=190, h=48).
 *
 * All elapsed-time comparisons use unsigned subtraction for uint32_t millis() wraparound.
 */
class UiController {
 public:
  explicit UiController(const RefillerConfig& cfg, bool hasValidCalibration);

  /** Returns the currently displayed screen. */
  ScreenId currentScreen() const;

  /** Returns 100 when awake or 15 when dimmed. */
  uint8_t backlightPct() const;

  /** Returns true when backlight auto-dimming is active. */
  bool isDimmed() const;

  /** Returns the active configuration page index in [0, CONFIG_PAGE_COUNT - 1]. */
  uint8_t configPage() const;

  /** Updates backlight dimming state based on FSM activity, config, and timestamp. */
  void tick(const FsmSnapshot& fsm, const RefillerConfig& cfg, uint32_t nowMs);

  /**
   * Processes a touch coordinate at nowMs.
   *
   * When dimmed, the first touch only wakes the backlight and returns UiCommand::NONE
   * without triggering any underlying button.
   */
  UiCommand onTouch(int16_t x, int16_t y, const FsmSnapshot& fsm,
                    RefillerConfig& workingCfg, uint32_t nowMs);

  /** Leaves CALIBRATE back to MAIN and wakes the backlight timer. */
  void onCalibrationComplete(uint32_t nowMs);

  /** Populates outBuf with active touchable buttons for the current screen/state/page. */
  size_t getActiveButtons(const FsmSnapshot& fsm, UiButton* outBuf, size_t maxBuf) const;

 private:
  ScreenId screen_;
  uint8_t configPage_;
  bool dimmed_;
  bool activityInit_;
  uint32_t lastActivityMs_;
};
