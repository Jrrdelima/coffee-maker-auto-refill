# Abastecedor Automático Dolce Gusto (ESP32 Touch) Implementation Plan

> **For agentic workers:** REQUIRED SUB-SKILL: Use superpowers:subagent-driven-development (recommended) or superpowers:executing-plans to implement this plan task-by-task. Steps use checkbox (`- [ ]`) syntax for tracking.

**Goal:** Construir o firmware completo (com lógica central 100% testada em C++ nativo, persistência NVS e interface touch em 320×240 para `ESP32-2432S028R`) e o guia prático de montagem física/elétrica do abastecedor automático da Dolce Gusto Genio S Basic.

**Architecture:** Separar toda a regra de negócio crítica (configurações/validação, máquina de estados de 5 estados com lógica *fail-safe* e timeouts em 3 camadas, e modelo geométrico/comportamental das telas touch + descanso de brilho) em uma biblioteca C++ pura (`lib/refiller_core/`) sem dependência de Arduino/ESP-IDF para testes unitários rápidos via `g++`. A camada de hardware em `src/` conecta esse núcleo ao `ESP32-2432S028R` usando `LovyanGFX` (display ILI9341/ST7789 + touch XPT2046), `Preferences` (NVS) e `LEDC` PWM + `esp_task_wdt`.

**Tech Stack:** C++17 (testes nativos com `g++`), PlatformIO (`espressif32` / Arduino framework), `LovyanGFX`, ESP32 `Preferences` (NVS), ESP32 `esp_task_wdt`.

**Spec:** `docs/superpowers/specs/2026-12-25-abastecedor-dolce-gusto-design.md`

## Global Constraints

- Placa-alvo fixa: `ESP32-2432S028R` (CYD 2,8" touch resistivo 320×240, orientação paisagem), suportando lotes `ILI9341` (padrão) e `ST7789` via flag de build.
- Pinagem fixa nos 3 GPIOs livres: `PIN_PUMP = 27` (`CN1`), `PIN_FLOAT_HIGH = 22` (`CN1`, `INPUT_PULLUP`), `PIN_FLOAT_LOW = 35` (`P3`, `INPUT` com pull-up externo `10 kΩ`), `PIN_BACKLIGHT = 21` (apenas brilho PWM — nunca usar para sensor/bomba).
- Orientação *fail-safe* das boias (`LOW` = fechada para GND, `HIGH` = aberta): `LOW+LOW` = tanque baixo; `HIGH+LOW` = histerese; `HIGH+HIGH` = cheio/desconectado; `LOW+HIGH` = `FAULT_SENSOR`.
- 5 estados obrigatórios: `IDLE`, `FILLING`, `PAUSED`, `FAULT_TIMEOUT`, `FAULT_SENSOR`.
- Timeouts em 3 camadas: `timeoutAutoSec` (`20–180 s`, passo `5 s`, padrão `60 s`), `timeoutPosInf` (`85%` de `timeoutAutoSec` após boia inferior subir para `HIGH`), `timeoutManualSec` (`5–60 s`, passo `5 s`, padrão `20 s`).
- Demais parâmetros configuráveis na tela (salvos em NVS): `pumpDutyPct` (`50–100%`, passo `5%`, padrão `80%`), `driverActiveHigh` (padrão `true`), `debounceStartTenths` (`5–50` = `0,5–5,0 s`, passo `5` = `0,5 s`, padrão `15` = `1,5 s`), `cooldownSec` (`5–60 s`, passo `5 s`, padrão `10 s`), `screenDimSec` (`0` = Sempre ON, `30`, `60`, `120`; padrão `60 s`).
- Botões da tela touch com altura `>= 48 px`, rótulos em português (pt-BR), primeiro toque com tela escurecida apenas acorda o backlight sem acionar botão.
- Watchdog de hardware ativo (`8 s`); bomba sempre inicializada desligada no boot/reset.

## Review Focus

- **NVS corrompido ou fora de faixa no boot** (`timeoutAutoSec = 0`, `pumpDutyPct = 10`, `screenDimSec = 45`): `clampConfig()` deve corrigir todos os valores para as faixas válidas da spec antes de o firmware operar -> testado na Task 1.
- **Overflow do contador `uint32_t nowMs` (~49,7 dias ligado):** cálculos de debounce, cooldown, timeouts e tempo de inatividade da tela devem usar aritmética sem sinal `(uint32_t)(nowMs - refMs)` -> testado nas Tasks 2 e 3.
- **Primeiro toque com tela escurecida (dimmed) sobre botão ativo (`ENCHER AGORA` / `PAUSAR`):** deve apenas acordar o brilho para 100% e engolir o toque, sem disparar a bomba nem pausar -> testado na Task 3.
- **Abrir `⚙ CFG` durante enchimento ou com tanque <25%:** entrar em modo configuração deve pausar/impedir disparo automático da bomba até clicar `SALVAR E VOLTAR` -> testado na Task 2.
- **Marola/balanço rápido gerando `LOW+HIGH` por <1 s vs. falha real ≥1 s:** ruído breve (<1000 ms) não deve travar em `FAULT_SENSOR`, enquanto `LOW+HIGH` contínuo por ≥1000 ms deve cortar a bomba imediatamente e manter travado até `RESETAR ERRO` -> testado na Task 2.

---

## Mapa de Arquivos

- `platformio.ini` — Ambientes de build PlatformIO (`cyd_ili9341` e `cyd_st7789`) e dependência `LovyanGFX`.
- `include/pins.h` — Definição centralizada de pinos da `ESP32-2432S028R`.
- `lib/refiller_core/config.h` / `config.cpp` — Structs `RefillerConfig` e `TouchCalibration`, defaults, `clampConfig()` e ajustes por passo da UI.
- `lib/refiller_core/refiller_fsm.h` / `refiller_fsm.cpp` — Máquina de estados de 5 estados, *fail-safe*, debounce, cooldown, 3 timeouts e pulso de teste (2 s).
- `lib/refiller_core/ui_model.h` / `ui_model.cpp` — Geometria dos botões 320×240 (≥48 px), roteamento de telas (`MAIN`, `CONFIG`, `CALIBRATE`), controle de brilho/despertar e despacho de toques.
- `src/storage_nvs.h` / `storage_nvs.cpp` — Leitura/gravação/reset de `RefillerConfig` e `TouchCalibration` em ESP32 `Preferences` (NVS).
- `src/hw_driver.h` / `hw_driver.cpp` — Inicialização segura de GPIOs, PWM LEDC da bomba e do backlight (`GPIO 21`) e ESP32 Task WDT (`8 s`).
- `src/display_cyd.h` / `display_cyd.cpp` — Driver `LovyanGFX` (`ILI9341`/`ST7789` + `XPT2046`) e renderização das telas `MAIN`, `CONFIG` e `CALIBRATE`.
- `src/main.cpp` — Integração de todos os módulos no `setup()` e `loop()`.
- `docs/montagem-hardware.md` — Guia ilustrado passo a passo de modificação da bomba, ligação em `CN1`/`P3`, furação da tampa e calibração em bancada.
- `tests/test_config.cpp`, `tests/test_refiller_fsm.cpp`, `tests/test_ui_model.cpp` — Suíte de testes unitários C++ nativos.

---

### Task 1: Scaffolding PlatformIO, Pinagem CYD e Módulo de Configuração (`refiller_core/config`)

**Files:**
- Create: `platformio.ini`
- Create: `include/pins.h`
- Create: `lib/refiller_core/config.h`
- Create: `lib/refiller_core/config.cpp`
- Test: `tests/test_config.cpp`

**Interfaces:**
- Consumes: nenhum módulo anterior.
- Produces:
  - `include/pins.h`: constantes `PIN_PUMP (27)`, `PIN_FLOAT_HIGH (22)`, `PIN_FLOAT_LOW (35)`, `PIN_BACKLIGHT (21)` e pinos SPI da CYD (`TFT_*`, `TOUCH_*`).
  - `lib/refiller_core/config.h`:
    - `struct RefillerConfig { uint16_t timeoutAutoSec; uint16_t timeoutManualSec; uint8_t pumpDutyPct; bool driverActiveHigh; uint8_t debounceStartTenths; uint16_t cooldownSec; uint16_t screenDimSec; };`
    - `struct TouchCalibration { bool valid; uint16_t data[8]; };`
    - `RefillerConfig defaultConfig();`
    - `RefillerConfig clampConfig(RefillerConfig cfg);`
    - `void stepTimeoutAuto(RefillerConfig& cfg, int8_t dir);`
    - `void stepTimeoutManual(RefillerConfig& cfg, int8_t dir);`
    - `void stepPumpDuty(RefillerConfig& cfg, int8_t dir);`
    - `void toggleDriverPolarity(RefillerConfig& cfg);`
    - `void stepDebounceStart(RefillerConfig& cfg, int8_t dir);`
    - `void stepCooldown(RefillerConfig& cfg, int8_t dir);`
    - `void cycleScreenDim(RefillerConfig& cfg);`

- [ ] **Step 1: Criar `platformio.ini` e `include/pins.h`**

Em `platformio.ini`, configurar `[env:cyd_ili9341]` e `[env:cyd_st7789]` (com `-DCYD_PANEL_ST7789=1`), `platform = espressif32`, `board = esp32dev`, `framework = arduino`, `lib_deps = lovyan03/LovyanGFX@^1.2.0`, e `monitor_speed = 115200`. Em `include/pins.h`, declarar `constexpr uint8_t PIN_PUMP = 27`, `PIN_FLOAT_HIGH = 22`, `PIN_FLOAT_LOW = 35`, `PIN_BACKLIGHT = 21` e os pinos SPI da `ESP32-2432S028R` (`TFT_SCLK = 14`, `TFT_MOSI = 13`, `TFT_MISO = 12`, `TFT_CS = 15`, `TFT_DC = 2`, `TOUCH_SCLK = 25`, `TOUCH_MOSI = 32`, `TOUCH_MISO = 39`, `TOUCH_CS = 33`, `TOUCH_IRQ = 36`).

- [ ] **Step 2: Escrever o teste unitário falhando em `tests/test_config.cpp`**

```cpp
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
  assert(fixed.screenDimSec == 60); // valor inválido volta ao padrão 60s

  // Passos de ajuste e limites
  stepTimeoutAuto(d, +1); assert(d.timeoutAutoSec == 65);
  stepTimeoutManual(d, -1); assert(d.timeoutManualSec == 15);
  stepPumpDuty(d, +1); assert(d.pumpDutyPct == 85);
  toggleDriverPolarity(d); assert(d.driverActiveHigh == false);
  stepDebounceStart(d, +1); assert(d.debounceStartTenths == 20);
  stepCooldown(d, +1); assert(d.cooldownSec == 15);
  cycleScreenDim(d); assert(d.screenDimSec == 120);
  cycleScreenDim(d); assert(d.screenDimSec == 0);
  cycleScreenDim(d); assert(d.screenDimSec == 30);
  cycleScreenDim(d); assert(d.screenDimSec == 60);

  std::cout << "test_config OK\n";
  return 0;
}
```

- [ ] **Step 3: Executar o teste para confirmar que falha**

Run: `g++ -std=c++17 -Ilib/refiller_core tests/test_config.cpp lib/refiller_core/config.cpp -o /tmp/test_config && /tmp/test_config`
Expected: FAIL (`config.h: No such file or directory`).

- [ ] **Step 4: Implementar `lib/refiller_core/config.h` e `lib/refiller_core/config.cpp`**

Implementar exatamente as assinaturas do bloco `Interfaces` respeitando as faixas e passos da spec (`timeoutAutoSec`: 20–180 passo 5; `timeoutManualSec`: 5–60 passo 5; `pumpDutyPct`: 50–100 passo 5; `debounceStartTenths`: 5–50 passo 5; `cooldownSec`: 5–60 passo 5; `screenDimSec`: conjunto `{0, 30, 60, 120}` — qualquer outro valor normaliza para `60`).

- [ ] **Step 5: Executar o teste e confirmar passagem**

Run: `g++ -std=c++17 -Ilib/refiller_core tests/test_config.cpp lib/refiller_core/config.cpp -o /tmp/test_config && /tmp/test_config`
Expected: `test_config OK` (exit code 0).

- [ ] **Step 6: Commit**

```bash
git add platformio.ini include/pins.h lib/refiller_core/config.h lib/refiller_core/config.cpp tests/test_config.cpp
git commit -m "feat: add PlatformIO scaffold, CYD pinout, and validated config module"
```

---

### Task 2: Máquina de Estados *Fail-Safe* e Proteções de Bomba (`refiller_core/refiller_fsm`)

**Files:**
- Create: `lib/refiller_core/refiller_fsm.h`
- Create: `lib/refiller_core/refiller_fsm.cpp`
- Test: `tests/test_refiller_fsm.cpp`

**Interfaces:**
- Consumes: `RefillerConfig` de `lib/refiller_core/config.h`.
- Produces:
  - `enum class RefillerState : uint8_t { IDLE, FILLING, PAUSED, FAULT_TIMEOUT, FAULT_SENSOR };`
  - `enum class FillOrigin : uint8_t { NONE, AUTO, MANUAL, TEST_2S };`
  - `struct SensorInput { bool lowFloatClosed; bool highFloatClosed; };` *(onde `true` = `LOW` fechada para GND, `false` = `HIGH` aberta)*
  - `struct FsmSnapshot { RefillerState state; FillOrigin fillOrigin; bool pumpOn; uint8_t activeDutyPct; uint32_t fillElapsedMs; uint32_t activeTimeoutMs; bool lowFloatClosed; bool highFloatClosed; bool configHold; };`
  - `class RefillerFsm`:
    - `explicit RefillerFsm(const RefillerConfig& cfg);`
    - `void updateConfig(const RefillerConfig& cfg);`
    - `void setConfigHold(bool active, uint32_t nowMs);` *(suspende automático e pausa enchimento se ativo ao abrir `⚙ CFG`)*
    - `void tick(const SensorInput& in, uint32_t nowMs);`
    - `void requestManualFill(uint32_t nowMs);`
    - `void requestPauseOrStop(uint32_t nowMs);`
    - `void requestResume(uint32_t nowMs);`
    - `void requestResetFault(uint32_t nowMs);`
    - `void requestPumpTest2s(uint32_t nowMs);` *(somente se `highFloatClosed == true` e fora de `FAULT_*`)*
    - `FsmSnapshot snapshot() const;`

- [ ] **Step 1: Escrever os testes unitários falhando em `tests/test_refiller_fsm.cpp`**

Cobrir em asserções explícitas:
1. Ciclo automático completo: `LOW+LOW` estável por `1500 ms` entra em `FILLING` (`pumpOn == true`, `activeDutyPct == 80`); `HIGH+LOW` mantém `FILLING` (histerese); `HIGH+HIGH` por `300 ms` retorna a `IDLE` (`pumpOn == false`) e respeita `COOLDOWN_MS` (`10000 ms`) antes de novo disparo.
2. Estado `PAUSED` persistente: `requestPauseOrStop()` em `FILLING` vai para `PAUSED` e permanece com `pumpOn == false` mesmo com `LOW+LOW` por `60000 ms`; só sai após `requestResume()`. Mesmo comportamento ao chamar `requestPauseOrStop()` em `IDLE`.
3. Falha de sensor (Review Focus #5): `LOW+HIGH` por `900 ms` e retorno a `HIGH+HIGH` **não** gera `FAULT_SENSOR`; `LOW+HIGH` contínuo por `1000 ms` trava em `FAULT_SENSOR` (`pumpOn == false`) até `requestResetFault()`.
4. Timeouts em 3 camadas:
   - `AUTO`: estoura em `timeoutAutoSec * 1000` -> `FAULT_TIMEOUT`.
   - `POS_INF`: durante `AUTO`, quando `lowFloatClosed` vai para `false` (`HIGH`), estoura em `round(timeoutAutoSec * 0.85) * 1000` após esse instante (mesmo que o total ainda não tenha atingido `timeoutAutoSec`) -> `FAULT_TIMEOUT`.
   - `MANUAL`: `requestManualFill()` só dispara se `highFloatClosed == true` e estoura em `timeoutManualSec * 1000` -> `FAULT_TIMEOUT`.
5. Modo configuração (Review Focus #4): `setConfigHold(true)` durante `FILLING` corta a bomba (`PAUSED`) e impede disparo automático com `LOW+LOW` até `setConfigHold(false)`.
6. Pulso de teste de bancada (`requestPumpTest2s()`): liga por exatamente `2000 ms` (ou corta antes se `highFloatClosed` virar `false` por `300 ms`) e volta para o estado anterior sem travar em `FAULT_TIMEOUT`.
7. Rollover de `uint32_t` (Review Focus #2): iniciar `FILLING` em `nowMs = 0xFFFFFF00u`, avançar além do wrap (`0x00001000u`) e verificar `fillElapsedMs`, debounce e timeout sem overflow incorreto.

- [ ] **Step 2: Executar o teste para confirmar que falha**

Run: `g++ -std=c++17 -Ilib/refiller_core tests/test_refiller_fsm.cpp lib/refiller_core/config.cpp lib/refiller_core/refiller_fsm.cpp -o /tmp/test_fsm && /tmp/test_fsm`
Expected: FAIL (`refiller_fsm.h: No such file or directory`).

- [ ] **Step 3: Implementar `lib/refiller_core/refiller_fsm.h` e `lib/refiller_core/refiller_fsm.cpp`**

Implementar `RefillerFsm` respeitando:
- `DEBOUNCE_STOP_MS = 300`, `DEBOUNCE_FAULT_MS = 1000`, `PUMP_TEST_MS = 2000`.
- Toda comparação de tempo por subtração sem sinal `(uint32_t)(nowMs - refMs) >= limitMs`.
- `updateConfig()` sempre aplica `clampConfig()`.

- [ ] **Step 4: Executar todos os testes nativos e confirmar passagem**

Run: `g++ -std=c++17 -Ilib/refiller_core tests/test_refiller_fsm.cpp lib/refiller_core/config.cpp lib/refiller_core/refiller_fsm.cpp -o /tmp/test_fsm && /tmp/test_fsm`
Expected: `test_refiller_fsm OK` (exit code 0).

- [ ] **Step 5: Commit**

```bash
git add lib/refiller_core/refiller_fsm.h lib/refiller_core/refiller_fsm.cpp tests/test_refiller_fsm.cpp
git commit -m "feat: add fail-safe 5-state refiller FSM with 3-layer timeout and tests"
```

---

### Task 3: Modelo de Interface Touch, Roteamento de Telas e Controle de Brilho (`refiller_core/ui_model`)

**Files:**
- Create: `lib/refiller_core/ui_model.h`
- Create: `lib/refiller_core/ui_model.cpp`
- Test: `tests/test_ui_model.cpp`

**Interfaces:**
- Consumes: `RefillerConfig` (`config.h`), `FsmSnapshot` e `RefillerState` (`refiller_fsm.h`).
- Produces:
  - `enum class ScreenId : uint8_t { MAIN, CONFIG, CALIBRATE };`
  - `enum class UiCommand : uint8_t { NONE, MANUAL_FILL, PAUSE_OR_STOP, RESUME, RESET_FAULT, ENTER_CONFIG, SAVE_AND_EXIT_CONFIG, TEST_PUMP_2S, START_CALIBRATE, FACTORY_RESET, CONFIG_CHANGED };`
  - `struct Rect { int16_t x, y, w, h; };`
  - `struct UiButton { Rect bounds; const char* label; UiCommand cmd; int8_t param; };`
  - `constexpr int16_t SCREEN_W = 320; constexpr int16_t SCREEN_H = 240;`
  - `class UiController`:
    - `explicit UiController(const RefillerConfig& cfg, bool hasValidCalibration);`
    - `ScreenId currentScreen() const;`
    - `uint8_t backlightPct() const;` *(100 quando acordado, 15 quando escurecido)*
    - `bool isDimmed() const;`
    - `uint8_t configPage() const;` *(páginas 0 e 1 na tela `CONFIG` para manter todos os botões ≥48 px)*
    - `void tick(const FsmSnapshot& fsm, const RefillerConfig& cfg, uint32_t nowMs);`
    - `UiCommand onTouch(int16_t x, int16_t y, const FsmSnapshot& fsm, RefillerConfig& workingCfg, uint32_t nowMs);`
    - `void onCalibrationComplete(uint32_t nowMs);`
    - `size_t getActiveButtons(const FsmSnapshot& fsm, UiButton* outBuf, size_t maxBuf) const;`

- [ ] **Step 1: Escrever os testes unitários falhando em `tests/test_ui_model.cpp`**

Cobrir em asserções explícitas:
1. Primeiro boot sem calibração (`hasValidCalibration == false`): abre em `ScreenId::CALIBRATE`; após `onCalibrationComplete()`, vai para `ScreenId::MAIN`.
2. Geometria da tela `MAIN` e das 2 páginas da tela `CONFIG`: todos os botões retornados por `getActiveButtons()` estão dentro de `320×240`, não se sobrepõem e têm `bounds.h >= 48`.
3. Despacho de botões em `MAIN`:
   - Em `IDLE`: toque no botão primário retorna `MANUAL_FILL`, secundário retorna `PAUSE_OR_STOP`, botão `CFG` retorna `ENTER_CONFIG` e muda tela para `CONFIG`.
   - Em `FILLING`: toque no botão primário retorna `PAUSE_OR_STOP`.
   - Em `PAUSED`: toque no botão secundário retorna `RESUME`.
   - Em `FAULT_TIMEOUT` / `FAULT_SENSOR`: exibe botão `RESETAR ERRO` e toque nele retorna `RESET_FAULT`.
4. Review Focus #3 (despertar do backlight sem disparo acidental): após `screenDimSec * 1000` em `IDLE`, `isDimmed() == true` e `backlightPct() == 15`; um toque exatamente no centro do botão `ENCHER AGORA` retorna `UiCommand::NONE`, acorda `isDimmed() == false` (`backlightPct() == 100`); somente um **segundo** toque dispara `MANUAL_FILL`.
5. Auto-despertar por evento: enquanto `isDimmed() == true`, se `fsm.state` muda para `FILLING` ou `FAULT_TIMEOUT`, `tick()` acorda imediatamente `backlightPct() == 100`. Com `screenDimSec == 0` ("Sempre ON"), nunca escurece.
6. Rollover de `uint32_t` (Review Focus #2): inatividade atravessando `0xFFFFFFFFu -> 0` escurece exatamente após `screenDimSec * 1000`.
7. Navegação e edição em `CONFIG` (páginas 0 e 1): botões `-`/`+` ajustam `workingCfg` via helpers de `config.h` e retornam `CONFIG_CHANGED`; `SALVAR E VOLTAR` retorna `SAVE_AND_EXIT_CONFIG` e volta para `MAIN`.

- [ ] **Step 2: Executar o teste para confirmar que falha**

Run: `g++ -std=c++17 -Ilib/refiller_core tests/test_ui_model.cpp lib/refiller_core/config.cpp lib/refiller_core/refiller_fsm.cpp lib/refiller_core/ui_model.cpp -o /tmp/test_ui && /tmp/test_ui`
Expected: FAIL (`ui_model.h: No such file or directory`).

- [ ] **Step 3: Implementar `lib/refiller_core/ui_model.h` e `lib/refiller_core/ui_model.cpp`**

Usar layout de 2 páginas em `CONFIG` (Página 0: `Timeout Auto`, `Timeout Manual`, `Potência PWM`, `Driver`; Página 1: `Debounce`, `Cooldown`, `Descanso Tela`, ações `Testar 2s` / `Calibrar` / `Padrão`) com barra inferior fixa (`< PAG >` e `SALVAR`), garantindo altura `>= 48 px` em todo botão tocável.

- [ ] **Step 4: Executar todos os testes nativos e confirmar passagem**

Run: `g++ -std=c++17 -Ilib/refiller_core tests/test_ui_model.cpp lib/refiller_core/config.cpp lib/refiller_core/refiller_fsm.cpp lib/refiller_core/ui_model.cpp -o /tmp/test_ui && /tmp/test_ui`
Expected: `test_ui_model OK` (exit code 0).

- [ ] **Step 5: Commit**

```bash
git add lib/refiller_core/ui_model.h lib/refiller_core/ui_model.cpp tests/test_ui_model.cpp
git commit -m "feat: add 320x240 touch UI model, config pagination, and safe backlight dimming"
```

---

### Task 4: Camada de Persistência NVS e Driver de Hardware ESP32 (`src/storage_nvs`, `src/hw_driver`)

**Files:**
- Create: `src/storage_nvs.h`
- Create: `src/storage_nvs.cpp`
- Create: `src/hw_driver.h`
- Create: `src/hw_driver.cpp`

**Interfaces:**
- Consumes: `include/pins.h`, `RefillerConfig` e `TouchCalibration` (`lib/refiller_core/config.h`), `SensorInput` (`lib/refiller_core/refiller_fsm.h`).
- Produces:
  - `src/storage_nvs.h`:
    - `RefillerConfig loadConfigNvs();`
    - `void saveConfigNvs(const RefillerConfig& cfg);`
    - `TouchCalibration loadTouchCalNvs();`
    - `void saveTouchCalNvs(const TouchCalibration& cal);`
    - `void clearAllNvs();`
  - `src/hw_driver.h`:
    - `void hwInit(const RefillerConfig& cfg);` *(configura bomba desligada antes de habilitar saída, `PIN_FLOAT_HIGH` em `INPUT_PULLUP`, `PIN_FLOAT_LOW` em `INPUT`, LEDC canal 0 na bomba a 1 kHz / 8 bits, LEDC canal 1 no backlight `GPIO 21` a 5 kHz / 8 bits, e Task WDT de `8 s`)*
    - `SensorInput hwReadSensors();`
    - `void hwApplyPump(bool on, uint8_t dutyPct, bool activeHigh);` *(quando `dutyPct == 100`, aplica nível lógico pleno compatível com relé; quando `on == false`, aplica nível inativo pleno)*
    - `void hwSetBacklight(uint8_t pct);`
    - `void hwFeedWatchdog();`
    - `void hwSetWatchdogEnabled(bool enabled);` *(pausa o WDT durante a calibração bloqueante de 4 cantos do touch, garantindo bomba desligada antes)*

- [ ] **Step 1: Implementar `src/storage_nvs.h` e `src/storage_nvs.cpp`**

Usar namespace NVS `"refiller"` via `Preferences`. `loadConfigNvs()` lê cada campo com fallback de `defaultConfig()` e devolve `clampConfig(cfg)`. `saveTouchCalNvs()` armazena `cal.data` (16 bytes via `putBytes`) e flag `cal_ok`.

- [ ] **Step 2: Implementar `src/hw_driver.h` e `src/hw_driver.cpp`**

Garantir ordem segura em `hwInit()`: definir estado inativo da bomba (`hwApplyPump(false, ...)`) logo na inicialização do canal LEDC no `PIN_PUMP` (`GPIO 27`); inicializar `esp_task_wdt_init(8, true)` e `esp_task_wdt_add(NULL)`. Em `hwReadSensors()`, retornar `lowFloatClosed = (digitalRead(PIN_FLOAT_LOW) == LOW)` e `highFloatClosed = (digitalRead(PIN_FLOAT_HIGH) == LOW)`.

- [ ] **Step 3: Verificar sintaxe e compilação (ou checagem de cabeçalhos se PlatformIO estiver instalado)**

Run: `if command -v pio >/dev/null; then pio run -e cyd_ili9341; else g++ -std=c++17 -fsyntax-only -Iinclude -Ilib/refiller_core tests/test_config.cpp tests/test_refiller_fsm.cpp tests/test_ui_model.cpp; fi`
Expected: Compilação sem erros (exit code 0).

- [ ] **Step 4: Commit**

```bash
git add src/storage_nvs.h src/storage_nvs.cpp src/hw_driver.h src/hw_driver.cpp
git commit -m "feat: add NVS Preferences storage and safe ESP32 CYD hardware driver"
```

---

### Task 5: Driver Gráfico `LovyanGFX`, Renderização Touch e Integração (`src/display_cyd`, `src/main.cpp`)

**Files:**
- Create: `src/display_cyd.h`
- Create: `src/display_cyd.cpp`
- Create: `src/main.cpp`

**Interfaces:**
- Consumes: `include/pins.h`, `lib/refiller_core/{config,refiller_fsm,ui_model}.h`, `src/storage_nvs.h`, `src/hw_driver.h`.
- Produces:
  - `src/display_cyd.h`:
    - `void displayInit(const TouchCalibration& cal);`
    - `bool displayReadTouch(int16_t& x, int16_t& y);` *(com debounce de toque de `200 ms` para evitar duplo disparo)*
    - `TouchCalibration displayRunCalibration();` *(rotina de 4 cantos com `calibrateTouch()` do `LovyanGFX`; chamador garante bomba desligada e `hwSetWatchdogEnabled(false)` antes, reativando após concluir)*
    - `void displayRender(const UiController& ui, const FsmSnapshot& fsm, const RefillerConfig& cfg, bool forceRedraw);`

- [ ] **Step 1: Implementar `src/display_cyd.h` e `src/display_cyd.cpp`**

Configurar classe `LGFX : public lgfx::LGFX_Device` usando os pinos de `include/pins.h`, alternando `lgfx::Panel_ST7789` (quando `CYD_PANEL_ST7789` definido) e `lgfx::Panel_ILI9341` (padrão), com `lgfx::Touch_XPT2046` em `VSPI` (`TOUCH_SCLK=25`, `TOUCH_MOSI=32`, `TOUCH_MISO=39`, `TOUCH_CS=33`, `TOUCH_IRQ=36`) e rotação paisagem (`rotation = 1`). Renderizar `SCREEN_MAIN` (banner colorido por `RefillerState`, status das 2 boias, cronômetro `XXs / YYs` durante `FILLING`, botões obtidos de `UiController::getActiveButtons()`), `SCREEN_CONFIG` (valores atuais + botões `-`/`+`/navegação) e tela de aviso durante `SCREEN_CALIBRATE`. Evitar flicker redesenhando apenas quando estado, segundos, página ou parâmetros mudarem (ou `forceRedraw == true`).

- [ ] **Step 2: Implementar `src/main.cpp`**

No `setup()`: carregar `cfg = loadConfigNvs()` e `cal = loadTouchCalNvs()`; chamar `hwInit(cfg)`, `displayInit(cal)`, instanciar `RefillerFsm` e `UiController`. Se `ui.currentScreen() == ScreenId::CALIBRATE`, garantir bomba desligada, chamar `hwSetWatchdogEnabled(false)`, rodar `displayRunCalibration()`, reativar `hwSetWatchdogEnabled(true)`, salvar em NVS e chamar `ui.onCalibrationComplete(millis())`.
No `loop()`: ler sensores (`hwReadSensors()`), avançar `fsm.tick()`, aplicar saída da bomba (`hwApplyPump(...)`), atualizar `ui.tick()` e brilho (`hwSetBacklight(...)`), ler toque (`displayReadTouch()`), despachar `UiCommand` para `fsm` e `storage_nvs` (inclusive `START_CALIBRATE` com bomba desligada e WDT suspenso durante a rotina), renderizar `displayRender(...)` e alimentar `hwFeedWatchdog()`.

- [ ] **Step 3: Verificar compilação do firmware e suíte completa de testes nativos**

Run:
```bash
g++ -std=c++17 -Wall -Wextra -Ilib/refiller_core tests/test_config.cpp lib/refiller_core/config.cpp -o /tmp/test_config && /tmp/test_config && \
g++ -std=c++17 -Wall -Wextra -Ilib/refiller_core tests/test_refiller_fsm.cpp lib/refiller_core/config.cpp lib/refiller_core/refiller_fsm.cpp -o /tmp/test_fsm && /tmp/test_fsm && \
g++ -std=c++17 -Wall -Wextra -Ilib/refiller_core tests/test_ui_model.cpp lib/refiller_core/config.cpp lib/refiller_core/refiller_fsm.cpp lib/refiller_core/ui_model.cpp -o /tmp/test_ui && /tmp/test_ui && \
if command -v pio >/dev/null; then pio run -e cyd_ili9341 && pio run -e cyd_st7789; fi
```
Expected: Todos os testes nativos com `OK` e (quando `pio` disponível) ambos os ambientes `cyd_ili9341` e `cyd_st7789` com `[SUCCESS]`.

- [ ] **Step 4: Commit**

```bash
git add src/display_cyd.h src/display_cyd.cpp src/main.cpp
git commit -m "feat: add LovyanGFX CYD touch UI rendering and main firmware loop"
```

---

### Task 6: Guia Prático de Montagem Física, Elétrica e Calibração em Bancada (`docs/montagem-hardware.md`)

**Files:**
- Create: `docs/montagem-hardware.md`
- Modify: `README.md` (adicionar link para o guia de montagem e instruções de compilação/gravação)

**Interfaces:**
- Consumes: `docs/superpowers/specs/2026-12-25-abastecedor-dolce-gusto-design.md`, `include/pins.h`, `platformio.ini`.
- Produces: guia operacional completo de bancada em português (pt-BR) para qualquer pessoa reproduzir o projeto open-source.

- [ ] **Step 1: Escrever `docs/montagem-hardware.md`**

Incluir, de forma direta e verificável com checklists:
1. Modificação da bombinha elétrica de galão (remoção da bateria 18650 e placa original, teste de polaridade do motor em 5V com água, soldagem do diodo `1N4007` em antiparalelo — faixa prata no `+`).
2. Preparação das 2 mini boias ZP4510 na orientação *fail-safe* (como testar com multímetro em continuidade antes de montar na tampa: flutuador embaixo = bipa/`LOW`; flutuador em cima = abre/`HIGH`).
3. Esquema pino-a-pino nos conectores `CN1` e `P3` da `ESP32-2432S028R`, destacando em aviso o resistor pull-up `10 kΩ` obrigatório no `GPIO 35`, o pull-down `10 kΩ` no `GPIO 27`, o capacitor `470–1000 µF` no barramento 5V e a proibição de ligar algo no `GPIO 21` (`P3` pino 4).
4. Furação da tampa da Dolce Gusto Genio S Basic (3 furos, vedação da haste da boia inferior com silicone atóxico, quebra de ar da mangueira acima da boia superior e longe dos flutuadores).
5. Gravação inicial do firmware (`pio run -e cyd_ili9341 -t upload` ou `cyd_st7789`), calibração do touch na tela e checklist de testes em bancada (teste de fio solto = bomba desligada, teste `2s` na tela, cronometrar enchimento real 25%→85% e ajustar `Timeout Auto` para ~1,3× esse tempo pela própria tela).

- [ ] **Step 2: Atualizar `README.md` com o link para `docs/montagem-hardware.md` e comandos de build/testes**

- [ ] **Step 3: Verificar links e integridade dos arquivos markdown**

Run: `ls -la README.md LICENSE .gitignore docs/montagem-hardware.md docs/superpowers/specs/2026-12-25-abastecedor-dolce-gusto-design.md docs/superpowers/plans/2026-12-25-abastecedor-dolce-gusto.md`
Expected: Todos os arquivos presentes e listados sem erro.

- [ ] **Step 4: Commit**

```bash
git add docs/montagem-hardware.md README.md
git commit -m "docs: add hardware assembly guide and update README with build/test instructions"
```
