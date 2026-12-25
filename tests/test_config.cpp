#include <cassert>
#include <iostream>
#include "config.h"

int main() {
  RefillerConfig d = defaultConfig();
  assert(d.timeoutAutoSec == 60);
  assert(d.timeoutManualSec == 20);
  assert(d.pumpDutyPct == 80);
  assert(d.driverActiveHigh == true);
  assert(d.debounceStartTenths == 15);
  assert(d.cooldownSec == 10);
  assert(d.screenDimSec == 60);

  // Review Focus #1: NVS corrompido / fora de faixa
  RefillerConfig bad{0, 999, 10, false, 1, 0, 45};
  RefillerConfig fixed = clampConfig(bad);
  assert(fixed.timeoutAutoSec == 20);
  assert(fixed.timeoutManualSec == 60);
  assert(fixed.pumpDutyPct == 50);
  assert(fixed.debounceStartTenths == 5);
  assert(fixed.cooldownSec == 5);
  assert(fixed.screenDimSec == 60);  // valor inválido volta ao padrão 60s

  // Limites superiores no clampConfig
  RefillerConfig tooHigh{500, 120, 200, true, 99, 300, 120};
  RefillerConfig clampedHigh = clampConfig(tooHigh);
  assert(clampedHigh.timeoutAutoSec == 180);
  assert(clampedHigh.timeoutManualSec == 60);
  assert(clampedHigh.pumpDutyPct == 100);
  assert(clampedHigh.debounceStartTenths == 50);
  assert(clampedHigh.cooldownSec == 60);
  assert(clampedHigh.screenDimSec == 120);

  // Valores válidos de screenDimSec preservados no clampConfig
  for (uint16_t validDim : {uint16_t{0}, uint16_t{30}, uint16_t{60}, uint16_t{120}}) {
    RefillerConfig c = defaultConfig();
    c.screenDimSec = validDim;
    assert(clampConfig(c).screenDimSec == validDim);
  }

  // Passos de ajuste e limites
  stepTimeoutAuto(d, +1); assert(d.timeoutAutoSec == 65);
  stepTimeoutManual(d, -1); assert(d.timeoutManualSec == 15);
  stepPumpDuty(d, +1); assert(d.pumpDutyPct == 85);
  toggleDriverPolarity(d); assert(d.driverActiveHigh == false);
  toggleDriverPolarity(d); assert(d.driverActiveHigh == true);
  stepDebounceStart(d, +1); assert(d.debounceStartTenths == 20);
  stepCooldown(d, +1); assert(d.cooldownSec == 15);
  cycleScreenDim(d); assert(d.screenDimSec == 120);
  cycleScreenDim(d); assert(d.screenDimSec == 0);
  cycleScreenDim(d); assert(d.screenDimSec == 30);
  cycleScreenDim(d); assert(d.screenDimSec == 60);

  // Saturação nos limites inferior e superior ao usar step*
  RefillerConfig edge{20, 5, 50, true, 5, 5, 0};
  stepTimeoutAuto(edge, -1); assert(edge.timeoutAutoSec == 20);
  stepTimeoutManual(edge, -1); assert(edge.timeoutManualSec == 5);
  stepPumpDuty(edge, -1); assert(edge.pumpDutyPct == 50);
  stepDebounceStart(edge, -1); assert(edge.debounceStartTenths == 5);
  stepCooldown(edge, -1); assert(edge.cooldownSec == 5);

  edge = RefillerConfig{180, 60, 100, false, 50, 60, 0};
  stepTimeoutAuto(edge, +1); assert(edge.timeoutAutoSec == 180);
  stepTimeoutManual(edge, +1); assert(edge.timeoutManualSec == 60);
  stepPumpDuty(edge, +1); assert(edge.pumpDutyPct == 100);
  stepDebounceStart(edge, +1); assert(edge.debounceStartTenths == 50);
  stepCooldown(edge, +1); assert(edge.cooldownSec == 60);

  // Direção zero não altera valores
  RefillerConfig unchanged = d;
  stepTimeoutAuto(d, 0);
  stepTimeoutManual(d, 0);
  stepPumpDuty(d, 0);
  stepDebounceStart(d, 0);
  stepCooldown(d, 0);
  assert(d.timeoutAutoSec == unchanged.timeoutAutoSec);
  assert(d.timeoutManualSec == unchanged.timeoutManualSec);
  assert(d.pumpDutyPct == unchanged.pumpDutyPct);
  assert(d.debounceStartTenths == unchanged.debounceStartTenths);
  assert(d.cooldownSec == unchanged.cooldownSec);

  // TouchCalibration mantém layout esperado
  TouchCalibration cal{};
  assert(cal.valid == false);
  assert(sizeof(cal.data) / sizeof(cal.data[0]) == 8);

  std::cout << "test_config OK\n";
  return 0;
}
