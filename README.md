# Abastecedor Automático — Dolce Gusto Genio S Basic (ESP32 Touch)

Projeto open-source (hardware + firmware) para automatizar o abastecimento de água do reservatório (~800 ml) da cafeteira **Nescafé Dolce Gusto Genio S Basic** a partir de um galão de água mineral (10L/20L), utilizando uma placa **ESP32-2432S028R** (*Cheap Yellow Display* 2,8" touch), **2 mini boias magnéticas de polipropileno (PP)** na tampa e uma **bomba elétrica de galão** modificada em 5V.

Toda a operação (status, leitura ao vivo das boias, enchimento manual, pausa segura para lavar o tanque e reset de falhas) e **todas as configurações** (timeouts, potência PWM da bomba, polaridade do driver, debounce, cooldown, brilho e calibração do touch) são feitas **diretamente na tela touch**, salvas em memória não-volátil (NVS), sem precisar conectar ao PC após a gravação inicial.

## Documentação do Projeto (Superpowers)

- **Especificação / Design completo:** [docs/superpowers/specs/2026-12-25-abastecedor-dolce-gusto-design.md](docs/superpowers/specs/2026-12-25-abastecedor-dolce-gusto-design.md)
- **Plano de Implementação:** [docs/superpowers/plans/2026-12-25-abastecedor-dolce-gusto.md](docs/superpowers/plans/2026-12-25-abastecedor-dolce-gusto.md)

## Resumo do Hardware

| Componente | Qtd | Detalhes |
|---|---|---|
| **ESP32-2432S028R** (CYD 2,8" touch resistivo) | 1 | Usa os 3 GPIOs livres nos conectores `CN1` (`GPIO 27`, `GPIO 22`) e `P3` (`GPIO 35`) |
| **Bomba elétrica de galão 10/20L** | 1 | Motor DC interno acionado direto via driver (sem bateria/botão original) |
| **Mini sensor de nível boia vertical em PP (ZP4510)** | 2 | Grau alimentício, montadas na tampa (~25% e ~85%) em lógica *fail-safe* |
| **Módulo MOSFET *logic-level* 3,3V** (`LR7843` / `D4184`) ou **Relé 5V** | 1 | MOSFET recomendado para controle PWM silencioso do motor 3,7V em fonte 5V |
| **Fonte 5V DC 3A** (ou ≥ 2A regulada) | 1 | Circuito inteiro opera em baixa tensão segura (5V DC) |
| **Resistores `10 kΩ`** | 2 | 1x pull-up obrigatório no `GPIO 35` + 1x pull-down no `GPIO 27` |
| **Diodo `1N4007` ou `1N5819` + Capacitor `470–1000 µF`** | 1 cada | Proteção *flyback* no motor e desacoplamento 5V da placa |
| **Cabo JST 1,25 mm 4 vias** | 2 | Conexão limpa em `CN1` e `P3` sem solda direta na CYD |

## Segurança e Lógica *Fail-Safe*

- **Fio rompido ou tampa desconectada:** ambas as boias usam lógica onde circuito aberto (`HIGH`) bloqueia o enchimento — nunca resulta em disparo acidental.
- **Leitura contraditória** (`Boia Inf LOW` + `Boia Sup HIGH` por ≥ 1 s): trava em `FAULT_SENSOR` com a bomba desligada.
- **Galão vazio:** proteção por timeout em 3 camadas (automático, pós-boia-inferior e manual) trava em `FAULT_TIMEOUT`.
- **Lavagem do tanque:** botão **PAUSAR** na tela trava em `PAUSED` para levantar a tampa sem a bomba ligar sozinha.

## Licença

Distribuído sob a licença **MIT** — veja [LICENSE](LICENSE) para detalhes. Uso livre para estudar, montar, modificar e compartilhar.
