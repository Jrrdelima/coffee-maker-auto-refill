#include "refiller_fsm.h"

namespace {

constexpr uint32_t kDebounceStopMs = 300u;
constexpr uint32_t kDebounceFaultMs = 1000u;
constexpr uint32_t kPumpTestMs = 2000u;

bool elapsedAtLeast(uint32_t nowMs, uint32_t refMs, uint32_t limitMs) {
  return static_cast<uint32_t>(nowMs - refMs) >= limitMs;
}

uint32_t computePosInfTimeoutMs(uint16_t timeoutAutoSec) {
  const uint32_t roundedSec = (static_cast<uint32_t>(timeoutAutoSec) * 85u + 50u) / 100u;
  return roundedSec * 1000u;
}

}  // namespace

RefillerFsm::RefillerFsm(const RefillerConfig& cfg)
    : cfg_(clampConfig(cfg)),
      state_(RefillerState::IDLE),
      preTestState_(RefillerState::IDLE),
      fillOrigin_(FillOrigin::NONE),
      configHold_(false),
      lowFloatClosed_(false),
      highFloatClosed_(false),
      cooldownActive_(false),
      lastPumpStopMs_(0u),
      startTimerActive_(false),
      startStartMs_(0u),
      stopTimerActive_(false),
      stopStartMs_(0u),
      faultTimerActive_(false),
      faultStartMs_(0u),
      posInfActive_(false),
      posInfStartMs_(0u),
      fillStartMs_(0u),
      lastNowMs_(0u) {}

void RefillerFsm::updateConfig(const RefillerConfig& cfg) {
  cfg_ = clampConfig(cfg);
}

void RefillerFsm::setConfigHold(bool active, uint32_t nowMs) {
  if (active == configHold_) {
    return;
  }
  configHold_ = active;
  startTimerActive_ = false;
  if (active && state_ == RefillerState::FILLING) {
    stopPumpTo(RefillerState::PAUSED, nowMs);
  }
}

void RefillerFsm::tick(const SensorInput& in, uint32_t nowMs) {
  lowFloatClosed_ = in.lowFloatClosed;
  highFloatClosed_ = in.highFloatClosed;
  lastNowMs_ = nowMs;

  updateCooldown(nowMs);

  switch (state_) {
    case RefillerState::IDLE:
      tickIdle(in, nowMs);
      break;
    case RefillerState::FILLING:
      tickFilling(in, nowMs);
      break;
    case RefillerState::PAUSED:
    case RefillerState::FAULT_TIMEOUT:
    case RefillerState::FAULT_SENSOR:
      resetTimers();
      break;
  }
}

void RefillerFsm::requestManualFill(uint32_t nowMs) {
  if (state_ != RefillerState::IDLE || configHold_ || !highFloatClosed_) {
    return;
  }
  startFill(FillOrigin::MANUAL, nowMs);
}

void RefillerFsm::requestPauseOrStop(uint32_t nowMs) {
  if (state_ == RefillerState::FILLING) {
    stopPumpTo(RefillerState::PAUSED, nowMs);
  } else if (state_ == RefillerState::IDLE) {
    state_ = RefillerState::PAUSED;
    lastNowMs_ = nowMs;
    resetTimers();
  }
}

void RefillerFsm::requestResume(uint32_t nowMs) {
  (void)nowMs;
  if (state_ == RefillerState::PAUSED && !configHold_) {
    state_ = RefillerState::IDLE;
    resetTimers();
  }
}

void RefillerFsm::requestResetFault(uint32_t nowMs) {
  (void)nowMs;
  if (state_ == RefillerState::FAULT_TIMEOUT || state_ == RefillerState::FAULT_SENSOR) {
    state_ = RefillerState::IDLE;
    fillOrigin_ = FillOrigin::NONE;
    resetTimers();
  }
}

void RefillerFsm::requestPumpTest2s(uint32_t nowMs) {
  const bool stateAllowsTest = (state_ == RefillerState::IDLE || state_ == RefillerState::PAUSED);
  if (!stateAllowsTest || !highFloatClosed_) {
    return;
  }
  preTestState_ = state_;
  startFill(FillOrigin::TEST_2S, nowMs);
}

FsmSnapshot RefillerFsm::snapshot() const {
  const bool filling = (state_ == RefillerState::FILLING);
  return FsmSnapshot{
      state_,
      filling ? fillOrigin_ : FillOrigin::NONE,
      filling,
      filling ? cfg_.pumpDutyPct : static_cast<uint8_t>(0u),
      filling ? static_cast<uint32_t>(lastNowMs_ - fillStartMs_) : 0u,
      filling ? computeActiveTimeoutMs() : 0u,
      lowFloatClosed_,
      highFloatClosed_,
      configHold_,
  };
}

void RefillerFsm::updateCooldown(uint32_t nowMs) {
  const uint32_t cooldownMs = static_cast<uint32_t>(cfg_.cooldownSec) * 1000u;
  if (cooldownActive_ && elapsedAtLeast(nowMs, lastPumpStopMs_, cooldownMs)) {
    cooldownActive_ = false;
  }
}

void RefillerFsm::tickIdle(const SensorInput& in, uint32_t nowMs) {
  if (in.lowFloatClosed && !in.highFloatClosed) {
    startTimerActive_ = false;
    if (!faultTimerActive_) {
      faultTimerActive_ = true;
      faultStartMs_ = nowMs;
    } else if (elapsedAtLeast(nowMs, faultStartMs_, kDebounceFaultMs)) {
      state_ = RefillerState::FAULT_SENSOR;
      fillOrigin_ = FillOrigin::NONE;
      resetTimers();
    }
    return;
  }
  faultTimerActive_ = false;

  if (!configHold_ && !cooldownActive_ && in.lowFloatClosed && in.highFloatClosed) {
    const uint32_t debounceStartMs = static_cast<uint32_t>(cfg_.debounceStartTenths) * 100u;
    if (!startTimerActive_) {
      startTimerActive_ = true;
      startStartMs_ = nowMs;
    } else if (elapsedAtLeast(nowMs, startStartMs_, debounceStartMs)) {
      startFill(FillOrigin::AUTO, nowMs);
    }
    return;
  }
  startTimerActive_ = false;
}

void RefillerFsm::tickFilling(const SensorInput& in, uint32_t nowMs) {
  if (in.lowFloatClosed && !in.highFloatClosed) {
    if (!faultTimerActive_) {
      faultTimerActive_ = true;
      faultStartMs_ = nowMs;
    } else if (elapsedAtLeast(nowMs, faultStartMs_, kDebounceFaultMs)) {
      stopPumpTo(RefillerState::FAULT_SENSOR, nowMs);
      return;
    }
  } else {
    faultTimerActive_ = false;
  }

  // Stop as soon as the upper float stays HIGH for 300 ms (fail-safe for both
  // HIGH+HIGH and LOW+HIGH). When returning to IDLE with LOW+HIGH still active,
  // preserve the fault timer so FAULT_SENSOR still latches at 1000 ms total.
  if (!in.highFloatClosed) {
    if (!stopTimerActive_) {
      stopTimerActive_ = true;
      stopStartMs_ = nowMs;
    } else if (elapsedAtLeast(nowMs, stopStartMs_, kDebounceStopMs)) {
      const RefillerState target =
          (fillOrigin_ == FillOrigin::TEST_2S) ? preTestState_ : RefillerState::IDLE;
      const bool preserveFaultTimer =
          (target == RefillerState::IDLE && in.lowFloatClosed && !in.highFloatClosed);
      const bool savedFaultActive = faultTimerActive_;
      const uint32_t savedFaultStartMs = faultStartMs_;
      stopPumpTo(target, nowMs);
      if (preserveFaultTimer) {
        faultTimerActive_ = savedFaultActive;
        faultStartMs_ = savedFaultStartMs;
      }
      return;
    }
  } else {
    stopTimerActive_ = false;
  }

  switch (fillOrigin_) {
    case FillOrigin::TEST_2S:
      if (elapsedAtLeast(nowMs, fillStartMs_, kPumpTestMs)) {
        stopPumpTo(preTestState_, nowMs);
      }
      break;
    case FillOrigin::MANUAL: {
      const uint32_t manualLimitMs = static_cast<uint32_t>(cfg_.timeoutManualSec) * 1000u;
      if (elapsedAtLeast(nowMs, fillStartMs_, manualLimitMs)) {
        stopPumpTo(RefillerState::FAULT_TIMEOUT, nowMs);
      }
      break;
    }
    case FillOrigin::AUTO: {
      if (!posInfActive_ && !in.lowFloatClosed && in.highFloatClosed) {
        posInfActive_ = true;
        posInfStartMs_ = nowMs;
      }
      const uint32_t autoLimitMs = static_cast<uint32_t>(cfg_.timeoutAutoSec) * 1000u;
      if (elapsedAtLeast(nowMs, fillStartMs_, autoLimitMs)) {
        stopPumpTo(RefillerState::FAULT_TIMEOUT, nowMs);
        return;
      }
      if (posInfActive_ &&
          elapsedAtLeast(nowMs, posInfStartMs_, computePosInfTimeoutMs(cfg_.timeoutAutoSec))) {
        stopPumpTo(RefillerState::FAULT_TIMEOUT, nowMs);
      }
      break;
    }
    case FillOrigin::NONE:
      stopPumpTo(RefillerState::IDLE, nowMs);
      break;
  }
}

void RefillerFsm::startFill(FillOrigin origin, uint32_t nowMs) {
  state_ = RefillerState::FILLING;
  fillOrigin_ = origin;
  fillStartMs_ = nowMs;
  lastNowMs_ = nowMs;
  resetTimers();
}

void RefillerFsm::stopPumpTo(RefillerState target, uint32_t nowMs) {
  state_ = target;
  fillOrigin_ = FillOrigin::NONE;
  lastNowMs_ = nowMs;
  lastPumpStopMs_ = nowMs;
  cooldownActive_ = true;
  resetTimers();
}

void RefillerFsm::resetTimers() {
  startTimerActive_ = false;
  stopTimerActive_ = false;
  faultTimerActive_ = false;
  posInfActive_ = false;
}

uint32_t RefillerFsm::computeActiveTimeoutMs() const {
  switch (fillOrigin_) {
    case FillOrigin::TEST_2S:
      return kPumpTestMs;
    case FillOrigin::MANUAL:
      return static_cast<uint32_t>(cfg_.timeoutManualSec) * 1000u;
    case FillOrigin::AUTO: {
      uint32_t autoLimitMs = static_cast<uint32_t>(cfg_.timeoutAutoSec) * 1000u;
      if (posInfActive_) {
        const uint32_t elapsedAtPosInf = static_cast<uint32_t>(posInfStartMs_ - fillStartMs_);
        const uint32_t posInfLimitMs = computePosInfTimeoutMs(cfg_.timeoutAutoSec);
        if (elapsedAtPosInf < autoLimitMs && posInfLimitMs < autoLimitMs - elapsedAtPosInf) {
          autoLimitMs = elapsedAtPosInf + posInfLimitMs;
        }
      }
      return autoLimitMs;
    }
    case FillOrigin::NONE:
      return 0u;
  }
  return 0u;
}
