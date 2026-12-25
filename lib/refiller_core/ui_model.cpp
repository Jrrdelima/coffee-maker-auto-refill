#include "ui_model.h"

namespace {

constexpr uint8_t kBacklightAwakePct = 100;
constexpr uint8_t kBacklightDimPct = 15;
constexpr size_t kMaxUiButtons = 12;

constexpr int16_t kRow1Y = 28;
constexpr int16_t kRow2Y = 82;
constexpr int16_t kRow3Y = 136;
constexpr int16_t kBottomBarY = 190;
constexpr int16_t kBtnHeight = 48;

constexpr int16_t kMinusX = 184;
constexpr int16_t kPlusX = 252;
constexpr int16_t kStepBtnW = 60;
constexpr int16_t kWideRightW = 128;

// Internal button parameter codes stored in UiButton::param.
enum ConfigParam : int8_t {
  kParamNone = 0,
  kParamTimeoutAutoDec = 1,
  kParamTimeoutAutoInc = 2,
  kParamTimeoutManualDec = 3,
  kParamTimeoutManualInc = 4,
  kParamPumpDutyDec = 5,
  kParamPumpDutyInc = 6,
  kParamToggleDriver = 7,
  kParamDebounceDec = 8,
  kParamDebounceInc = 9,
  kParamCooldownDec = 10,
  kParamCooldownInc = 11,
  kParamCycleScreenDim = 12,
  kParamPagePrev = -1,
  kParamPageNext = -2
};

void appendButton(UiButton* outBuf, size_t maxBuf, size_t& count, const UiButton& btn) {
  if (count < maxBuf) {
    outBuf[count] = btn;
    ++count;
  }
}

void appendStepPair(UiButton* outBuf, size_t maxBuf, size_t& count, int16_t y,
                    int8_t decParam, int8_t incParam) {
  appendButton(outBuf, maxBuf, count,
               UiButton{Rect{kMinusX, y, kStepBtnW, kBtnHeight}, "-",
                        UiCommand::CONFIG_CHANGED, decParam});
  appendButton(outBuf, maxBuf, count,
               UiButton{Rect{kPlusX, y, kStepBtnW, kBtnHeight}, "+",
                        UiCommand::CONFIG_CHANGED, incParam});
}

void appendConfigBottomBar(UiButton* outBuf, size_t maxBuf, size_t& count) {
  appendButton(outBuf, maxBuf, count,
               UiButton{Rect{8, kBottomBarY, 96, kBtnHeight}, "< ANT",
                        UiCommand::NONE, kParamPagePrev});
  appendButton(outBuf, maxBuf, count,
               UiButton{Rect{112, kBottomBarY, 96, kBtnHeight}, "PROX >",
                        UiCommand::NONE, kParamPageNext});
  appendButton(outBuf, maxBuf, count,
               UiButton{Rect{216, kBottomBarY, 96, kBtnHeight}, "SALVAR",
                        UiCommand::SAVE_AND_EXIT_CONFIG, kParamNone});
}

bool containsPoint(const Rect& r, int16_t x, int16_t y) {
  const int32_t x2 = static_cast<int32_t>(r.x) + r.w;
  const int32_t y2 = static_cast<int32_t>(r.y) + r.h;
  return (x >= r.x) && (x < x2) && (y >= r.y) && (y < y2);
}

bool shouldKeepAwake(const FsmSnapshot& fsm) {
  return (fsm.state == RefillerState::FILLING) ||
         (fsm.state == RefillerState::FAULT_TIMEOUT) ||
         (fsm.state == RefillerState::FAULT_SENSOR);
}

void applyConfigAdjustment(int8_t param, RefillerConfig& workingCfg) {
  switch (param) {
    case kParamTimeoutAutoDec:
      stepTimeoutAuto(workingCfg, -1);
      break;
    case kParamTimeoutAutoInc:
      stepTimeoutAuto(workingCfg, +1);
      break;
    case kParamTimeoutManualDec:
      stepTimeoutManual(workingCfg, -1);
      break;
    case kParamTimeoutManualInc:
      stepTimeoutManual(workingCfg, +1);
      break;
    case kParamPumpDutyDec:
      stepPumpDuty(workingCfg, -1);
      break;
    case kParamPumpDutyInc:
      stepPumpDuty(workingCfg, +1);
      break;
    case kParamToggleDriver:
      toggleDriverPolarity(workingCfg);
      break;
    case kParamDebounceDec:
      stepDebounceStart(workingCfg, -1);
      break;
    case kParamDebounceInc:
      stepDebounceStart(workingCfg, +1);
      break;
    case kParamCooldownDec:
      stepCooldown(workingCfg, -1);
      break;
    case kParamCooldownInc:
      stepCooldown(workingCfg, +1);
      break;
    case kParamCycleScreenDim:
      cycleScreenDim(workingCfg);
      break;
    default:
      break;
  }
}

}  // namespace

UiController::UiController(const RefillerConfig& cfg, bool hasValidCalibration)
    : screen_(hasValidCalibration ? ScreenId::MAIN : ScreenId::CALIBRATE),
      configPage_(0),
      dimmed_(false),
      activityInit_(false),
      lastActivityMs_(0) {
  static_cast<void>(cfg);
}

ScreenId UiController::currentScreen() const {
  return screen_;
}

uint8_t UiController::backlightPct() const {
  return dimmed_ ? kBacklightDimPct : kBacklightAwakePct;
}

bool UiController::isDimmed() const {
  return dimmed_;
}

uint8_t UiController::configPage() const {
  return configPage_;
}

void UiController::tick(const FsmSnapshot& fsm, const RefillerConfig& cfg, uint32_t nowMs) {
  if (!activityInit_) {
    lastActivityMs_ = nowMs;
    activityInit_ = true;
  }

  const uint16_t dimSec = clampConfig(cfg).screenDimSec;
  if (dimSec == 0 || screen_ == ScreenId::CALIBRATE || shouldKeepAwake(fsm)) {
    dimmed_ = false;
    lastActivityMs_ = nowMs;
    return;
  }

  const uint32_t dimTimeoutMs = static_cast<uint32_t>(dimSec) * 1000u;
  if ((nowMs - lastActivityMs_) >= dimTimeoutMs) {
    dimmed_ = true;
  }
}

UiCommand UiController::onTouch(int16_t x, int16_t y, const FsmSnapshot& fsm,
                                RefillerConfig& workingCfg, uint32_t nowMs) {
  lastActivityMs_ = nowMs;
  activityInit_ = true;

  // First touch while dimmed only wakes the backlight without triggering any action.
  if (dimmed_) {
    dimmed_ = false;
    return UiCommand::NONE;
  }

  if (screen_ == ScreenId::CALIBRATE) {
    return UiCommand::NONE;
  }

  if (x < 0 || x >= SCREEN_W || y < 0 || y >= SCREEN_H) {
    return UiCommand::NONE;
  }

  UiButton buttons[kMaxUiButtons];
  const size_t count = getActiveButtons(fsm, buttons, kMaxUiButtons);
  for (size_t i = 0; i < count; ++i) {
    const UiButton& btn = buttons[i];
    if (!containsPoint(btn.bounds, x, y)) {
      continue;
    }

    if (screen_ == ScreenId::MAIN) {
      if (btn.cmd == UiCommand::ENTER_CONFIG) {
        screen_ = ScreenId::CONFIG;
        configPage_ = 0;
      }
      return btn.cmd;
    }

    // ScreenId::CONFIG
    if (btn.cmd == UiCommand::NONE) {
      if (btn.param == kParamPagePrev && configPage_ > 0) {
        --configPage_;
      } else if (btn.param == kParamPageNext && (configPage_ + 1) < CONFIG_PAGE_COUNT) {
        ++configPage_;
      }
      return UiCommand::NONE;
    }

    if (btn.cmd == UiCommand::CONFIG_CHANGED) {
      applyConfigAdjustment(btn.param, workingCfg);
      return UiCommand::CONFIG_CHANGED;
    }

    if (btn.cmd == UiCommand::SAVE_AND_EXIT_CONFIG) {
      screen_ = ScreenId::MAIN;
      configPage_ = 0;
      return UiCommand::SAVE_AND_EXIT_CONFIG;
    }

    if (btn.cmd == UiCommand::START_CALIBRATE) {
      screen_ = ScreenId::CALIBRATE;
      return UiCommand::START_CALIBRATE;
    }

    if (btn.cmd == UiCommand::FACTORY_RESET) {
      workingCfg = defaultConfig();
      return UiCommand::FACTORY_RESET;
    }

    return btn.cmd;
  }

  return UiCommand::NONE;
}

void UiController::onCalibrationComplete(uint32_t nowMs) {
  screen_ = ScreenId::MAIN;
  configPage_ = 0;
  dimmed_ = false;
  lastActivityMs_ = nowMs;
  activityInit_ = true;
}

size_t UiController::getActiveButtons(const FsmSnapshot& fsm, UiButton* outBuf,
                                      size_t maxBuf) const {
  if (outBuf == nullptr || maxBuf == 0 || screen_ == ScreenId::CALIBRATE) {
    return 0;
  }

  size_t count = 0;
  if (screen_ == ScreenId::MAIN) {
    switch (fsm.state) {
      case RefillerState::IDLE:
        appendButton(outBuf, maxBuf, count,
                     UiButton{Rect{10, 156, 146, 74}, "ENCHER AGORA",
                              UiCommand::MANUAL_FILL, kParamNone});
        appendButton(outBuf, maxBuf, count,
                     UiButton{Rect{164, 156, 146, 74}, "PAUSAR",
                              UiCommand::PAUSE_OR_STOP, kParamNone});
        break;
      case RefillerState::FILLING:
        appendButton(outBuf, maxBuf, count,
                     UiButton{Rect{10, 156, 300, 74}, "PARAR",
                              UiCommand::PAUSE_OR_STOP, kParamNone});
        break;
      case RefillerState::PAUSED:
        appendButton(outBuf, maxBuf, count,
                     UiButton{Rect{164, 156, 146, 74}, "RETOMAR",
                              UiCommand::RESUME, kParamNone});
        break;
      case RefillerState::FAULT_TIMEOUT:
      case RefillerState::FAULT_SENSOR:
        appendButton(outBuf, maxBuf, count,
                     UiButton{Rect{10, 156, 300, 74}, "RESETAR ERRO",
                              UiCommand::RESET_FAULT, kParamNone});
        break;
    }
    appendButton(outBuf, maxBuf, count,
                 UiButton{Rect{246, 4, 70, kBtnHeight}, "CFG",
                          UiCommand::ENTER_CONFIG, kParamNone});
    return count;
  }

  // ScreenId::CONFIG (3 pages)
  switch (configPage_) {
    case 0:
      appendStepPair(outBuf, maxBuf, count, kRow1Y,
                     kParamTimeoutAutoDec, kParamTimeoutAutoInc);
      appendStepPair(outBuf, maxBuf, count, kRow2Y,
                     kParamTimeoutManualDec, kParamTimeoutManualInc);
      appendStepPair(outBuf, maxBuf, count, kRow3Y,
                     kParamPumpDutyDec, kParamPumpDutyInc);
      break;
    case 1:
      appendButton(outBuf, maxBuf, count,
                   UiButton{Rect{kMinusX, kRow1Y, kWideRightW, kBtnHeight}, "ALTERNAR",
                            UiCommand::CONFIG_CHANGED, kParamToggleDriver});
      appendStepPair(outBuf, maxBuf, count, kRow2Y,
                     kParamDebounceDec, kParamDebounceInc);
      appendStepPair(outBuf, maxBuf, count, kRow3Y,
                     kParamCooldownDec, kParamCooldownInc);
      break;
    case 2:
    default:
      appendButton(outBuf, maxBuf, count,
                   UiButton{Rect{kMinusX, kRow1Y, kWideRightW, kBtnHeight}, "ALTERNAR",
                            UiCommand::CONFIG_CHANGED, kParamCycleScreenDim});
      appendButton(outBuf, maxBuf, count,
                   UiButton{Rect{8, kRow2Y, 148, kBtnHeight}, "TESTAR 2S",
                            UiCommand::TEST_PUMP_2S, kParamNone});
      appendButton(outBuf, maxBuf, count,
                   UiButton{Rect{164, kRow2Y, 148, kBtnHeight}, "CALIBRAR",
                            UiCommand::START_CALIBRATE, kParamNone});
      appendButton(outBuf, maxBuf, count,
                   UiButton{Rect{8, kRow3Y, 304, kBtnHeight}, "PADRAO",
                            UiCommand::FACTORY_RESET, kParamNone});
      break;
  }

  appendConfigBottomBar(outBuf, maxBuf, count);
  return count;
}
