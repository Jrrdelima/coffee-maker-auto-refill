# Design: Abastecedor Automático de Água para Dolce Gusto Genio S Basic (com Tela Touch)

**Data:** 2026-12-25  
**Status:** Pronto para aprovação  
**Tamanho:** Projeto completo (hardware, elétrica, mecânica na tampa, interface touch e firmware ESP32)

---

## 1. Intenção e Porquê

O reservatório de água da **Nescafé Dolce Gusto Genio S Basic** tem capacidade reduzida (~800 ml), exigindo reabastecimento manual frequente. O objetivo deste projeto é automatizar o enchimento desse reservatório a partir de um galão de água mineral (10L ou 20L), mantendo a mecânica e a fiação enxutas (**2 mini boias + bombinha de galão + 1 driver**), mas com **controle, diagnóstico e toda a configuração feitos diretamente em uma tela touch ESP32**, sem precisar plugar o aparelho no computador após a gravação inicial do firmware.

---

## 2. Objetivos, Não-Objetivos e Anti-Objetivos

### Objetivos
- Manter o reservatório abastecido automaticamente com histerese usando **2 mini boias magnéticas**: liga a bomba quando o nível cai abaixo de ~25% e desliga ao atingir ~85%.
- **Operação e ajuste 100% pela tela touch** (após a gravação inicial do firmware): ver status, leitura ao vivo das boias, pausar para lavar o tanque, acionar enchimento manual, limpar falhas e ajustar todos os tempos/parâmetros com salvamento em memória não-volátil (NVS).
- Proteger contra **galão vazio / bomba rodando a seco** via timeout configurável de enchimento com trava de erro.
- Proteger contra **fio rompido, tampa desconectada ou leitura contraditória** usando lógica *fail-safe* (qualquer falha elétrica de boia mantém a bomba desligada).
- Manter a praticidade de lavar o reservatório: nada colado nas paredes do tanque — mangueira e boias ficam presas à tampa furada, com botão **Pausar** na tela para retirar a tampa sem disparar a bomba.
- Utilizar apenas materiais **grau alimentício** em contato com a água potável.

### Não-Objetivos (fora do escopo da v1)
- Wi-Fi, interface web, alertas no celular (Telegram/WhatsApp) ou integração com Home Assistant *(o hardware do ESP32 já permite adicionar isso em firmware futuro sem mexer na fiação)*.
- Medição contínua de nível em porcentagem ou sensor dedicado no galão de 10/20L *(galão vazio é inferido pelo timeout de enchimento)*.
- 3ª boia de emergência ou ladrão hidráulico *(risco mecânico residual de travamento físico da boia superior aceito pelo dono do projeto em favor de manter exatamente 2 boias, mitigado por timeouts ajustáveis na tela)*.
- Qualquer modificação elétrica ou automação interna da cafeteira.

### Anti-Objetivos (cenários inaceitáveis)
- **Bomba disparar sem querer** no boot/reset do ESP32, ao desconectar o cabo da tampa ou enquanto o sistema estiver em modo `PAUSED`.
- **Bomba queimada rodando a seco** por horas quando o galão acabar.
- **Contaminação ou alteração de sabor da água** (uso de bomba não alimentícia ou sondas condutivas com eletrólise).
- **Exposição a tensão da rede (110/220V AC)** na montagem — todo o circuito montado opera em **5V DC** a partir de fonte comercial fechada.

---

## 3. Restrições

- **Cafeteira:** Nescafé Dolce Gusto Genio S Basic (reservatório removível de plástico translúcido, ~800 ml).
- **Modificação física:** a tampa do reservatório **será furada** para passagem da mangueira e fixação das 2 boias.
- **Hidráulica:** posicionamento do galão, passagem da mangueira e prevenção de efeito sifão ficam sob responsabilidade direta do dono do projeto.
- **Controlador com tela touch:** **ESP32-2432S028R** (*Cheap Yellow Display* / CYD 2,8" com touch resistivo), a ser incluído na lista de compras.
- **Bomba:** bomba elétrica recarregável de galão (10/20L), modificada para acionar diretamente o motor DC interno (sem bateria e sem placa de botão original).
- **Alimentação:** fonte comercial fechada única de **5V DC ≥ 2A** (recomendado **5V 3A** por alimentar tela + ESP32 + motor simultaneamente).

---

## 4. Abordagens Consideradas

### 4.1 Sensores de nível
1. **2 mini boias magnéticas de polipropileno (PP) na tampa *(Escolhida)*:**
   - *Trade-offs:* baixíssimo custo (~R\$ 10–15 cada), alta confiabilidade, imune a umidade/bolhas/transparência e deixa o corpo do reservatório livre para lavar. Exige peças em PP grau alimentício e haste para a boia inferior; mantém risco mecânico residual caso a boia superior trave fisicamente para baixo (aceito pelo dono e mitigado por timeout justo).
2. **2 sensores capacitivos externos sem contato (`XKC-Y25`):**
   - *Trade-offs:* zero contato com água, mas mais caros e complicam a remoção do reservatório curvo da Genio S Basic.
3. **Sensor de distância na tampa (`VL53L0X` / ultrassônico) + boia de emergência:**
   - *Trade-offs:* zona morta em tanque raso, condensação e reflexo em água limpa, ainda exigindo boia de corte.
4. *(Descartada)* **Sondas metálicas condutivas:** descartadas por eletrólise/oxidação na água potável.

### 4.2 Bomba d'água
1. **Bomba elétrica de galão modificada (acionamento direto do motor interno) *(Escolhida)*:**
   - *Trade-offs:* vazão suave (~1–1,5 L/min, sem respingos em 800 ml), grau alimentício, mangueira de silicone e encaixe no galão inclusos, e alimentação única em **5V**. Exige abrir a carcaça para ligar 2 fios direto no motor.
2. **Bomba 12V de limpador de para-brisa *(Descartada)*:**
   - *Trade-offs:* pressão/vazão excessivas para 800 ml, não autoescorvante e não grau alimentício.

### 4.3 Controlador e interface
1. **Sem ESP32 (1 boia + relé) *(Descartada)*:** sem histerese e sem timeout contra bomba seca.
2. **ESP32 sem tela (LED + botão `BOOT`) *(Superada)*:** exigia plugar no PC para mudar tempos e dava feedback limitado por piscadas de LED.
3. **ESP32-2432S028R (CYD 2,8" com touch resistivo) *(Escolhida)*:** fácil de comprar no Brasil (inclusive em kits com case plástico), tem exatamente os **3 GPIOs livres** necessários nos conectores `CN1` e `P3`, touch resistivo funciona mesmo com dedo úmido perto da cafeteira, e permite controle e configuração 100% na tela. *(Preferida sobre a versão capacitiva `2432S028C` por ter pinagem padronizada entre lotes.)*

---

## 5. Especificação Técnica

> **Nota sobre decisões:** o usuário definiu a cafeteira, a tampa furada, a bombinha de galão, exatamente 2 boias (aceitando o risco mecânico residual), o ESP32 com tela touch na lista de compras e a configuração 100% pela tela sem PC. A escolha exata da placa (`ESP32-2432S028R`), a pinagem, os resistores/proteções elétricas, a lógica *fail-safe*, o estado `PAUSED` e os detalhes das telas abaixo são **decisões do arquiteto**.

### 5.1 Lista de Compras (BOM)

| Item | Qtd | Termo sugerido para busca (Mercado Livre) / Observação |
|---|---|---|
| **ESP32-2432S028R (CYD 2,8" touch resistivo)** | 1 | Buscar: `ESP32 2432S028R 2.8 touch` (de preferência kit já com case plástico/acrílico; conferir no anúncio se é o modelo **R** resistivo com conectores `CN1` e `P3`) |
| **Bomba elétrica de galão 10/20L** | 1 | Qualquer modelo padrão USB recarregável (abrir e ligar direto no motor interno 3,7V–5V DC, descartando bateria e placa original) |
| **Mini sensor de nível boia vertical em PP** | 2 | Buscar: `mini sensor nivel agua boia polipropileno ZP4510` (grau alimentício, ~45 mm, contato reversível) |
| **Módulo driver MOSFET *logic-level* 3,3V** *(ou Módulo Relé 5V)* | 1 | **Preferência (decisão do arquiteto):** buscar `modulo mosfet LR7843` ou `modulo mosfet D4184 optoacoplador` (silencioso, compatível com 3,3V e permite ajustar potência PWM na tela para motor 3,7V). Alternativa: `modulo rele 5v 1 canal optoacoplador` |
| **Fonte 5V DC 3A (ou ≥ 2A regulada)** | 1 | Fonte fechada comercial 5V 3A + cabo/conector para derivar 5V para a placa e para o driver da bomba |
| **Cabo JST 1,25 mm (MX 1.25) 4 vias** | 2 | A CYD normalmente acompanha apenas 1 cabinho; comprar 1 extra para usar `CN1` e `P3` sem soldar na placa |
| **Conector destacável 4 vias (ex.: JST SM ou XH)** | 1 par | Para poder desconectar o chicote da tampa facilmente quando quiser |
| **Resistor `10 kΩ` (1/4W)** | 2 | 1x **pull-up obrigatório** no `GPIO 35` (não tem pull-up interno) + 1x pull-down no `GPIO 27` (apenas para driver ativo-alto; em relé ativo-baixo, usar como pull-up para `3.3V`) |
| **Diodo `1N4007` ou `1N5819`** | 1 | Diodo *flyback* em antiparalelo nos terminais do motor |
| **Capacitor eletrolítico `470 µF` a `1000 µF` (10V/16V)** | 1 | Desacoplamento no barramento 5V próximo à alimentação da CYD (evita queda de tensão/reset quando a bomba parte) |
| **Haste/tubo rígido grau alimentício (PP ou inox 304)** | 1 (~15 cm) | Para descer a boia inferior até ~25% da altura interna do tanque |
| **Silicone atóxico/neutro + fios finos (22–24 AWG)** | 1 kit | Vedação dos fios na ponta da haste da boia inferior e chicote |

### 5.2 Arquitetura Elétrica e Pinagem na `ESP32-2432S028R` *(Decisão do arquiteto)*

A `ESP32-2432S028R` expõe **exatamente 3 GPIOs livres** nos conectores traseiros `CN1` e `P3` (todos os demais pinos são usados pelo display SPI, touch XPT2046, SD card, LED RGB e backlight `GPIO 21` — **nunca usar `GPIO 21` do `P3`, pois ele controla o brilho da tela**).

```text
Fonte 5V (3A)
 ├──(+5V)──┬──► Módulo MOSFET LR7843 (VIN / DC+)
 │         ├──► Motor Bomba (+) ◄──┐ (faixa prata/cátodo)
 │         │                       ├─ Diodo 1N4007 (antiparalelo nos terminais do motor)
 │         │    Motor Bomba (-) ───┴──► Módulo MOSFET LR7843 (OUT- / LOAD-)
 │         │    (low-side; com relé 5V: +5V -> COM, NO -> Motor (+), Motor (-) -> GND)
 │         │
 │         ├──► CYD alimentação 5V (direto via USB ou pino 5V do conector P1)
 │         │
 │         └──► (+) [Cap 470–1000µF 16V em PARALELO / shunt] (-) ──┐
 │                                                                │
 └──(GND)──┬──► Retorno do Cap (-) ◄──────────────────────────────┘
           ├──► GND Módulo MOSFET/Relé (GND / DC-)
           ├──► GND CYD (CN1 pino 4 / P3 pino 1 / P1 GND)
           ├──► Resistor 10kΩ pull-down do GPIO 27 (apenas para driver ativo-alto)
           └──► Comum (1 fio de cada mini boia)

Conector CN1 da CYD (JST 1,25 mm - 4 vias):
  Pino 1: 3.3V    ──► [Resistor 10kΩ pull-up] ──► nó do GPIO 35 (Boia Inferior)
  Pino 2: GPIO 27 ──► Sinal do Driver da Bomba (+ [Resistor 10kΩ pull-down para GND — apenas para driver ativo-alto])
  Pino 3: GPIO 22 ──► Boia SUPERIOR (~85%)  [INPUT_PULLUP interno]
  Pino 4: GND     ──► GND comum

Conector P3 da CYD (JST 1,25 mm - 4 vias):
  Pino 1: GND     ──► GND comum
  Pino 2: GPIO 35 ──► Boia INFERIOR (~25%)  [entrada pura, com pull-up externo 10kΩ para 3.3V!]
  Pino 3: GPIO 22 ──► (NÃO CONECTAR — já está em uso no CN1!)
  Pino 4: GPIO 21 ──► (NÃO CONECTAR — backlight da tela!)
```

**Regras elétricas obrigatórias:**
1. **Potência da bomba separada da placa:** puxar `+5V` e `GND` do módulo driver **direto da fonte 5V**, nunca pelas trilhas finas da CYD nem pelo pino `3.3V` do `CN1`.
2. **Pull-up externo obrigatório no `GPIO 35`:** `GPIO 35` no ESP32 é *input-only* e **não possui pull-up interno**. Sem o resistor de `10 kΩ` para `3.3V`, a leitura da boia inferior fica flutuando.
3. **Sem conflito em `GPIO 22`:** na CYD, `GPIO 22` aparece fisicamente tanto em `CN1` quanto em `P3`; conectar apenas em um deles (no `CN1`).
4. **Proteção contra motor 3,7V em fonte 5V:** usando módulo MOSFET *logic-level*, o firmware aplica PWM configurável na tela (padrão **80%**, ~4,0V eficazes no motor). Se usar módulo relé, a tela permite alternar para modo `100% (Relé)` e deve-se validar na bancada o aquecimento do motor em 5V (ou colocar 1–2 diodos `1N5404` em série).
5. **Alojamento seco:** manter a CYD (no case) e o módulo driver em local seco na bancada, protegidos de respingos; até a tampa do reservatório vão apenas os fios de sinal 3,3V das 2 boias.

### 5.3 Lógica *Fail-Safe* das Boias *(Decisão do arquiteto)*

Girar os anéis flutuadores das mini boias de PP para trabalharem nesta orientação (`LOW` = contato fechado para GND; `HIGH` = contato aberto puxado para 3,3V pelo pull-up):

- **Boia Inferior (`GPIO 35`, ~25%):**
  - Água < 25% (flutuador baixo) → **FECHADA (`LOW`)** = *precisa encher*.
  - Água ≥ 25% (flutuador levantado) → **ABERTA (`HIGH`)**.
- **Boia Superior (`GPIO 22`, ~85%):**
  - Água < 85% (flutuador baixo) → **FECHADA (`LOW`)** = *espaço livre*.
  - Água ≥ 85% (flutuador levantado) → **ABERTA (`HIGH`)** = *cheio / parar imediatamente*.

| Boia Inferior (`GPIO 35`) | Boia Superior (`GPIO 22`) | Interpretação | Ação na Bomba |
|---|---|---|---|
| `LOW` | `LOW` | Tanque baixo (<25%) e topo livre | **LIGA** (`FILLING`) |
| `HIGH` | `LOW` | Faixa intermediária (25%–85%) | **MANTÉM** estado atual (histerese) |
| `HIGH` | `HIGH` | Tanque cheio (≥85%) **ou tampa desconectada** | **DESLIGA** (`IDLE`) |
| `LOW` | `HIGH` | **Leitura impossível** (fio da boia superior rompido ou boia travada) | **DESLIGA IMEDIATAMENTE** (`FAULT_SENSOR`) |

> **Risco residual documentado:** fio rompido, cabo desconectado ou boia superior travada aberta sempre falham de forma segura (bomba desligada). O único modo de falha não coberto eletricamente pelas 2 boias é a boia superior travar mecanicamente **fechada (`LOW`)** — risco aceito pelo usuário e mitigado por: (a) folga mecânica longe da parede curva do tanque, (b) timeout automático calibrável na tela e (c) timeout secundário mais curto após a boia inferior subir para `HIGH`, além de timeout curto separado para enchimento manual.

### 5.4 Montagem Mecânica na Tampa

Na tampa da Genio S Basic serão feitos **3 furos**:
1. **Mangueira de silicone:** ponta cortada **acima** da linha da boia superior (quebra de ar visível) e direcionada para longe dos flutuadores, para o jato não bater nas boias.
2. **Boia Superior:** fixada diretamente na tampa (porca original), atuando em ~85% do tanque.
3. **Boia Inferior:** montada na ponta de uma haste/tubo rígido de PP ou inox 304 (fios passando por dentro, ponta vedada com silicone atóxico), descendo até ~25% do fundo, afastada das paredes curvas do reservatório.

### 5.5 Máquina de Estados *(Decisão do arquiteto)*

```mermaid
stateDiagram-v2
    [*] --> IDLE
    IDLE --> FILLING: Boia Inf LOW + Boia Sup LOW por DEBOUNCE_START (após COOLDOWN)
    IDLE --> FILLING: Toque em ENCHER AGORA (se Boia Sup LOW, usa TIMEOUT_MANUAL)
    IDLE --> PAUSED: Toque em PAUSAR
    IDLE --> FAULT_SENSOR: Boia Inf LOW + Boia Sup HIGH por 1s

    FILLING --> IDLE: Boia Sup HIGH por 0,3s (cheio)
    FILLING --> PAUSED: Toque em PARAR / PAUSAR (fica pausado!)
    FILLING --> FAULT_TIMEOUT: Tempo ligado > timeout (auto / pós-inf / manual)
    FILLING --> FAULT_SENSOR: Boia Inf LOW + Boia Sup HIGH por 1s

    PAUSED --> IDLE: Toque em RETOMAR

    FAULT_TIMEOUT --> IDLE: Toque em RESETAR ERRO
    FAULT_SENSOR --> IDLE: Toque em RESETAR ERRO
```

**Detalhes importantes de proteção:**
- **Estado `PAUSED` persistente:** tocar em **PAUSAR** (a partir de `IDLE`) ou **PARAR** (durante `FILLING`) trava o sistema em `PAUSED` com bomba desligada até você tocar em **RETOMAR**. Assim você pode abortar um enchimento ou levantar a tampa para lavar o tanque sem a bomba religar sozinha segundos depois.
- **Três camadas de timeout:**
  1. `TIMEOUT_AUTO`: tempo máximo total do ciclo automático (padrão `60 s`, ajustável na tela).
  2. `TIMEOUT_POS_INF`: uma vez que a boia inferior sobe para `HIGH` (~25%) durante o enchimento automático, a bomba tem no máximo `TIMEOUT_AUTO × 0,85` para atingir o topo (evita rodar tempo extra se a boia superior travar).
  3. `TIMEOUT_MANUAL`: tempo máximo mais curto quando acionado por **ENCHER AGORA** (padrão `20 s`, ajustável na tela), protegendo caso o usuário acione manual com o tanque quase cheio.
- **Watchdog de hardware (ESP32 Task WDT):** `8 s` — qualquer travamento de firmware ou tela reinicia o ESP32 com a bomba desligada.

### 5.6 Interface Touch e Configurações na Tela *(Decisão do arquiteto)*

Orientação paisagem (**320×240**), botões grandes (altura ≥ 48 px) para toque confortável com dedo (inclusive úmido):

#### Tela 1 — Operação Principal
```text
+---------------------------------------+
|  DOLCE GUSTO         [● AUTO] [⚙ CFG] |
|                                       |
|    STATUS:  PRONTO (CHEIO)            |
|    (em enchimento: ENCHENDO 18s/60s)  |
|    Boia Sup: CHEIA   Boia Inf: SUBIU  |
|                                       |
|   [     ENCHER AGORA / PARAR     ]    |
|   [       PAUSAR / RETOMAR       ]    |
|   (em erro: [   RESETAR ERRO   ])     |
+---------------------------------------+
```
- **Banner de status colorido:** Verde (`PRONTO`), Azul (`ENCHENDO` + contador em segundos), Amarelo (`PAUSADO — seguro tirar tampa`), Vermelho (`ERRO: GALAO VAZIO / TIMEOUT` ou `ERRO: SENSOR BOIA`).
- **Descanso de brilho (backlight `GPIO 21`):** após o tempo configurado de inatividade em `IDLE`/`PAUSED`, reduz o brilho para ~15% (configurável até desligar); acende para 100% imediatamente no primeiro toque (o primeiro toque apenas acorda a tela, sem acionar botão por acidente!) ou quando a bomba entrar em `FILLING`/`FAULT_*`.

#### Tela 2 — Configurações (`⚙ CFG`, salvas em NVS `Preferences`)
*(Ao entrar em `CFG`, se a bomba não estiver rodando, o acionamento automático fica suspenso temporariamente até clicar em `SALVAR E VOLTAR`.)*

| Parâmetro na tela | Faixa / Opções | Padrão inicial | Para que serve |
|---|---|---|---|
| **Timeout Auto** | `20 s` – `180 s` (passo `5 s`) | `60 s` | Tempo máximo de enchimento automático antes de acusar galão vazio |
| **Timeout Manual** | `5 s` – `60 s` (passo `5 s`) | `20 s` | Limite de segurança para o botão `ENCHER AGORA` |
| **Potência Bomba (PWM)** | `50%` – `100%` (passo `5%`) | `80%` | Ajusta tensão/vazão no motor 3,7V via MOSFET (deixar `100%` se usar relé) |
| **Tipo de Driver** | `Ativo-ALTO` / `Ativo-BAIXO` | `Ativo-ALTO` | Adapta à polaridade do módulo MOSFET ou relé sem mexer no código |
| **Debounce Início** | `0,5 s` – `5,0 s` (passo `0,5 s`) | `1,5 s` | Filtro contra marolas antes de ligar a bomba |
| **Cooldown** | `5 s` – `60 s` (passo `5 s`) | `10 s` | Espera mínima após desligar a bomba |
| **Descanso de Tela** | `30 s` / `60 s` / `120 s` / `Sempre ON` | `60 s` | Tempo ocioso para reduzir brilho do backlight |
| **Ações de Manutenção** | `Calibrar Touch` / `Testar Bomba (2s)` / `Padrão Fábrica` | — | Calibra os 4 cantos do touch resistivo e testa o motor na bancada |

#### Fluxo de Primeiro Uso (Calibração do Touch)
- No primeiro boot (quando não houver calibração salva em NVS), abre automaticamente a tela de calibração de 4 cantos do touch resistivo (`XPT2046`) e salva os coeficientes em NVS. Pode ser refeita a qualquer momento em `⚙ CFG → Calibrar Touch`.

---

## 6. O que Fica a Cargo da Implementação

- Escolha da pilha gráfica e ambiente de build (ex.: PlatformIO ou Arduino IDE + `LovyanGFX` ou `TFT_eSPI` + `XPT2046_Touchscreen` + `Preferences`).
- Identificação no lote físico recebido da `ESP32-2432S028R` se o controlador do display é `ILI9341` (lote clássico 1 USB) ou `ST7789` (lotes recentes 2 USBs) na hora da gravação inicial do firmware.
- Medição da altura interna real do reservatório da Genio S Basic com régua para cortar a haste da boia inferior no ponto exato (~25% do fundo).
- Teste inicial em bancada com água para medir o tempo real de enchimento de 25% → 85% e ajustar `Timeout Auto` e `Potência Bomba` diretamente pela tela touch.
