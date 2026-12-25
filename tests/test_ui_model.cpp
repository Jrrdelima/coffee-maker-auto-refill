#include <cassert>
#include <cstring>
#include <iostream>

#include "config.h"
#include "refiller_fsm.h"
#include "ui_model.h"

namespace {

constexpr size_t kMaxButtons = 16;

FsmSnapshot makeSnapshot(RefillerState state) {
  FsmSnapshot snap{};
  snap.state = state;
  snap.fillOrigin = (state == RefillerState::FILLING) ? FillOrigin::AUTO : FillOrigin::NONE;
  snap.pumpOn = (state == RefillerState::FILLING);
  snap.activeDutyPct = snap.pumpOn ? 80 : 0;
  snap.fillElapsedMs = 0;
  snap.activeTimeoutMs = snap.pumpOn ? 60000u : 0u;
  snap.lowFloatClosed = false;
  snap.highFloatClosed = true;
  snap.configHold = false;
  return snap;
}

bool rectsOverlap(const Rect& a, const Rect& b) {
  const int32_t ax2 = static_cast<int32_t>(a.x) + a.w;
  const int32_t ay2 = static_cast<int32_t>(a.y) + a.h;
  const int32_t bx2 = static_cast<int32_t>(b.x) + b.w;
  const int32_t by2 = static_cast<int32_t>(b.y) + b.h;
  return (a.x < bx2) && (ax2 > b.x) && (a.y < by2) && (ay2 > b.y);
}

int16_t centerX(const Rect& r) {
  return static_cast<int16_t>(r.x + r.w / 2);
}

int16_t centerY(const Rect& r) {
  return static_cast<int16_t>(r.y + r.h / 2);
}

void assertValidLayout(const UiButton* buttons, size_t count) {
  assert(count > 0);
  for (size_t i = 0; i < count; ++i) {
    const Rect& r = buttons[i].bounds;
    assert(buttons[i].label != nullptr);
    assert(r.x >= 0);
    assert(r.y >= 0);
    assert(r.w > 0);
    assert(r.h >= 48);
    assert(r.x + r.w <= SCREEN_W);
    assert(r.y + r.h <= SCREEN_H);
    for (size_t j = i + 1; j < count; ++j) {
      assert(!rectsOverlap(r, buttons[j].bounds));
    }
  }
}

const UiButton* findByLabel(const UiButton* buttons, size_t count, const char* label) {
  for (size_t i = 0; i < count; ++i) {
    if (buttons[i].label != nullptr && std::strcmp(buttons[i].label, label) == 0) {
      return &buttons[i];
    }
  }
  return nullptr;
}

const UiButton* findByCommand(const UiButton* buttons, size_t count, UiCommand cmd) {
  for (size_t i = 0; i < count; ++i) {
    if (buttons[i].cmd == cmd) {
      return &buttons[i];
    }
  }
  return nullptr;
}

UiCommand tapButton(UiController& ui, const UiButton& btn, const FsmSnapshot& fsm,
                    RefillerConfig& cfg, uint32_t nowMs) {
  return ui.onTouch(centerX(btn.bounds), centerY(btn.bounds), fsm, cfg, nowMs);
}

void testFirstBootAndCalibration() {
  RefillerConfig cfg = defaultConfig();
  FsmSnapshot idle = makeSnapshot(RefillerState::IDLE);

  UiController uncal(cfg, false);
  assert(uncal.currentScreen() == ScreenId::CALIBRATE);
  assert(!uncal.isDimmed());
  assert(uncal.backlightPct() == 100);

  UiButton buttons[kMaxButtons];
  assert(uncal.getActiveButtons(idle, buttons, kMaxButtons) == 0);
  assert(uncal.onTouch(160, 120, idle, cfg, 100) == UiCommand::NONE);

  // Não deve escurecer durante a calibração mesmo após longo período
  uncal.tick(idle, cfg, 0);
  uncal.tick(idle, cfg, 120000u);
  assert(!uncal.isDimmed());
  assert(uncal.backlightPct() == 100);

  uncal.onCalibrationComplete(125000u);
  assert(uncal.currentScreen() == ScreenId::MAIN);
  assert(!uncal.isDimmed());
  assert(uncal.backlightPct() == 100);

  UiController cal(cfg, true);
  assert(cal.currentScreen() == ScreenId::MAIN);
  assert(cal.configPage() == 0);
  assert(!cal.isDimmed());
  assert(cal.backlightPct() == 100);
}

void testGeometryAllScreensAndPages() {
  RefillerConfig cfg = defaultConfig();
  UiController ui(cfg, true);
  UiButton buttons[kMaxButtons];

  // Proteção contra buffer nulo / zero / truncado
  FsmSnapshot idle = makeSnapshot(RefillerState::IDLE);
  assert(ui.getActiveButtons(idle, nullptr, kMaxButtons) == 0);
  assert(ui.getActiveButtons(idle, buttons, 0) == 0);
  assert(ui.getActiveButtons(idle, buttons, 1) == 1);

  // Geometria da tela MAIN em todos os 5 estados da FSM
  const RefillerState states[] = {
      RefillerState::IDLE,
      RefillerState::FILLING,
      RefillerState::PAUSED,
      RefillerState::FAULT_TIMEOUT,
      RefillerState::FAULT_SENSOR,
  };
  for (size_t i = 0; i < sizeof(states) / sizeof(states[0]); ++i) {
    FsmSnapshot snap = makeSnapshot(states[i]);
    size_t count = ui.getActiveButtons(snap, buttons, kMaxButtons);
    assertValidLayout(buttons, count);
    const UiButton* cfgBtn = findByLabel(buttons, count, "CFG");
    assert(cfgBtn != nullptr);
    assert(cfgBtn->bounds.h >= 48);
  }

  // Entrar em CONFIG e validar geometria das 3 páginas (0, 1, 2)
  size_t idleCount = ui.getActiveButtons(idle, buttons, kMaxButtons);
  const UiButton* cfgBtn = findByLabel(buttons, idleCount, "CFG");
  assert(cfgBtn != nullptr);
  assert(tapButton(ui, *cfgBtn, idle, cfg, 1000u) == UiCommand::ENTER_CONFIG);
  assert(ui.currentScreen() == ScreenId::CONFIG);
  assert(ui.configPage() == 0);

  for (uint8_t page = 0; page < 3; ++page) {
    assert(ui.configPage() == page);
    size_t count = ui.getActiveButtons(idle, buttons, kMaxButtons);
    assertValidLayout(buttons, count);
    assert(findByLabel(buttons, count, "< ANT") != nullptr);
    assert(findByLabel(buttons, count, "PROX >") != nullptr);
    assert(findByLabel(buttons, count, "SALVAR") != nullptr);
    if (page < 2) {
      const UiButton* nextBtn = findByLabel(buttons, count, "PROX >");
      assert(tapButton(ui, *nextBtn, idle, cfg, 2000u + page * 100u) == UiCommand::NONE);
    }
  }
}

void testMainScreenDispatch() {
  RefillerConfig cfg = defaultConfig();
  UiController ui(cfg, true);
  UiButton buttons[kMaxButtons];

  // IDLE: primário = MANUAL_FILL, secundário = PAUSE_OR_STOP, CFG = ENTER_CONFIG
  FsmSnapshot idle = makeSnapshot(RefillerState::IDLE);
  size_t count = ui.getActiveButtons(idle, buttons, kMaxButtons);
  const UiButton* primary = findByCommand(buttons, count, UiCommand::MANUAL_FILL);
  const UiButton* secondary = findByCommand(buttons, count, UiCommand::PAUSE_OR_STOP);
  const UiButton* cfgBtn = findByCommand(buttons, count, UiCommand::ENTER_CONFIG);
  assert(primary != nullptr);
  assert(secondary != nullptr);
  assert(cfgBtn != nullptr);
  assert(primary->bounds.x < secondary->bounds.x);
  assert(tapButton(ui, *primary, idle, cfg, 100u) == UiCommand::MANUAL_FILL);
  assert(tapButton(ui, *secondary, idle, cfg, 200u) == UiCommand::PAUSE_OR_STOP);

  // Bordas do retângulo: inferior inclusiva, superior exclusiva
  assert(ui.onTouch(primary->bounds.x, primary->bounds.y, idle, cfg, 210u) ==
         UiCommand::MANUAL_FILL);
  assert(ui.onTouch(static_cast<int16_t>(primary->bounds.x + primary->bounds.w),
                    primary->bounds.y, idle, cfg, 220u) == UiCommand::NONE);
  assert(ui.onTouch(primary->bounds.x,
                    static_cast<int16_t>(primary->bounds.y + primary->bounds.h),
                    idle, cfg, 230u) == UiCommand::NONE);
  assert(ui.onTouch(-5, -5, idle, cfg, 240u) == UiCommand::NONE);
  assert(ui.onTouch(SCREEN_W + 10, SCREEN_H + 10, idle, cfg, 250u) == UiCommand::NONE);

  // FILLING: primário = PAUSE_OR_STOP
  FsmSnapshot filling = makeSnapshot(RefillerState::FILLING);
  count = ui.getActiveButtons(filling, buttons, kMaxButtons);
  const UiButton* stopBtn = findByCommand(buttons, count, UiCommand::PAUSE_OR_STOP);
  assert(stopBtn != nullptr);
  assert(tapButton(ui, *stopBtn, filling, cfg, 300u) == UiCommand::PAUSE_OR_STOP);

  // PAUSED: botão secundário (lado direito) = RESUME
  FsmSnapshot paused = makeSnapshot(RefillerState::PAUSED);
  count = ui.getActiveButtons(paused, buttons, kMaxButtons);
  const UiButton* resumeBtn = findByCommand(buttons, count, UiCommand::RESUME);
  assert(resumeBtn != nullptr);
  assert(resumeBtn->bounds.x > SCREEN_W / 2);
  assert(tapButton(ui, *resumeBtn, paused, cfg, 400u) == UiCommand::RESUME);

  // FAULT_TIMEOUT e FAULT_SENSOR: botão RESETAR ERRO = RESET_FAULT
  const RefillerState faults[] = {RefillerState::FAULT_TIMEOUT, RefillerState::FAULT_SENSOR};
  for (size_t i = 0; i < 2; ++i) {
    FsmSnapshot fault = makeSnapshot(faults[i]);
    count = ui.getActiveButtons(fault, buttons, kMaxButtons);
    const UiButton* resetBtn = findByLabel(buttons, count, "RESETAR ERRO");
    assert(resetBtn != nullptr);
    assert(tapButton(ui, *resetBtn, fault, cfg, 500u + static_cast<uint32_t>(i) * 10u) ==
           UiCommand::RESET_FAULT);
  }

  // CFG leva para ScreenId::CONFIG
  count = ui.getActiveButtons(idle, buttons, kMaxButtons);
  cfgBtn = findByLabel(buttons, count, "CFG");
  assert(cfgBtn != nullptr);
  assert(tapButton(ui, *cfgBtn, idle, cfg, 600u) == UiCommand::ENTER_CONFIG);
  assert(ui.currentScreen() == ScreenId::CONFIG);
  assert(ui.configPage() == 0);
}

void testBacklightDimAndSafeFirstTouchWake() {
  RefillerConfig cfg = defaultConfig();
  cfg.screenDimSec = 30;
  FsmSnapshot idle = makeSnapshot(RefillerState::IDLE);
  UiController ui(cfg, true);

  ui.tick(idle, cfg, 1000u);
  assert(!ui.isDimmed());
  assert(ui.backlightPct() == 100);

  ui.tick(idle, cfg, 30999u);
  assert(!ui.isDimmed());
  assert(ui.backlightPct() == 100);

  ui.tick(idle, cfg, 31000u);
  assert(ui.isDimmed());
  assert(ui.backlightPct() == 15);

  UiButton buttons[kMaxButtons];
  size_t count = ui.getActiveButtons(idle, buttons, kMaxButtons);
  const UiButton* fillBtn = findByLabel(buttons, count, "ENCHER AGORA");
  assert(fillBtn != nullptr);

  // Review Focus #3: primeiro toque só acorda o backlight e engole o comando
  assert(tapButton(ui, *fillBtn, idle, cfg, 32000u) == UiCommand::NONE);
  assert(!ui.isDimmed());
  assert(ui.backlightPct() == 100);

  // Somente o segundo toque dispara MANUAL_FILL
  assert(tapButton(ui, *fillBtn, idle, cfg, 32200u) == UiCommand::MANUAL_FILL);

  // Primeiro toque também é engolido na tela CONFIG sem alterar workingCfg
  const UiButton* cfgBtn = findByLabel(buttons, count, "CFG");
  assert(cfgBtn != nullptr);
  assert(tapButton(ui, *cfgBtn, idle, cfg, 33000u) == UiCommand::ENTER_CONFIG);
  ui.tick(idle, cfg, 63000u);
  assert(ui.isDimmed());
  size_t cfgCount = ui.getActiveButtons(idle, buttons, kMaxButtons);
  const UiButton* firstPlus = findByLabel(buttons, cfgCount, "+");
  assert(firstPlus != nullptr);
  uint16_t beforeTimeout = cfg.timeoutAutoSec;
  assert(tapButton(ui, *firstPlus, idle, cfg, 63500u) == UiCommand::NONE);
  assert(!ui.isDimmed());
  assert(cfg.timeoutAutoSec == beforeTimeout);

  // Escurecimento funciona em PAUSED
  FsmSnapshot paused = makeSnapshot(RefillerState::PAUSED);
  ui.tick(paused, cfg, 93500u);
  assert(ui.isDimmed());
  assert(ui.backlightPct() == 15);
}

void testAutoWakeAndAlwaysOnAndInvalidDim() {
  RefillerConfig cfg = defaultConfig();
  cfg.screenDimSec = 30;
  FsmSnapshot idle = makeSnapshot(RefillerState::IDLE);
  FsmSnapshot filling = makeSnapshot(RefillerState::FILLING);
  FsmSnapshot faultTimeout = makeSnapshot(RefillerState::FAULT_TIMEOUT);
  FsmSnapshot faultSensor = makeSnapshot(RefillerState::FAULT_SENSOR);

  UiController ui(cfg, true);
  ui.tick(idle, cfg, 0u);
  ui.tick(idle, cfg, 30000u);
  assert(ui.isDimmed());

  // Auto-despertar ao entrar em FILLING
  ui.tick(filling, cfg, 30100u);
  assert(!ui.isDimmed());
  assert(ui.backlightPct() == 100);
  ui.tick(filling, cfg, 100000u);
  assert(!ui.isDimmed());

  // Retornar para IDLE mantém contagem a partir do último tick ativo (100000u)
  ui.tick(idle, cfg, 100100u);
  ui.tick(idle, cfg, 129999u);
  assert(!ui.isDimmed());
  ui.tick(idle, cfg, 130000u);
  assert(ui.isDimmed());

  // Auto-despertar em FAULT_TIMEOUT e FAULT_SENSOR
  ui.tick(faultTimeout, cfg, 130200u);
  assert(!ui.isDimmed());
  assert(ui.backlightPct() == 100);
  ui.tick(idle, cfg, 131000u);
  ui.tick(idle, cfg, 161000u);
  assert(ui.isDimmed());
  ui.tick(faultSensor, cfg, 161100u);
  assert(!ui.isDimmed());
  assert(ui.backlightPct() == 100);

  // screenDimSec == 0 ("Sempre ON"): acorda se estava escurecido e nunca escurece
  ui.tick(idle, cfg, 162000u);
  ui.tick(idle, cfg, 192000u);
  assert(ui.isDimmed());
  cfg.screenDimSec = 0;
  ui.tick(idle, cfg, 192100u);
  assert(!ui.isDimmed());
  ui.tick(idle, cfg, 1000000u);
  assert(!ui.isDimmed());
  assert(ui.backlightPct() == 100);

  // Valor inválido de screenDimSec é normalizado via clampConfig (60s)
  cfg.screenDimSec = 45;
  UiController uiInvalid(cfg, true);
  uiInvalid.tick(idle, cfg, 0u);
  uiInvalid.tick(idle, cfg, 59999u);
  assert(!uiInvalid.isDimmed());
  uiInvalid.tick(idle, cfg, 60000u);
  assert(uiInvalid.isDimmed());
}

void testMillisRollover() {
  RefillerConfig cfg = defaultConfig();
  cfg.screenDimSec = 30;
  FsmSnapshot idle = makeSnapshot(RefillerState::IDLE);
  UiController ui(cfg, true);

  // Review Focus #2: inatividade atravessando 0xFFFFFFFFu -> 0
  const uint32_t start = 0xFFFFD8F0u;  // 10000 ms antes do rollover
  ui.tick(idle, cfg, start);
  assert(!ui.isDimmed());

  ui.tick(idle, cfg, 0xFFFFFFFFu);  // 9999 ms decorridos
  assert(!ui.isDimmed());

  ui.tick(idle, cfg, 19999u);  // 29999 ms decorridos
  assert(!ui.isDimmed());

  ui.tick(idle, cfg, 20000u);  // 30000 ms decorridos exatos
  assert(ui.isDimmed());
  assert(ui.backlightPct() == 15);

  // Toque próximo ao wrap desperta e nova contagem também atravessa rollover
  ui.onTouch(160, 120, idle, cfg, 0xFFFFFFF0u);
  assert(!ui.isDimmed());
  ui.tick(idle, cfg, 29983u);  // 29999 ms desde 0xFFFFFFF0u
  assert(!ui.isDimmed());
  ui.tick(idle, cfg, 29984u);  // 30000 ms desde 0xFFFFFFF0u
  assert(ui.isDimmed());
}

void testConfigNavigationEditingAndActions() {
  RefillerConfig cfg = defaultConfig();
  FsmSnapshot idle = makeSnapshot(RefillerState::IDLE);
  UiController ui(cfg, true);
  UiButton buttons[kMaxButtons];

  // Entrar em CONFIG
  size_t count = ui.getActiveButtons(idle, buttons, kMaxButtons);
  const UiButton* cfgBtn = findByLabel(buttons, count, "CFG");
  assert(cfgBtn != nullptr);
  assert(tapButton(ui, *cfgBtn, idle, cfg, 100u) == UiCommand::ENTER_CONFIG);
  assert(ui.currentScreen() == ScreenId::CONFIG);
  assert(ui.configPage() == 0);

  // --- Página 0: Timeout Auto, Timeout Manual, Potência PWM ---
  count = ui.getActiveButtons(idle, buttons, kMaxButtons);
  // Coletar os 3 pares (-, +) em ordem de linha (y crescente)
  const UiButton* minus[3] = {nullptr, nullptr, nullptr};
  const UiButton* plus[3] = {nullptr, nullptr, nullptr};
  size_t mIdx = 0;
  size_t pIdx = 0;
  for (size_t i = 0; i < count; ++i) {
    if (std::strcmp(buttons[i].label, "-") == 0 && mIdx < 3) {
      minus[mIdx++] = &buttons[i];
    } else if (std::strcmp(buttons[i].label, "+") == 0 && pIdx < 3) {
      plus[pIdx++] = &buttons[i];
    }
  }
  assert(mIdx == 3 && pIdx == 3);

  assert(tapButton(ui, *plus[0], idle, cfg, 200u) == UiCommand::CONFIG_CHANGED);
  assert(cfg.timeoutAutoSec == 65);
  assert(tapButton(ui, *minus[0], idle, cfg, 210u) == UiCommand::CONFIG_CHANGED);
  assert(cfg.timeoutAutoSec == 60);

  assert(tapButton(ui, *minus[1], idle, cfg, 220u) == UiCommand::CONFIG_CHANGED);
  assert(cfg.timeoutManualSec == 15);
  assert(tapButton(ui, *plus[1], idle, cfg, 230u) == UiCommand::CONFIG_CHANGED);
  assert(cfg.timeoutManualSec == 20);

  assert(tapButton(ui, *plus[2], idle, cfg, 240u) == UiCommand::CONFIG_CHANGED);
  assert(cfg.pumpDutyPct == 85);
  assert(tapButton(ui, *minus[2], idle, cfg, 250u) == UiCommand::CONFIG_CHANGED);
  assert(cfg.pumpDutyPct == 80);

  // < ANT na página 0 mantém página 0
  const UiButton* prevBtn = findByLabel(buttons, count, "< ANT");
  const UiButton* nextBtn = findByLabel(buttons, count, "PROX >");
  assert(prevBtn != nullptr && nextBtn != nullptr);
  assert(tapButton(ui, *prevBtn, idle, cfg, 260u) == UiCommand::NONE);
  assert(ui.configPage() == 0);

  // Avançar para página 1
  assert(tapButton(ui, *nextBtn, idle, cfg, 270u) == UiCommand::NONE);
  assert(ui.configPage() == 1);

  // --- Página 1: Tipo Driver (toggle), Debounce Início, Cooldown ---
  count = ui.getActiveButtons(idle, buttons, kMaxButtons);
  const UiButton* toggleBtn = findByLabel(buttons, count, "ALTERNAR");
  assert(toggleBtn != nullptr);
  assert(tapButton(ui, *toggleBtn, idle, cfg, 300u) == UiCommand::CONFIG_CHANGED);
  assert(cfg.driverActiveHigh == false);
  assert(tapButton(ui, *toggleBtn, idle, cfg, 310u) == UiCommand::CONFIG_CHANGED);
  assert(cfg.driverActiveHigh == true);

  mIdx = 0;
  pIdx = 0;
  for (size_t i = 0; i < count; ++i) {
    if (std::strcmp(buttons[i].label, "-") == 0 && mIdx < 2) {
      minus[mIdx++] = &buttons[i];
    } else if (std::strcmp(buttons[i].label, "+") == 0 && pIdx < 2) {
      plus[pIdx++] = &buttons[i];
    }
  }
  assert(mIdx == 2 && pIdx == 2);

  assert(tapButton(ui, *plus[0], idle, cfg, 320u) == UiCommand::CONFIG_CHANGED);
  assert(cfg.debounceStartTenths == 20);
  assert(tapButton(ui, *minus[0], idle, cfg, 330u) == UiCommand::CONFIG_CHANGED);
  assert(cfg.debounceStartTenths == 15);

  assert(tapButton(ui, *plus[1], idle, cfg, 340u) == UiCommand::CONFIG_CHANGED);
  assert(cfg.cooldownSec == 15);
  assert(tapButton(ui, *minus[1], idle, cfg, 350u) == UiCommand::CONFIG_CHANGED);
  assert(cfg.cooldownSec == 10);

  // Voltar para página 0 e retornar para página 1 e página 2
  prevBtn = findByLabel(buttons, count, "< ANT");
  assert(tapButton(ui, *prevBtn, idle, cfg, 360u) == UiCommand::NONE);
  assert(ui.configPage() == 0);
  count = ui.getActiveButtons(idle, buttons, kMaxButtons);
  nextBtn = findByLabel(buttons, count, "PROX >");
  assert(tapButton(ui, *nextBtn, idle, cfg, 370u) == UiCommand::NONE);
  assert(ui.configPage() == 1);
  count = ui.getActiveButtons(idle, buttons, kMaxButtons);
  nextBtn = findByLabel(buttons, count, "PROX >");
  assert(tapButton(ui, *nextBtn, idle, cfg, 380u) == UiCommand::NONE);
  assert(ui.configPage() == 2);

  // --- Página 2: Descanso Tela + TESTAR 2S + CALIBRAR + PADRAO ---
  count = ui.getActiveButtons(idle, buttons, kMaxButtons);
  const UiButton* cycleBtn = findByLabel(buttons, count, "ALTERNAR");
  const UiButton* testBtn = findByLabel(buttons, count, "TESTAR 2S");
  const UiButton* calBtn = findByLabel(buttons, count, "CALIBRAR");
  const UiButton* resetBtn = findByLabel(buttons, count, "PADRAO");
  const UiButton* saveBtn = findByLabel(buttons, count, "SALVAR");
  nextBtn = findByLabel(buttons, count, "PROX >");
  assert(cycleBtn && testBtn && calBtn && resetBtn && saveBtn && nextBtn);

  // PROX > na página 2 permanece na página 2
  assert(tapButton(ui, *nextBtn, idle, cfg, 400u) == UiCommand::NONE);
  assert(ui.configPage() == 2);

  // Ciclo Descanso Tela: 60 -> 120 -> 0 -> 30 -> 60
  assert(tapButton(ui, *cycleBtn, idle, cfg, 410u) == UiCommand::CONFIG_CHANGED);
  assert(cfg.screenDimSec == 120);
  assert(tapButton(ui, *cycleBtn, idle, cfg, 420u) == UiCommand::CONFIG_CHANGED);
  assert(cfg.screenDimSec == 0);
  assert(tapButton(ui, *cycleBtn, idle, cfg, 430u) == UiCommand::CONFIG_CHANGED);
  assert(cfg.screenDimSec == 30);
  assert(tapButton(ui, *cycleBtn, idle, cfg, 440u) == UiCommand::CONFIG_CHANGED);
  assert(cfg.screenDimSec == 60);

  // Testar 2s permanece em CONFIG página 2
  assert(tapButton(ui, *testBtn, idle, cfg, 450u) == UiCommand::TEST_PUMP_2S);
  assert(ui.currentScreen() == ScreenId::CONFIG);
  assert(ui.configPage() == 2);

  // Padrão restaura defaultConfig()
  cfg.timeoutAutoSec = 150;
  cfg.pumpDutyPct = 55;
  cfg.driverActiveHigh = false;
  cfg.screenDimSec = 120;
  assert(tapButton(ui, *resetBtn, idle, cfg, 460u) == UiCommand::FACTORY_RESET);
  RefillerConfig def = defaultConfig();
  assert(cfg.timeoutAutoSec == def.timeoutAutoSec);
  assert(cfg.timeoutManualSec == def.timeoutManualSec);
  assert(cfg.pumpDutyPct == def.pumpDutyPct);
  assert(cfg.driverActiveHigh == def.driverActiveHigh);
  assert(cfg.debounceStartTenths == def.debounceStartTenths);
  assert(cfg.cooldownSec == def.cooldownSec);
  assert(cfg.screenDimSec == def.screenDimSec);

  // SALVAR sai para MAIN e reseta página para 0
  assert(tapButton(ui, *saveBtn, idle, cfg, 470u) == UiCommand::SAVE_AND_EXIT_CONFIG);
  assert(ui.currentScreen() == ScreenId::MAIN);
  assert(ui.configPage() == 0);

  // Entrar novamente, ir até página 2 e acionar CALIBRAR
  count = ui.getActiveButtons(idle, buttons, kMaxButtons);
  cfgBtn = findByLabel(buttons, count, "CFG");
  assert(tapButton(ui, *cfgBtn, idle, cfg, 480u) == UiCommand::ENTER_CONFIG);
  for (int i = 0; i < 2; ++i) {
    count = ui.getActiveButtons(idle, buttons, kMaxButtons);
    nextBtn = findByLabel(buttons, count, "PROX >");
    assert(tapButton(ui, *nextBtn, idle, cfg, 490u + static_cast<uint32_t>(i)) == UiCommand::NONE);
  }
  assert(ui.configPage() == 2);
  count = ui.getActiveButtons(idle, buttons, kMaxButtons);
  calBtn = findByLabel(buttons, count, "CALIBRAR");
  assert(tapButton(ui, *calBtn, idle, cfg, 500u) == UiCommand::START_CALIBRATE);
  assert(ui.currentScreen() == ScreenId::CALIBRATE);

  ui.onCalibrationComplete(510u);
  assert(ui.currentScreen() == ScreenId::MAIN);
  assert(ui.configPage() == 0);
}

}  // namespace

int main() {
  testFirstBootAndCalibration();
  testGeometryAllScreensAndPages();
  testMainScreenDispatch();
  testBacklightDimAndSafeFirstTouchWake();
  testAutoWakeAndAlwaysOnAndInvalidDim();
  testMillisRollover();
  testConfigNavigationEditingAndActions();
  std::cout << "test_ui_model OK\n";
  return 0;
}
