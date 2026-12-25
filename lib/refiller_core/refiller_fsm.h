#pragma once

#include <cstdint>
#include "config.h"

/**
 * @brief Operating states for the fail-safe coffee-maker refiller FSM.
 */
enum class RefillerState : uint8_t {
  IDLE,
  FILLING,
  PAUSED,
  FAULT_TIMEOUT,
  FAULT_SENSOR
};

/**
 * @brief Trigger origin for an active filling cycle.
 */
enum class FillOrigin : uint8_t {
  NONE,
  AUTO,
  MANUAL,
  TEST_2S
};

/**
 * @brief Instantaneous float switch readings (true = LOW closed to GND).
 */
struct SensorInput {
  bool lowFloatClosed;
  bool highFloatClosed;
};

/**
 * @brief Read-only snapshot of the FSM state and active pump parameters.
 */
struct FsmSnapshot {
  RefillerState state;
  FillOrigin fillOrigin;
  bool pumpOn;
  uint8_t activeDutyPct;
  uint32_t fillElapsedMs;
  uint32_t activeTimeoutMs;
  bool lowFloatClosed;
  bool highFloatClosed;
  bool configHold;
};

/**
 * @brief Pure C++11/17 fail-safe 5-state machine controlling the water pump.
 *
 * All elapsed-time comparisons use unsigned subtraction so uint32_t millis()
 * wraparound is handled cleanly.
 */
class RefillerFsm {
 public:
  explicit RefillerFsm(const RefillerConfig& cfg);

  /** Replaces configuration after clamping all parameters to safe bounds. */
  void updateConfig(const RefillerConfig& cfg);

  /**
   * Inhibits automatic/manual fills while editing settings; cuts an active
   * fill immediately and transitions to PAUSED so it never auto-restarts.
   */
  void setConfigHold(bool active, uint32_t nowMs);

  /** Advances timers and evaluates float inputs at timestamp nowMs. */
  void tick(const SensorInput& in, uint32_t nowMs);

  /** Starts a manual fill if IDLE, not in config hold, and upper float is LOW. */
  void requestManualFill(uint32_t nowMs);

  /** Cuts the pump (if running) and latches PAUSED; never clears FAULT_*. */
  void requestPauseOrStop(uint32_t nowMs);

  /** Leaves PAUSED back to IDLE when not in config hold. */
  void requestResume(uint32_t nowMs);

  /** Clears FAULT_TIMEOUT or FAULT_SENSOR back to IDLE without starting pump. */
  void requestResetFault(uint32_t nowMs);

  /**
   * Runs a 2-second bench pump test when in IDLE or PAUSED, not in FAULT_*,
   * and highFloatClosed == true (permitted while configHold == true).
   */
  void requestPumpTest2s(uint32_t nowMs);

  /** Returns a consistent read-only snapshot of the current state. */
  FsmSnapshot snapshot() const;

 private:
  void updateCooldown(uint32_t nowMs);
  void tickIdle(const SensorInput& in, uint32_t nowMs);
  void tickFilling(const SensorInput& in, uint32_t nowMs);
  void startFill(FillOrigin origin, uint32_t nowMs);
  void stopPumpTo(RefillerState target, uint32_t nowMs);
  void resetTimers();
  uint32_t computeActiveTimeoutMs() const;

  RefillerConfig cfg_;
  RefillerState state_;
  RefillerState preTestState_;
  FillOrigin fillOrigin_;
  bool configHold_;
  bool lowFloatClosed_;
  bool highFloatClosed_;

  bool cooldownActive_;
  uint32_t lastPumpStopMs_;

  bool startTimerActive_;
  uint32_t startStartMs_;

  bool stopTimerActive_;
  uint32_t stopStartMs_;

  bool faultTimerActive_;
  uint32_t faultStartMs_;

  bool posInfActive_;
  uint32_t posInfStartMs_;

  uint32_t fillStartMs_;
  uint32_t lastNowMs_;
};
