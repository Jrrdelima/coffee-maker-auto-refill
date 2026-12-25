#include <Arduino.h>

#include "config.h"
#include "display_cyd.h"
#include "hw_driver.h"
#include "refiller_fsm.h"
#include "storage_nvs.h"
#include "ui_model.h"

namespace {

constexpr uint32_t kLoopDelayMs = 5u;

RefillerConfig g_activeCfg = defaultConfig();
RefillerConfig g_workingCfg = defaultConfig();
RefillerConfig g_fsmCfg = defaultConfig();
RefillerFsm g_fsm(g_activeCfg);
UiController g_ui(g_activeCfg, true);
bool g_forceRedraw = true;
uint8_t g_lastBacklightPct = 255u;

void applyBacklightIfChanged(uint8_t targetPct) {
  if (targetPct != g_lastBacklightPct) {
    hwSetBacklight(targetPct);
    g_lastBacklightPct = targetPct;
  }
}

void runSafeCalibration() {
  const uint32_t startMs = millis();
  // Ensure even TEST_2S (allowed while configHold is already true) is stopped.
  if (g_fsm.snapshot().pumpOn) {
    g_fsm.requestPauseOrStop(startMs);
  }
  g_fsm.setConfigHold(true, startMs);
  g_fsmCfg = g_activeCfg;
  g_fsm.updateConfig(g_fsmCfg);
  hwApplyPump(false, 0u, g_fsmCfg.driverActiveHigh);
  applyBacklightIfChanged(100u);

  hwSetWatchdogEnabled(false);
  const TouchCalibration newCal = displayRunCalibration();
  hwSetWatchdogEnabled(true);

  if (newCal.valid) {
    saveTouchCalNvs(newCal);
  }

  const uint32_t nowMs = millis();
  g_workingCfg = g_activeCfg;
  g_ui.onCalibrationComplete(nowMs);
  g_fsm.setConfigHold(false, nowMs);
  g_forceRedraw = true;
}

void handleUiCommand(UiCommand cmd, uint32_t nowMs) {
  switch (cmd) {
    case UiCommand::MANUAL_FILL:
      g_fsm.requestManualFill(nowMs);
      break;
    case UiCommand::PAUSE_OR_STOP:
      g_fsm.requestPauseOrStop(nowMs);
      break;
    case UiCommand::RESUME:
      g_fsm.requestResume(nowMs);
      break;
    case UiCommand::RESET_FAULT:
      g_fsm.requestResetFault(nowMs);
      break;
    case UiCommand::ENTER_CONFIG:
      g_workingCfg = g_activeCfg;
      g_fsm.setConfigHold(true, nowMs);
      g_forceRedraw = true;
      break;
    case UiCommand::SAVE_AND_EXIT_CONFIG:
      g_workingCfg = clampConfig(g_workingCfg);
      g_activeCfg = g_workingCfg;
      g_fsmCfg = g_activeCfg;
      saveConfigNvs(g_activeCfg);
      g_fsm.updateConfig(g_fsmCfg);
      g_fsm.setConfigHold(false, nowMs);
      g_forceRedraw = true;
      break;
    case UiCommand::TEST_PUMP_2S: {
      const FsmSnapshot snap = g_fsm.snapshot();
      const bool canTest = (snap.state == RefillerState::IDLE ||
                            snap.state == RefillerState::PAUSED) &&
                           snap.highFloatClosed;
      if (canTest) {
        g_fsmCfg = clampConfig(g_workingCfg);
        g_fsm.updateConfig(g_fsmCfg);
        g_fsm.requestPumpTest2s(nowMs);
      }
      break;
    }
    case UiCommand::START_CALIBRATE:
      runSafeCalibration();
      break;
    case UiCommand::FACTORY_RESET:
      if (g_fsm.snapshot().pumpOn) {
        g_fsm.requestPauseOrStop(nowMs);
        hwApplyPump(false, 0u, g_fsmCfg.driverActiveHigh);
      }
      g_workingCfg = defaultConfig();
      g_activeCfg = g_workingCfg;
      g_fsmCfg = g_activeCfg;
      saveConfigNvs(g_activeCfg);
      g_fsm.updateConfig(g_fsmCfg);
      hwApplyPump(false, 0u, g_fsmCfg.driverActiveHigh);
      g_forceRedraw = true;
      break;
    case UiCommand::CONFIG_CHANGED:
    case UiCommand::NONE:
    default:
      break;
  }
}

const RefillerConfig& currentUiConfig() {
  return (g_ui.currentScreen() == ScreenId::CONFIG) ? g_workingCfg : g_activeCfg;
}

}  // namespace

void setup() {
  Serial.begin(115200);

  g_activeCfg = loadConfigNvs();
  g_workingCfg = g_activeCfg;
  g_fsmCfg = g_activeCfg;

  const TouchCalibration cal = loadTouchCalNvs();
  hwInit(g_activeCfg);
  g_lastBacklightPct = 100u;

  displayInit(cal);
  g_fsm.updateConfig(g_fsmCfg);
  g_ui = UiController(g_activeCfg, cal.valid);

  if (g_ui.currentScreen() == ScreenId::CALIBRATE) {
    runSafeCalibration();
  }

  g_forceRedraw = true;
}

void loop() {
  const uint32_t nowMs = millis();
  const SensorInput sensors = hwReadSensors();
  g_fsm.tick(sensors, nowMs);

  FsmSnapshot snap = g_fsm.snapshot();
  hwApplyPump(snap.pumpOn, snap.activeDutyPct, g_fsmCfg.driverActiveHigh);

  g_ui.tick(snap, currentUiConfig(), nowMs);
  applyBacklightIfChanged(g_ui.backlightPct());

  int16_t tx = 0;
  int16_t ty = 0;
  if (displayReadTouch(tx, ty)) {
    const uint32_t touchNowMs = millis();
    const UiCommand cmd = g_ui.onTouch(tx, ty, snap, g_workingCfg, touchNowMs);
    handleUiCommand(cmd, touchNowMs);

    const uint32_t postNowMs = millis();
    snap = g_fsm.snapshot();
    hwApplyPump(snap.pumpOn, snap.activeDutyPct, g_fsmCfg.driverActiveHigh);

    g_ui.tick(snap, currentUiConfig(), postNowMs);
    applyBacklightIfChanged(g_ui.backlightPct());
  }

  displayRender(g_ui, snap, currentUiConfig(), g_forceRedraw);
  g_forceRedraw = false;

  hwFeedWatchdog();
  delay(kLoopDelayMs);
}
