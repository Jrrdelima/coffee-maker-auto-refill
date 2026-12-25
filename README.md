# Abastecedor Automático de Água para Cafeteiras (ESP32 Touch)

Projeto open-source (hardware + firmware) para automatizar o abastecimento do reservatório de água de **qualquer cafeteira com reservatório manual/removível** (Dolce Gusto, Nespresso, Três Corações, Oster, Philco, Arno, máquinas espresso domésticas, etc.) a partir de um galão de água mineral (10L/20L), utilizando uma placa **ESP32-2432S028R** (*Cheap Yellow Display* 2,8" touch), **2 mini boias magnéticas de polipropileno (PP)** na tampa e uma **bomba elétrica de galão** modificada em 5V.

A montagem mecânica de referência do projeto utiliza a **Nescafé Dolce Gusto Genio S Basic (~800 ml)**, bastando ajustar a altura da haste da boia inferior e o posicionamento dos furos na tampa para outros modelos de reservatório.

Toda a operação (status, leitura ao vivo das boias, enchimento manual, pausa segura para lavar o tanque e reset de falhas) e **todas as configurações em 3 páginas** (timeouts, potência PWM da bomba, polaridade do driver, debounce, cooldown, brilho automático, teste de 2s e calibração do touch) são feitas **diretamente na tela touch**, salvas em memória não-volátil (NVS), sem precisar conectar ao PC após a gravação inicial.

## Documentação do Projeto

- **Esquema Elétrico Visual (SVG) e Guia Interativo de Bancada (HTML):** [docs/esquema-eletrico.svg](docs/esquema-eletrico.svg) • [docs/esquema-eletrico.html](docs/esquema-eletrico.html) *(abra no navegador para destacar cada circuito individualmente e marcar o checklist)*
- **Guia Prático de Montagem Física, Elétrica e Calibração em Bancada:** [docs/montagem-hardware.md](docs/montagem-hardware.md)
- **Especificação / Design completo:** [docs/superpowers/specs/2026-12-25-abastecedor-dolce-gusto-design.md](docs/superpowers/specs/2026-12-25-abastecedor-dolce-gusto-design.md)
- **Plano de Implementação:** [docs/superpowers/plans/2026-12-25-abastecedor-dolce-gusto.md](docs/superpowers/plans/2026-12-25-abastecedor-dolce-gusto.md)

![Esquema Elétrico — ESP32-2432S028R CYD + LR7843 + 2 Boias ZP4510](docs/esquema-eletrico.svg)

## Resumo do Hardware e Pinagem

| Componente | Qtd | Detalhes |
|---|---|---|
| **ESP32-2432S028R** (CYD 2,8" touch resistivo) | 1 | Usa os 3 GPIOs livres definidos em [`include/pins.h`](include/pins.h): `CN1` (`GPIO 27`, `GPIO 22`) e `P3` (`GPIO 35`). **Nunca ligar nada no `GPIO 21`** (`P3` pino 4 — backlight PWM) nem duplicar o `GPIO 22` no `P3` pino 3 |
| **Bomba elétrica de galão 10/20L** | 1 | Motor DC interno acionado direto via driver (sem bateria `18650` nem placa original) |
| **Mini sensor de nível boia vertical em PP (`ZP4510`)** | 2 | Grau alimentício, montadas na tampa (~25% e ~85%) em lógica *fail-safe* |
| **Módulo MOSFET optoacoplado `LR7843`** *(ou `D4184` / Relé 5V)* | 1 | MOSFET recomendado para controle PWM silencioso do motor `3,7V` em fonte `5V` (com relé, ajustar `Potencia PWM` para `100%` e `Polaridade` na tela) |
| **Fonte chaveada `5V DC 3A`** (plug P4 `5,5×2,1 mm`) | 1 | Circuito inteiro opera em baixa tensão segura (`5V DC`) |
| **Resistores `10 kΩ` (1/4W)** | 2 | 1x **pull-up obrigatório** no `GPIO 35` para `3.3V` + 1x pull-down `10 kΩ` para `GND` no `GPIO 27` (apenas para driver ativo-alto; em relé ativo-baixo, omitir o pull-down e usar pull-up `10 kΩ` para `3.3V`) |
| **Diodo `1N4007` + Capacitor `1000 µF 16V`** *(ou `470 µF`)* | 1 cada | `1N4007` em antiparalelo no motor (faixa prata no `+`) e capacitor no barramento `5V` próximo à CYD |
| **Cabo JST 1,25 mm 4 vias** | 2 | Conexão limpa em `CN1` e `P3` sem solda direta na CYD |

## Compilação, Gravação e Testes

### 1. Testes unitários nativos (C++17 no PC, sem placa)

A lógica de configuração, máquina de estados (*fail-safe* + 3 camadas de timeout) e modelo de interface touch vive em [`lib/refiller_core/`](lib/refiller_core/) e pode ser validada diretamente com `g++`:

```bash
g++ -std=c++17 -Wall -Wextra -Werror -Ilib/refiller_core tests/test_config.cpp lib/refiller_core/config.cpp -o /tmp/test_config && /tmp/test_config
g++ -std=c++17 -Wall -Wextra -Werror -Ilib/refiller_core tests/test_refiller_fsm.cpp lib/refiller_core/refiller_fsm.cpp lib/refiller_core/config.cpp -o /tmp/test_refiller_fsm && /tmp/test_refiller_fsm
g++ -std=c++17 -Wall -Wextra -Werror -Ilib/refiller_core tests/test_ui_model.cpp lib/refiller_core/ui_model.cpp lib/refiller_core/config.cpp -o /tmp/test_ui_model && /tmp/test_ui_model
rm -f /tmp/test_config /tmp/test_refiller_fsm /tmp/test_ui_model
```

### 2. Gravação do firmware via PlatformIO

Os ambientes de build estão configurados em [`platformio.ini`](platformio.ini) usando `LovyanGFX`:

```bash
# Lote clássico da CYD (1 porta Micro-USB, controlador ILI9341)
pio run -e cyd_ili9341 -t upload

# Lotes recentes da CYD (2 portas USB: Micro-USB + USB-C, controlador ST7789)
pio run -e cyd_st7789 -t upload

# Monitor serial opcional (115200 bps)
pio device monitor -b 115200
```

> Veja na seção 5 do [guia de montagem](docs/montagem-hardware.md) a observação de bancada sobre inversão de cores em lotes `ST7789`, a calibração inicial do touch e o checklist completo com água.

## Interface Touch na Tela (`320×240`)

- **Tela Principal:** exibe status (`PRONTO (CHEIO)`, `AGUARDANDO`, `ENCHENDO (AUTO/MANUAL)`, `PAUSADO`, `ERRO: GALAO VAZIO`, `ERRO: SENSOR BOIA`), leitura ao vivo de `BOIA INF` e `BOIA SUP` (`BAIXO` / `OK`), cronômetro do enchimento e botões grandes (`ENCHER AGORA`, `PAUSAR` / `PARAR` / `RETOMAR`, `RESETAR ERRO`, `CFG`).
- **Configurações (`CFG` em 3 páginas, salvas em NVS):**
  - `PAG 1/3`: `Timeout Auto` (`20–180 s`), `Timeout Manual` (`5–60 s`), `Potencia PWM` (`50–100%`).
  - `PAG 2/3`: `Polaridade` (`ATIVO ALTO` / `ATIVO BAIXO`), `Debounce Inicio` (`0.5–5.0 s`), `Cooldown Bomba` (`5–60 s`).
  - `PAG 3/3`: `Brilho Auto` (`30 s` / `60 s` / `120 s` / `SEMPRE ON`), `TESTAR 2S`, `CALIBRAR` (touch `XPT2046`), `PADRAO`.

## Segurança e Lógica *Fail-Safe*

- **Fio rompido ou tampa desconectada:** ambas as boias usam lógica onde circuito aberto (`HIGH`) bloqueia o enchimento — nunca resulta em disparo acidental.
- **Leitura contraditória** (`Boia Inf LOW` + `Boia Sup HIGH` por ≥ 1 s): trava em `FAULT_SENSOR` (`ERRO: SENSOR BOIA`) com a bomba desligada.
- **Galão vazio:** proteção por timeout em 3 camadas (automático, pós-boia-inferior a 85% do `Timeout Auto` e manual) trava em `FAULT_TIMEOUT` (`ERRO: GALAO VAZIO`).
- **Lavagem do tanque:** botão **`PAUSAR`** na tela trava em `PAUSED` para desconectar o chicote e levantar a tampa sem a bomba ligar sozinha.
- **Watchdog de hardware:** `esp_task_wdt` de `8 s` reinicia a placa com a bomba desligada em caso de travamento.

## Licença

Distribuído sob a licença **MIT** — veja [LICENSE](LICENSE) para detalhes. Uso livre para estudar, montar, modificar e compartilhar.
