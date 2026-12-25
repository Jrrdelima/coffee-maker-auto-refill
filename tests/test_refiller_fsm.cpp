#include <cassert>
#include <cstdint>
#include <iostream>
#include "config.h"
#include "refiller_fsm.h"

namespace {

constexpr SensorInput kLowLow{true, true};
constexpr SensorInput kHighLow{false, true};
constexpr SensorInput kHighHigh{false, false};
constexpr SensorInput kLowHigh{true, false};

void startAutoFill(RefillerFsm& fsm, uint32_t startMs, uint32_t debounceMs = 1500) {
  fsm.tick(kLowLow, startMs);
  fsm.tick(kLowLow, startMs + debounceMs);
  FsmSnapshot snap = fsm.snapshot();
  assert(snap.state == RefillerState::FILLING);
  assert(snap.fillOrigin == FillOrigin::AUTO);
  assert(snap.pumpOn == true);
}

void testInitialFailSafe() {
  RefillerFsm fsm(defaultConfig());
  FsmSnapshot s = fsm.snapshot();
  assert(s.state == RefillerState::IDLE);
  assert(s.fillOrigin == FillOrigin::NONE);
  assert(s.pumpOn == false);
  assert(s.activeDutyPct == 0);
  assert(s.fillElapsedMs == 0);
  assert(s.activeTimeoutMs == 0);
  assert(s.lowFloatClosed == false);
  assert(s.highFloatClosed == false);
  assert(s.configHold == false);

  // Sem leitura prévia válida (boia superior assumida HIGH = segura), não parte.
  fsm.requestManualFill(100);
  assert(fsm.snapshot().state == RefillerState::IDLE);
  assert(fsm.snapshot().pumpOn == false);

  fsm.requestPumpTest2s(200);
  assert(fsm.snapshot().state == RefillerState::IDLE);
  assert(fsm.snapshot().pumpOn == false);
}

void testAutoCycleHysteresisAndCooldown() {
  RefillerFsm fsm(defaultConfig());

  // Debounce de início: 1500 ms contínuos em LOW+LOW.
  fsm.tick(kLowLow, 0);
  assert(fsm.snapshot().state == RefillerState::IDLE);
  fsm.tick(kLowLow, 1000);
  assert(fsm.snapshot().state == RefillerState::IDLE);
  // Marola interrompe debounce.
  fsm.tick(kHighHigh, 1100);
  fsm.tick(kLowLow, 1200);
  fsm.tick(kLowLow, 2699);
  assert(fsm.snapshot().state == RefillerState::IDLE);
  assert(fsm.snapshot().pumpOn == false);

  fsm.tick(kLowLow, 2700);
  FsmSnapshot s = fsm.snapshot();
  assert(s.state == RefillerState::FILLING);
  assert(s.fillOrigin == FillOrigin::AUTO);
  assert(s.pumpOn == true);
  assert(s.activeDutyPct == 80);
  assert(s.fillElapsedMs == 0);
  assert(s.activeTimeoutMs == 60000);
  assert(s.lowFloatClosed == true);
  assert(s.highFloatClosed == true);

  // Histerese: HIGH+LOW mantém FILLING.
  fsm.tick(kHighLow, 5000);
  s = fsm.snapshot();
  assert(s.state == RefillerState::FILLING);
  assert(s.pumpOn == true);
  assert(s.fillElapsedMs == 2300);

  // Bounce de HIGH+HIGH abaixo de 300 ms não desliga.
  fsm.tick(kHighHigh, 6000);
  fsm.tick(kHighHigh, 6200);
  assert(fsm.snapshot().state == RefillerState::FILLING);
  fsm.tick(kHighLow, 6250);
  fsm.tick(kHighHigh, 6300);
  fsm.tick(kHighHigh, 6599);
  assert(fsm.snapshot().state == RefillerState::FILLING);

  // HIGH+HIGH contínuo por 300 ms retorna a IDLE.
  fsm.tick(kHighHigh, 6600);
  s = fsm.snapshot();
  assert(s.state == RefillerState::IDLE);
  assert(s.fillOrigin == FillOrigin::NONE);
  assert(s.pumpOn == false);
  assert(s.activeDutyPct == 0);
  assert(s.fillElapsedMs == 0);
  assert(s.activeTimeoutMs == 0);

  // Cooldown de 10000 ms após parar em 6600 ms (expira em 16600 ms).
  fsm.tick(kLowLow, 7000);
  fsm.tick(kLowLow, 16599);
  assert(fsm.snapshot().state == RefillerState::IDLE);
  assert(fsm.snapshot().pumpOn == false);

  // Após cooldown expirar em 16600 ms, respeita novo debounce estável de 1500 ms.
  fsm.tick(kLowLow, 16600);
  fsm.tick(kLowLow, 18099);
  assert(fsm.snapshot().state == RefillerState::IDLE);
  fsm.tick(kLowLow, 18100);
  assert(fsm.snapshot().state == RefillerState::FILLING);
  assert(fsm.snapshot().fillOrigin == FillOrigin::AUTO);
  assert(fsm.snapshot().pumpOn == true);
}

void testPersistentPausedState() {
  // Pausa a partir de FILLING.
  RefillerFsm fsm(defaultConfig());
  startAutoFill(fsm, 0);
  fsm.requestPauseOrStop(2000);
  assert(fsm.snapshot().state == RefillerState::PAUSED);
  assert(fsm.snapshot().pumpOn == false);
  assert(fsm.snapshot().fillOrigin == FillOrigin::NONE);
  assert(fsm.snapshot().activeDutyPct == 0);

  // Permanece em PAUSED mesmo com LOW+LOW por 60000 ms.
  fsm.tick(kLowLow, 2000);
  fsm.tick(kLowLow, 30000);
  fsm.tick(kLowLow, 62000);
  assert(fsm.snapshot().state == RefillerState::PAUSED);
  assert(fsm.snapshot().pumpOn == false);

  // Enchimento manual também é ignorado em PAUSED.
  fsm.requestManualFill(62500);
  assert(fsm.snapshot().state == RefillerState::PAUSED);
  assert(fsm.snapshot().pumpOn == false);

  // Só sai com requestResume().
  fsm.requestResume(63000);
  assert(fsm.snapshot().state == RefillerState::IDLE);
  assert(fsm.snapshot().pumpOn == false);

  // Depois de retomar, exige debounce de início.
  fsm.tick(kLowLow, 63000);
  fsm.tick(kLowLow, 64499);
  assert(fsm.snapshot().state == RefillerState::IDLE);
  fsm.tick(kLowLow, 64500);
  assert(fsm.snapshot().state == RefillerState::FILLING);

  // Pausa a partir de IDLE.
  RefillerFsm fsm2(defaultConfig());
  fsm2.tick(kHighHigh, 0);
  fsm2.requestPauseOrStop(100);
  assert(fsm2.snapshot().state == RefillerState::PAUSED);
  fsm2.tick(kLowLow, 1000);
  fsm2.tick(kLowLow, 61000);
  assert(fsm2.snapshot().state == RefillerState::PAUSED);
  assert(fsm2.snapshot().pumpOn == false);
  fsm2.requestResume(62000);
  assert(fsm2.snapshot().state == RefillerState::IDLE);
}

void testSensorFaultProtection() {
  // LOW+HIGH por 900 ms e retorno a HIGH+HIGH não gera FAULT_SENSOR.
  RefillerFsm fsm(defaultConfig());
  fsm.tick(kLowHigh, 0);
  fsm.tick(kLowHigh, 900);
  assert(fsm.snapshot().state == RefillerState::IDLE);
  assert(fsm.snapshot().pumpOn == false);
  fsm.tick(kHighHigh, 950);
  fsm.tick(kHighHigh, 2000);
  assert(fsm.snapshot().state == RefillerState::IDLE);

  // LOW+HIGH contínuo por 1000 ms trava em FAULT_SENSOR.
  fsm.tick(kLowHigh, 3000);
  fsm.tick(kLowHigh, 3999);
  assert(fsm.snapshot().state == RefillerState::IDLE);
  fsm.tick(kLowHigh, 4000);
  assert(fsm.snapshot().state == RefillerState::FAULT_SENSOR);
  assert(fsm.snapshot().pumpOn == false);

  // Pause/Resume/Manual/Test2s não limpam FAULT_SENSOR.
  fsm.requestPauseOrStop(4100);
  assert(fsm.snapshot().state == RefillerState::FAULT_SENSOR);
  fsm.requestResume(4200);
  assert(fsm.snapshot().state == RefillerState::FAULT_SENSOR);
  fsm.requestManualFill(4300);
  assert(fsm.snapshot().state == RefillerState::FAULT_SENSOR);
  fsm.requestPumpTest2s(4400);
  assert(fsm.snapshot().state == RefillerState::FAULT_SENSOR);

  // Reset retorna a IDLE; se LOW+HIGH continuar, retrava em 1000 ms sem ligar a bomba.
  fsm.requestResetFault(5000);
  assert(fsm.snapshot().state == RefillerState::IDLE);
  assert(fsm.snapshot().pumpOn == false);
  fsm.tick(kLowHigh, 5000);
  fsm.tick(kLowHigh, 5999);
  assert(fsm.snapshot().state == RefillerState::IDLE);
  assert(fsm.snapshot().pumpOn == false);
  fsm.tick(kLowHigh, 6000);
  assert(fsm.snapshot().state == RefillerState::FAULT_SENSOR);
  assert(fsm.snapshot().pumpOn == false);

  // LOW+HIGH durante FILLING (AUTO) corta bomba em 300 ms e preserva timer até 1000 ms (FAULT_SENSOR).
  RefillerFsm fsm2(defaultConfig());
  startAutoFill(fsm2, 0);
  fsm2.tick(kLowHigh, 2000);
  fsm2.tick(kLowHigh, 2299);
  assert(fsm2.snapshot().state == RefillerState::FILLING);
  assert(fsm2.snapshot().pumpOn == true);
  fsm2.tick(kLowHigh, 2300);
  assert(fsm2.snapshot().state == RefillerState::IDLE);
  assert(fsm2.snapshot().pumpOn == false);
  fsm2.tick(kLowHigh, 2999);
  assert(fsm2.snapshot().state == RefillerState::IDLE);
  assert(fsm2.snapshot().pumpOn == false);
  fsm2.tick(kLowHigh, 3000);
  assert(fsm2.snapshot().state == RefillerState::FAULT_SENSOR);
  assert(fsm2.snapshot().pumpOn == false);

  // LOW+HIGH durante FILLING (MANUAL) também corta em 300 ms e trava em FAULT_SENSOR em 1000 ms.
  RefillerFsm fsmManual(defaultConfig());
  fsmManual.tick(kHighLow, 0);
  fsmManual.requestManualFill(100);
  assert(fsmManual.snapshot().state == RefillerState::FILLING);
  fsmManual.tick(kLowHigh, 500);
  fsmManual.tick(kLowHigh, 799);
  assert(fsmManual.snapshot().state == RefillerState::FILLING);
  fsmManual.tick(kLowHigh, 800);
  assert(fsmManual.snapshot().state == RefillerState::IDLE);
  assert(fsmManual.snapshot().pumpOn == false);
  fsmManual.tick(kLowHigh, 1499);
  assert(fsmManual.snapshot().state == RefillerState::IDLE);
  fsmManual.tick(kLowHigh, 1500);
  assert(fsmManual.snapshot().state == RefillerState::FAULT_SENSOR);
  assert(fsmManual.snapshot().pumpOn == false);

  // LOW+HIGH durante FILLING que retorna a HIGH+HIGH após o corte de 300 ms não gera FAULT_SENSOR.
  RefillerFsm fsmTransient(defaultConfig());
  startAutoFill(fsmTransient, 0);
  fsmTransient.tick(kLowHigh, 2000);
  fsmTransient.tick(kLowHigh, 2300);
  assert(fsmTransient.snapshot().state == RefillerState::IDLE);
  assert(fsmTransient.snapshot().pumpOn == false);
  fsmTransient.tick(kHighHigh, 2900);
  fsmTransient.tick(kHighHigh, 3500);
  assert(fsmTransient.snapshot().state == RefillerState::IDLE);
  assert(fsmTransient.snapshot().pumpOn == false);

  // Em PAUSED, LOW+HIGH não gera alarme espúrio enquanto o usuário lava o tanque.
  RefillerFsm fsm3(defaultConfig());
  fsm3.requestPauseOrStop(0);
  fsm3.tick(kLowHigh, 0);
  fsm3.tick(kLowHigh, 5000);
  assert(fsm3.snapshot().state == RefillerState::PAUSED);
  assert(fsm3.snapshot().pumpOn == false);
}

void testThreeLayerTimeouts() {
  // Camada 1: AUTO timeout total (60 s).
  {
    RefillerFsm fsm(defaultConfig());
    startAutoFill(fsm, 0);
    fsm.tick(kLowLow, 1500 + 59999);
    assert(fsm.snapshot().state == RefillerState::FILLING);
    fsm.tick(kLowLow, 1500 + 60000);
    assert(fsm.snapshot().state == RefillerState::FAULT_TIMEOUT);
    assert(fsm.snapshot().pumpOn == false);
    assert(fsm.snapshot().fillOrigin == FillOrigin::NONE);

    // Pause/Resume/Test2s não limpam FAULT_TIMEOUT.
    fsm.requestPauseOrStop(70000);
    assert(fsm.snapshot().state == RefillerState::FAULT_TIMEOUT);
    fsm.requestResume(70100);
    assert(fsm.snapshot().state == RefillerState::FAULT_TIMEOUT);
    fsm.tick(kHighLow, 70150);
    fsm.requestPumpTest2s(70160);
    assert(fsm.snapshot().state == RefillerState::FAULT_TIMEOUT);
    assert(fsm.snapshot().pumpOn == false);

    fsm.requestResetFault(70200);
    assert(fsm.snapshot().state == RefillerState::IDLE);
  }

  // Camada 2: POS_INF (round(timeoutAutoSec * 0.85) * 1000).
  {
    RefillerFsm fsm(defaultConfig());  // 60 s * 0.85 = 51 s -> 51000 ms
    startAutoFill(fsm, 0);             // início em t = 1500
    // Boia inferior sobe em t = 6500 (5000 ms após início).
    // Estoura em 6500 + 51000 = 57500 (total 56000 ms < 60000 ms).
    fsm.tick(kHighLow, 6500);
    assert(fsm.snapshot().activeTimeoutMs == 56000);
    // Retorno transitório para LOW+LOW não deve resetar o timer POS_INF.
    fsm.tick(kLowLow, 10000);
    fsm.tick(kHighLow, 57499);
    assert(fsm.snapshot().state == RefillerState::FILLING);
    fsm.tick(kHighLow, 57500);
    assert(fsm.snapshot().state == RefillerState::FAULT_TIMEOUT);
    assert(fsm.snapshot().pumpOn == false);
  }

  // Verificar arredondamento de POS_INF: 30 * 0.85 = 25.5 -> 26 s (26000 ms).
  {
    RefillerConfig cfg = defaultConfig();
    cfg.timeoutAutoSec = 30;
    RefillerFsm fsm(cfg);
    startAutoFill(fsm, 0);        // início em t = 1500
    fsm.tick(kHighLow, 2500);     // 1000 ms após início -> estoura em 28500 (total 27000 < 30000)
    assert(fsm.snapshot().activeTimeoutMs == 27000);
    fsm.tick(kHighLow, 28499);
    assert(fsm.snapshot().state == RefillerState::FILLING);
    fsm.tick(kHighLow, 28500);
    assert(fsm.snapshot().state == RefillerState::FAULT_TIMEOUT);
  }

  // Camada 3: MANUAL (só dispara se highFloatClosed == true; estoura em timeoutManualSec * 1000).
  {
    RefillerFsm fsm(defaultConfig());
    fsm.tick(kHighHigh, 0);
    fsm.requestManualFill(100);
    assert(fsm.snapshot().state == RefillerState::IDLE);
    assert(fsm.snapshot().pumpOn == false);

    fsm.tick(kLowHigh, 200);
    fsm.requestManualFill(300);
    assert(fsm.snapshot().state == RefillerState::IDLE);
    assert(fsm.snapshot().pumpOn == false);

    fsm.tick(kHighLow, 400);
    fsm.requestManualFill(500);
    FsmSnapshot s = fsm.snapshot();
    assert(s.state == RefillerState::FILLING);
    assert(s.fillOrigin == FillOrigin::MANUAL);
    assert(s.pumpOn == true);
    assert(s.activeDutyPct == 80);
    assert(s.activeTimeoutMs == 20000);

    fsm.tick(kHighLow, 20499);
    assert(fsm.snapshot().state == RefillerState::FILLING);
    fsm.tick(kHighLow, 20500);
    assert(fsm.snapshot().state == RefillerState::FAULT_TIMEOUT);
    assert(fsm.snapshot().pumpOn == false);
  }
}

void testConfigHoldAndConfigClamp() {
  RefillerFsm fsm(defaultConfig());
  startAutoFill(fsm, 0);

  // Abrir CFG durante FILLING corta bomba e vai para PAUSED.
  fsm.setConfigHold(true, 3000);
  FsmSnapshot s = fsm.snapshot();
  assert(s.configHold == true);
  assert(s.state == RefillerState::PAUSED);
  assert(s.pumpOn == false);

  // Não dispara automático nem manual com LOW+LOW enquanto configHold == true.
  fsm.tick(kLowLow, 3000);
  fsm.tick(kLowLow, 30000);
  assert(fsm.snapshot().state == RefillerState::PAUSED);
  assert(fsm.snapshot().pumpOn == false);
  fsm.requestManualFill(31000);
  assert(fsm.snapshot().state == RefillerState::PAUSED);

  // Sair de CFG não religa sozinho a bomba que foi pausada.
  fsm.setConfigHold(false, 32000);
  assert(fsm.snapshot().configHold == false);
  assert(fsm.snapshot().state == RefillerState::PAUSED);
  fsm.tick(kLowLow, 35000);
  assert(fsm.snapshot().state == RefillerState::PAUSED);

  // Em IDLE, configHold também inibe disparo automático até setConfigHold(false).
  fsm.requestResume(36000);
  fsm.setConfigHold(true, 36000);
  fsm.tick(kLowLow, 36000);
  fsm.tick(kLowLow, 50000);
  assert(fsm.snapshot().state == RefillerState::IDLE);
  assert(fsm.snapshot().pumpOn == false);
  fsm.requestManualFill(50100);
  assert(fsm.snapshot().state == RefillerState::IDLE);

  // updateConfig sempre aplica clampConfig().
  RefillerConfig invalid{0, 999, 10, false, 99, 0, 45};
  fsm.updateConfig(invalid);
  fsm.setConfigHold(false, 51000);
  fsm.tick(kLowLow, 51000);
  fsm.tick(kLowLow, 55999);  // debounce clamped para 50 décimos (5000 ms)
  assert(fsm.snapshot().state == RefillerState::IDLE);
  fsm.tick(kLowLow, 56000);
  s = fsm.snapshot();
  assert(s.state == RefillerState::FILLING);
  assert(s.activeDutyPct == 50);       // duty clamped para 50
  assert(s.activeTimeoutMs == 20000);  // timeoutAuto clamped para 20 s
}

void testPumpTest2s() {
  // Permitido com configHold == true a partir de IDLE; dura exatamente 2000 ms.
  {
    RefillerFsm fsm(defaultConfig());
    fsm.tick(kLowLow, 0);
    fsm.setConfigHold(true, 100);
    fsm.requestPumpTest2s(200);
    FsmSnapshot s = fsm.snapshot();
    assert(s.state == RefillerState::FILLING);
    assert(s.fillOrigin == FillOrigin::TEST_2S);
    assert(s.pumpOn == true);
    assert(s.activeDutyPct == 80);
    assert(s.activeTimeoutMs == 2000);

    fsm.tick(kLowLow, 2199);
    assert(fsm.snapshot().state == RefillerState::FILLING);
    assert(fsm.snapshot().pumpOn == true);
    fsm.tick(kLowLow, 2200);
    s = fsm.snapshot();
    assert(s.state == RefillerState::IDLE);
    assert(s.fillOrigin == FillOrigin::NONE);
    assert(s.pumpOn == false);
  }

  // A partir de PAUSED com configHold == true, volta a PAUSED ao terminar ou cortar por HIGH+HIGH.
  {
    RefillerFsm fsm(defaultConfig());
    fsm.tick(kHighLow, 0);
    fsm.requestPauseOrStop(100);
    fsm.setConfigHold(true, 200);
    fsm.requestPumpTest2s(300);
    assert(fsm.snapshot().state == RefillerState::FILLING);
    assert(fsm.snapshot().fillOrigin == FillOrigin::TEST_2S);

    fsm.tick(kHighHigh, 500);
    fsm.tick(kHighHigh, 799);
    assert(fsm.snapshot().state == RefillerState::FILLING);
    fsm.tick(kHighHigh, 800);
    assert(fsm.snapshot().state == RefillerState::PAUSED);
    assert(fsm.snapshot().pumpOn == false);
  }

  // LOW+HIGH durante TEST_2S vindo de IDLE corta em 300 ms e preserva timer até FAULT_SENSOR em 1000 ms.
  {
    RefillerFsm fsm(defaultConfig());
    fsm.tick(kLowLow, 0);
    fsm.setConfigHold(true, 100);
    fsm.requestPumpTest2s(300);
    assert(fsm.snapshot().state == RefillerState::FILLING);
    fsm.tick(kLowHigh, 400);
    fsm.tick(kLowHigh, 699);
    assert(fsm.snapshot().state == RefillerState::FILLING);
    assert(fsm.snapshot().pumpOn == true);
    fsm.tick(kLowHigh, 700);
    assert(fsm.snapshot().state == RefillerState::IDLE);
    assert(fsm.snapshot().pumpOn == false);
    fsm.tick(kLowHigh, 1399);
    assert(fsm.snapshot().state == RefillerState::IDLE);
    fsm.tick(kLowHigh, 1400);
    assert(fsm.snapshot().state == RefillerState::FAULT_SENSOR);
    assert(fsm.snapshot().pumpOn == false);
  }

  // LOW+HIGH durante TEST_2S vindo de PAUSED corta em 300 ms e retorna a PAUSED com bomba desligada.
  {
    RefillerFsm fsm(defaultConfig());
    fsm.tick(kLowLow, 0);
    fsm.requestPauseOrStop(100);
    fsm.setConfigHold(true, 200);
    fsm.requestPumpTest2s(300);
    assert(fsm.snapshot().state == RefillerState::FILLING);
    fsm.tick(kLowHigh, 400);
    fsm.tick(kLowHigh, 699);
    assert(fsm.snapshot().state == RefillerState::FILLING);
    assert(fsm.snapshot().pumpOn == true);
    fsm.tick(kLowHigh, 700);
    assert(fsm.snapshot().state == RefillerState::PAUSED);
    assert(fsm.snapshot().pumpOn == false);
    fsm.tick(kLowHigh, 1400);
    assert(fsm.snapshot().state == RefillerState::PAUSED);
    assert(fsm.snapshot().pumpOn == false);
  }

  // Recusado se highFloatClosed == false.
  {
    RefillerFsm fsm(defaultConfig());
    fsm.tick(kHighHigh, 0);
    fsm.setConfigHold(true, 100);
    fsm.requestPumpTest2s(200);
    assert(fsm.snapshot().state == RefillerState::IDLE);
    assert(fsm.snapshot().pumpOn == false);
  }

  // HIGH+HIGH iniciado perto do fim não estende TEST_2S além de 2000 ms.
  {
    RefillerFsm fsm(defaultConfig());
    fsm.tick(kLowLow, 0);
    fsm.setConfigHold(true, 100);
    fsm.requestPumpTest2s(200);
    fsm.tick(kHighHigh, 2050);
    fsm.tick(kHighHigh, 2199);
    assert(fsm.snapshot().state == RefillerState::FILLING);
    fsm.tick(kHighHigh, 2200);
    assert(fsm.snapshot().state == RefillerState::IDLE);
    assert(fsm.snapshot().pumpOn == false);
  }

  // Pause/Stop manual durante TEST_2S corta imediatamente e vai para PAUSED.
  {
    RefillerFsm fsm(defaultConfig());
    fsm.tick(kLowLow, 0);
    fsm.setConfigHold(true, 100);
    fsm.requestPumpTest2s(200);
    assert(fsm.snapshot().pumpOn == true);
    fsm.requestPauseOrStop(500);
    assert(fsm.snapshot().state == RefillerState::PAUSED);
    assert(fsm.snapshot().pumpOn == false);
  }
}

void testUint32Rollover() {
  RefillerFsm fsm(defaultConfig());
  // Debounce de início iniciando próximo do wrap: 0xFFFFFF00 - 1500.
  const uint32_t fillStart = 0xFFFFFF00u;
  fsm.tick(kLowLow, fillStart - 1500u);
  fsm.tick(kLowLow, fillStart);
  assert(fsm.snapshot().state == RefillerState::FILLING);
  assert(fsm.snapshot().fillOrigin == FillOrigin::AUTO);
  assert(fsm.snapshot().fillElapsedMs == 0);

  // Avança além do wrap para 0x00001000u -> elapsed = 4352 ms.
  fsm.tick(kHighLow, 0x00001000u);
  FsmSnapshot s = fsm.snapshot();
  assert(s.state == RefillerState::FILLING);
  assert(s.fillElapsedMs == 4352u);

  // Debounce de parada cruzando wrap secundário e timeout POS_INF após o wrap.
  fsm.tick(kHighLow, 0x00001000u + 50999u);
  assert(fsm.snapshot().state == RefillerState::FILLING);
  fsm.tick(kHighLow, 0x00001000u + 51000u);
  assert(fsm.snapshot().state == RefillerState::FAULT_TIMEOUT);
  assert(fsm.snapshot().pumpOn == false);

  // Segundo teste: debounce de parada e cooldown cruzando diretamente 0xFFFFFFFF -> 0x00000000.
  RefillerFsm fsm2(defaultConfig());
  fsm2.tick(kLowLow, 0xFFFFF800u);
  fsm2.tick(kLowLow, 0xFFFFF800u + 1500u);  // 0xFFFFFDDCu
  assert(fsm2.snapshot().state == RefillerState::FILLING);

  fsm2.tick(kHighHigh, 0xFFFFFF00u);
  fsm2.tick(kHighHigh, 0x0000002Bu);  // 299 ms após 0xFFFFFF00u
  assert(fsm2.snapshot().state == RefillerState::FILLING);
  fsm2.tick(kHighHigh, 0x0000002Cu);  // 300 ms após 0xFFFFFF00u
  assert(fsm2.snapshot().state == RefillerState::IDLE);
  assert(fsm2.snapshot().pumpOn == false);

  // Cooldown cruzando a partir de 0x0000002Cu (expira em 0x0000273Cu).
  fsm2.tick(kLowLow, 0x0000273Bu);
  assert(fsm2.snapshot().state == RefillerState::IDLE);
  fsm2.tick(kLowLow, 0x0000273Cu);
  fsm2.tick(kLowLow, 0x0000273Cu + 1500u);
  assert(fsm2.snapshot().state == RefillerState::FILLING);
}

}  // namespace

int main() {
  testInitialFailSafe();
  testAutoCycleHysteresisAndCooldown();
  testPersistentPausedState();
  testSensorFaultProtection();
  testThreeLayerTimeouts();
  testConfigHoldAndConfigClamp();
  testPumpTest2s();
  testUint32Rollover();

  std::cout << "test_refiller_fsm OK\n";
  return 0;
}
