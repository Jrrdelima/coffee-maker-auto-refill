# Guia Prático de Montagem Física, Elétrica e Calibração em Bancada

Este guia descreve passo a passo como montar, ligar, gravar o firmware e calibrar em bancada o **Abastecedor Automático de Água com ESP32 Touch (`ESP32-2432S028R`)**.

O projeto serve para **qualquer cafeteira com reservatório de água manual/removível** (como Dolce Gusto, Nespresso, Três Corações, Oster, Philco, Arno e máquinas espresso domésticas). Ao longo das medidas mecânicas, a **Nescafé Dolce Gusto Genio S Basic (~800 ml)** é usada como **montagem de referência** — basta adaptar o comprimento da haste da boia inferior e a posição dos furos para o formato da tampa do seu reservatório.

> [!CAUTION]
> **Segurança elétrica e potabilidade:**
> - Todo o circuito montado opera em **5V DC** a partir de uma fonte comercial fechada e certificada. **Nunca** conecte tensão da rede elétrica (`110V/220V AC`) na placa, nos sensores ou na bomba.
> - Use **apenas componentes grau alimentício** em contato com a água (boias de polipropileno `PP`, mangueira de silicone, haste de `PP` ou aço inox `304`, e silicone neutro **atóxico** com cura total antes do uso).

---

## Lista de Materiais (BOM)

| Componente | Qtd | Especificação / Observação |
|---|---|---|
| **Placa controladora com tela** | 1 | `ESP32-2432S028R` (CYD 2,8" touch resistivo `XPT2046`, com conectores `CN1` e `P3`) + case plástico/acrílico |
| **Cabos JST 1,25 mm 4 vias** | 2 | Passo `1,25 mm` (`MX 1.25`), para ligar em `CN1` e `P3` sem soldar diretamente na CYD (a placa costuma vir com apenas 1 cabo) |
| **Módulo driver da bomba** | 1 | **Recomendado:** Módulo MOSFET optoacoplado `LR7843` (ou `D4184`), compatível com sinal `3,3V` e controle PWM. **Alternativa:** Módulo relé `5V` 1 canal com optoacoplador |
| **Fonte chaveada 5V DC** | 1 | **5V 3A** regulada com plug `P4` (`5,5 × 2,1 mm`) — alimenta simultaneamente a CYD, o driver e o motor |
| **Mini sensor de nível (boia vertical PP)** | 2 | Modelo `ZP4510` em polipropileno (grau alimentício, ~45 mm, contato reversível) |
| **Bomba elétrica de galão 10/20L** | 1 | Modelo USB recarregável comum (será modificada para ligar direto no motor interno em 5V) |
| **Resistores `10 kΩ` (1/4W)** | 2 | 1x **pull-up obrigatório** no `GPIO 35` + 1x pull-down no `GPIO 27` (apenas para driver ativo-alto; em relé ativo-baixo, usar como pull-up para `3.3V`) |
| **Diodo `1N4007`** | 1 | Proteção *flyback* em antiparalelo nos terminais do motor (alternativa: `1N5819`) |
| **Capacitor eletrolítico `1000 µF 16V`** | 1 | Ou `470 µF` (`10V`/`16V`) no barramento `5V` próximo à alimentação da CYD (evita quedas de tensão/reset na partida do motor) |
| **Conector destacável 4 vias** | 1 par | Ex.: `JST SM` ou `XH` 4 vias para desconectar facilmente a tampa ao lavar o reservatório |
| **Haste rígida grau alimentício** | 1 | Tubo de `PP` ou inox `304` (~15 cm para a Genio S Basic) para posicionar a boia inferior |
| **Fios finos + termo-retrátil + silicone atóxico** | 1 kit | Fios `22–24 AWG` flexíveis, espaguete termo-retrátil e silicone neutro atóxico (uso aquário/alimentício) |

---

## 1. Modificação da Bombinha Elétrica de Galão

A bombinha de galão original vem com uma bateria de lítio (`18650`) e uma plaquinha com botão. Como o controlador ESP32 precisa ligar e desligar o motor com precisão e segurança, removemos a eletrônica interna e ligamos dois fios diretamente ao motor DC.

### Passo a passo
1. **Abra a carcaça** da bomba elétrica de galão (geralmente há parafusos sob a tampa superior ou travas plásticas no corpo).
2. **Remova a bateria `18650` e a placa de controle/botão original** (desconectando ou dessoldando os fios do motor).
   - *Descarte a célula de lítio em ponto de coleta adequado; nunca perfure ou dê curto nos polos da bateria.*
3. **Identifique a polaridade correta do motor com água (teste rápido em `5V`):**
   - Solde temporariamente dois fios nos terminais do motor e mergulhe a entrada da bomba em uma vasilha com água limpa (com a mangueira de saída apontada de volta para a vasilha).
   - Encoste os fios brevemente em uma fonte `5V` (ou `3,7V–5V`):
     - Se a água sair pela mangueira superior com boa vazão, **marque** qual terminal recebeu `+5V` (positivo) e qual recebeu `GND` (negativo).
     - Se apenas borbulhar ou não puxar água, inverta os fios e confirme o sentido de bombeamento correto.
4. **Solde o diodo `1N4007` em antiparalelo nos terminais do motor:**
   - Posicione a **faixa prata (cátodo)** do `1N4007` soldada no terminal **`+` (positivo)** do motor.
   - Solde o lado sem faixa (**ânodo**) no terminal **`-` (negativo)** do motor.
   - *Por que isso é obrigatório?* Quando o MOSFET ou relé desliga o motor, a bobina gera um pico de tensão reversa que pode queimar o driver ou reiniciar o ESP32. O diodo em antiparalelo absorve esse pico com segurança.
5. **Solde o cabo definitivo de alimentação do motor** (2 vias, vermelho no `+` e preto no `-`), isole com termo-retrátil, passe pela abertura original do cabo USB/botão com alívio de tensão e feche a carcaça.

### Checklist — Bomba modificada
- [ ] Bateria `18650` e placa original totalmente removidas.
- [ ] Polaridade (`+` e `-`) testada com água e marcada nos fios.
- [ ] Diodo `1N4007` soldado diretamente no motor com a **faixa prata (cátodo) no `+`**.
- [ ] Sem curtos entre os terminais do motor e a carcaça metálica do motor.

---

## 2. Preparação das 2 Mini Boias `ZP4510` (Lógica *Fail-Safe*)

O firmware foi projetado em lógica ***fail-safe***: qualquer fio partido, mau contato ou conector da tampa desconectado resulta em leitura `HIGH` (circuito aberto), que **mantém a bomba desligada**.

Para isso funcionar, **ambas as boias** precisam operar exatamente na mesma orientação elétrica:
- **Flutuador EMBAIXO** (nível abaixo da boia) → **Contato FECHADO** (`LOW` / conectado ao `GND`).
- **Flutuador EM CIMA** (empurrado pela água) → **Contato ABERTO** (`HIGH` / puxado para `3,3V`).

### Como inverter o flutuador da `ZP4510` (se vier invertida)
Na maioria das mini boias `ZP4510`, o flutuador cilíndrico é preso por um pequeno anel-trava (`clip`/o-ring) na ponta da haste:
1. Retire o anel-trava com cuidado na ponta da haste.
2. Retire o cilindro flutuador, **gire-o 180°** (de cabeça para baixo) e recoloque na haste.
3. Reencaixe o anel-trava firmemente.

### Teste obrigatório com multímetro (antes de montar na tampa)
Coloque o multímetro na escala de **continuidade (bipe)** (ou resistência `Ω`) e conecte as pontas de prova nos dois fios da boia:

1. **Segure a boia na vertical, com a rosca para cima** (posição real de montagem na tampa) e deixe o flutuador cair pela gravidade (**embaixo**):
   - **Esperado:** multímetro **BIPA** (resistência próxima de `0 Ω` = contato fechado / `LOW`).
2. **Empurre o flutuador para cima** com o dedo até encostar no batente superior:
   - **Esperado:** multímetro **PARA DE BIPAR** (`OL` / circuito aberto = `HIGH`).
3. Repita o teste nas **2 boias** (`Boia Inferior` e `Boia Superior`). Se alguma funcionar ao contrário, inverta o cilindro flutuador na haste dessa boia.

### Tabela de operação *fail-safe*

| Boia Inferior (`GPIO 35`) | Boia Superior (`GPIO 22`) | Significado físico / elétrico | Ação do Firmware |
|---|---|---|---|
| `LOW` (fechada) | `LOW` (fechada) | Tanque abaixo de ~25% e topo livre | **LIGA bomba** (`FILLING`, após debounce) |
| `HIGH` (aberta) | `LOW` (fechada) | Nível intermediário (~25% a ~85%) | **MANTÉM** estado atual (histerese) |
| `HIGH` (aberta) | `HIGH` (aberta) | Tanque cheio (≥85%) **ou tampa desconectada** | **DESLIGA bomba** (`IDLE`) |
| `LOW` (fechada) | `HIGH` (aberta) | Leitura impossível (fio da boia sup. rompido ou boia travada) | **DESLIGA IMEDIATAMENTE** (`FAULT_SENSOR`) |

### Checklist — Boias `ZP4510`
- [ ] Boia Inferior testada na vertical: flutuador baixo = bipa; flutuador alto = aberto.
- [ ] Boia Superior testada na vertical: flutuador baixo = bipa; flutuador alto = aberto.

---

## 3. Esquema Elétrico e Pinagem (`CN1` e `P3` na `ESP32-2432S028R`)

A placa `ESP32-2432S028R` (CYD 2,8") utiliza quase todos os GPIOs internamente para o display SPI, controlador de toque `XPT2046`, cartão SD, LED RGB e backlight. Restam **apenas 3 GPIOs livres** nos conectores traseiros `CN1` e `P3` (conforme [`include/pins.h`](../include/pins.h)).

### Diagrama visual e versão interativa de bancada

> [!TIP]
> Para facilitar a soldagem na bancada, abra [`docs/esquema-eletrico.html`](esquema-eletrico.html) no navegador (PC ou celular): você pode clicar nos filtros para destacar **um circuito por vez** (`+5V`, `GND`, `GPIO 27/LR7843`, `Boia Superior`, `Boia Inferior`), marcar o checklist interativo e imprimir em PDF.

![Esquema Elétrico — ESP32-2432S028R CYD](esquema-eletrico.svg)

### Diagrama de interligação (texto)

```text
Fonte 5V 3A (Plug P4 5,5x2,1mm)
 ├──(+5V)──┬──► Driver MOSFET LR7843 (VIN / DC+)
 │         ├──► Motor Bomba (+) ◄──┐ (faixa prata/cátodo)
 │         │                       ├─ Diodo 1N4007 (antiparalelo nos terminais do motor)
 │         │    Motor Bomba (-) ───┴──► Driver MOSFET LR7843 (OUT- / LOAD-)
 │         │    (chaveamento low-side; com relé 5V: +5V -> COM, NO -> Motor (+), Motor (-) -> GND)
 │         │
 │         ├──► Alimentação 5V da CYD (direto via USB ou pino 5V do P1)
 │         │
 │         └──► (+) [Capacitor 1000µF 16V (ou 470µF) em PARALELO / shunt] (-) ──┐
 │                                                                              │
 └──(GND)──┬──► Retorno do Capacitor (-) ◄──────────────────────────────────────┘
           ├──► Driver MOSFET LR7843 (GND / DC-)
           ├──► GND da CYD (CN1 pino 4 / P3 pino 1 / P1 GND)
           ├──► Resistor 10 kΩ (pull-down do GPIO 27 — apenas para driver ativo-alto)
           └──► Fio comum (1 fio de cada mini boia, via conector destacável 4 vias)

Conector CN1 da CYD (JST 1,25 mm — 4 vias):
  Pino 1: 3.3V    ──► [Resistor 10 kΩ pull-up] ──► nó do GPIO 35 (P3 Pino 2 + Boia Inferior)
  Pino 2: GPIO 27 ──► Sinal do Driver (IN/PWM) + [Resistor 10 kΩ pull-down para GND (apenas para driver ativo-alto)]
  Pino 3: GPIO 22 ──► Boia SUPERIOR (~85%)  [INPUT_PULLUP interno no firmware]
  Pino 4: GND     ──► GND comum

Conector P3 da CYD (JST 1,25 mm — 4 vias):
  Pino 1: GND     ──► GND comum
  Pino 2: GPIO 35 ──► Boia INFERIOR (~25%)  [Nó com o pull-up 10 kΩ para 3.3V!]
  Pino 3: GPIO 22 ──► NÃO CONECTAR (já utilizado no CN1 pino 3!)
  Pino 4: GPIO 21 ──► NÃO CONECTAR (PIN_BACKLIGHT — brilho PWM da tela!)
```

### Tabela pino-a-pino (`CN1` e `P3`)

| Conector | Pino | Sinal (`include/pins.h`) | Ligação obrigatória | Observação |
|---|---|---|---|---|
| **`CN1`** | 1 | `3.3V` | Resistor `10 kΩ` → nó do `GPIO 35` | **Não** usar para alimentar bomba/driver |
| **`CN1`** | 2 | `GPIO 27` (`PIN_PUMP`) | Entrada de sinal do módulo `LR7843`/Relé + `10 kΩ` para `GND` (apenas para driver ativo-alto) | Pull-down evita disparo no boot/reset em driver ativo-alto; para relé ativo-baixo, omita o pull-down e use `10 kΩ` para `3.3V` |
| **`CN1`** | 3 | `GPIO 22` (`PIN_FLOAT_HIGH`) | 1 fio da **Boia Superior** (outro fio no `GND`) | Usa `INPUT_PULLUP` interno do ESP32 |
| **`CN1`** | 4 | `GND` | Barramento `GND` comum | — |
| **`P3`** | 1 | `GND` | Barramento `GND` comum / comum das boias | — |
| **`P3`** | 2 | `GPIO 35` (`PIN_FLOAT_LOW`) | 1 fio da **Boia Inferior** + pull-up `10 kΩ` para `3.3V` | `GPIO 35` é *input-only* e **não tem pull-up interno** |
| **`P3`** | 3 | `GPIO 22` | **DEIXAR DESCONECTADO** | Espelhado fisicamente com `CN1` pino 3 |
| **`P3`** | 4 | `GPIO 21` (`PIN_BACKLIGHT`) | **DEIXAR DESCONECTADO** | Controla o backlight PWM da tela |

> [!WARNING]
> **4 pontos críticos da fiação — confira antes de ligar a fonte:**
> 1. **Pull-up `10 kΩ` obrigatório no `GPIO 35`:** os pinos `GPIO 34–39` do ESP32 não possuem resistor pull-up interno. Sem o `10 kΩ` ligado entre `P3` pino 2 (`GPIO 35`) e `CN1` pino 1 (`3.3V`), a boia inferior fica flutuando e a bomba pode ligar ou falhar aleatoriamente.
> 2. **Pull-down `10 kΩ` no `GPIO 27` (apenas para driver ativo-alto):** garante nível `0V` firme na entrada do driver `LR7843` durante o boot/reset do ESP32. Para módulo relé **ativo-baixo**, **não** instale pull-down para `GND` — use pull-up de `10 kΩ` para `3.3V` (veja a nota abaixo).
> 3. **Capacitor `1000 µF 16V` (ou `470 µF`) em paralelo no barramento `5V`:** solde entre `+5V` (perna `+`) e `GND` (faixa / perna `-`) o mais próximo possível da entrada de alimentação `5V` da CYD, absorvendo o pico de corrente na partida do motor.
> 4. **Nunca ligue nada no `GPIO 21` (`P3` pino 4):** ele está ligado ao transistor do backlight da tela. Conectar carga ou boia nele pode apagar a tela ou danificar o pino.

> [!NOTE]
> **Caso use módulo relé `5V` em vez do MOSFET `LR7843`:**
> - **Ligação da potência do motor:** interrompa o `+5V` usando os contatos **`COM` → `NO`** do relé em série (`+5V` → `COM`, `NO` → `Motor (+)`) e ligue `Motor (-)` direto no `GND` da fonte (mantenha o diodo `1N4007` em antiparalelo nos terminais do motor, faixa prata no `+`).
> - **Se o relé for acionado por nível baixo (`LOW`):**
>   - **Omita o resistor pull-down para `GND`** no `GPIO 27` (ele acionaria o relé durante o boot/reset).
>   - Instale um resistor **pull-up de `10 kΩ` para `3.3V`** no `GPIO 27` (entre `CN1` pino 2 e `CN1` pino 1).
>   - **Mantenha a alimentação do motor desconectada no primeiro boot** (o firmware padrão inicia em `ATIVO ALTO`), entre em `CFG → PAG 2/3`, altere `Polaridade` para **`ATIVO BAIXO`** e toque em **`SALVAR`** antes de ligar o motor.
> - Em `CFG → PAG 1/3`, ajuste `Potencia PWM` para **`100%`** (relé mecânico não deve chavear PWM de `1 kHz`!). Nesse caso, valide na bancada se o motor `3,7V` não aquece em excesso alimentado direto em `5V` contínuo (se aquecer, adicione 1 ou 2 diodos `1N5404` em série com o motor para derrubar ~0,7V–1,4V).

### Checklist — Ligação elétrica
- [ ] Potência (`+5V` e `GND`) do módulo MOSFET/Relé puxada direto da fonte `5V 3A` (nunca do `3.3V` ou trilhas da CYD).
- [ ] Resistor `10 kΩ` pull-up instalado entre `GPIO 35` (`P3` pino 2) e `3.3V` (`CN1` pino 1).
- [ ] Resistor `10 kΩ` no `GPIO 27` (`CN1` pino 2): pull-down para `GND` (apenas para driver ativo-alto) **ou** pull-up para `3.3V` (para relé ativo-baixo).
- [ ] Capacitor `470–1000 µF` conectado em **paralelo** entre `+5V` e `GND` próximo à CYD (polaridade conferida).
- [ ] `P3` pino 3 (`GPIO 22`) e `P3` pino 4 (`GPIO 21`) isolados / sem nenhum fio ligado.
- [ ] CYD (em case) e driver alojados em local seco, longe de respingos e da tampa do reservatório.

---

## 4. Furação da Tampa e Montagem Mecânica

A lógica de fixar **tudo na tampa** deixa as paredes do reservatório completamente livres para remoção e lavagem.

### Adaptação para qualquer cafeteira vs. referência Genio S Basic
1. **Meça a altura interna útil** do reservatório da sua cafeteira (do fundo interno até o encaixe da tampa).
2. Defina as alturas-alvo:
   - **Boia Superior (~85% da altura útil):** ponto de corte que deixa margem de segurança abaixo da tampa (evita transbordamento ou contato do jato).
   - **Boia Inferior (~25% da altura útil):** ponto de disparo automático antes de a bomba da cafeteira puxar ar no fundo do tanque.
3. Verifique a **folga radial**: os flutuadores precisam subir e descer livremente sem encostar nas paredes curvas do reservatório nem na mangueira.

### Montagem de referência: Nescafé Dolce Gusto Genio S Basic (~800 ml)
Na tampa plástica da Genio S Basic, faça **3 furos** bem espaçados entre si:

1. **Furo 1 — Mangueira de silicone (entrada d'água):**
   - Passe a mangueira de silicone grau alimentício justa pelo furo (ou com passa-fio/anel de vedação).
   - **Corte a ponta da mangueira ACIMA da linha da boia superior** (deixando uma **quebra de ar visível** entre a ponta da mangueira e o nível máximo de água). Isso impede o **efeito sifão** caso o galão esteja em nível diferente da cafeteira.
   - Direcione o bico da mangueira para a parede oposta aos flutuadores, para o jato de água não bater diretamente nas boias nem gerar falsas leituras.
2. **Furo 2 — Boia Superior (~85%):**
   - Faça o furo compatível com a rosca da `ZP4510` (normalmente `10 mm`).
   - Monte diretamente na tampa usando o anel de borracha e a porca originais da boia, com o flutuador voltado para baixo dentro do tanque.
3. **Furo 3 — Boia Inferior (~25%):**
   - Corte um segmento de tubo rígido grau alimentício (**PP** ou **inox 304**, ~12–15 cm na Genio S Basic) de modo que, com a tampa fechada, o centro do flutuador fique a ~25% do fundo.
   - Passe os 2 fios da boia inferior por dentro do tubo rígido.
   - Prenda a rosca da boia na ponta inferior do tubo e **vede completamente a junção e a passagem dos fios com silicone neutro atóxico**, evitando que entre água para dentro do tubo.
   - Fixe a extremidade superior do tubo no terceiro furo da tampa (por pressão/flange ou anel vedante) e aguarde a **cura total do silicone** (conforme embalagem, normalmente 24 h) antes de colocar água potável.

4. **Chicote destacável da tampa:**
   - Reúna os 4 fios das 2 boias (ou 3 vias se unir os dois terras na tampa: `GND comum`, `Sinal Boia Inf`, `Sinal Boia Sup`) em um **conector destacável** (`JST SM`/`XH` 4 vias) a ~15–20 cm da tampa.
   - Assim, na hora de lavar o reservatório, basta tocar em **PAUSAR** na tela, desconectar o chicote e levar tampa/tanque à pia sem puxar a fiação até a CYD.

### Checklist — Mecânica na tampa
- [ ] 3 furos bem espaçados; flutuadores não raspam nas paredes do tanque nem batem um no outro.
- [ ] Ponta da mangueira **acima** do nível máximo da boia superior (quebra de ar anti-sifão) e apontada longe das boias.
- [ ] Haste da boia inferior (~25%) vedada com silicone atóxico já curado.
- [ ] Chicote com conector destacável funcionando firmemente.

---

## 5. Gravação do Firmware, Calibração e Checklist de Bancada

### 5.1 Compilação, testes nativos e gravação via PlatformIO

No diretório raiz do repositório:

1. **(Opcional) Rodar os testes unitários nativos em C++17 no PC:**
   ```bash
   g++ -std=c++17 -Wall -Wextra -Werror -Ilib/refiller_core tests/test_config.cpp lib/refiller_core/config.cpp -o /tmp/test_config && /tmp/test_config
   g++ -std=c++17 -Wall -Wextra -Werror -Ilib/refiller_core tests/test_refiller_fsm.cpp lib/refiller_core/refiller_fsm.cpp lib/refiller_core/config.cpp -o /tmp/test_refiller_fsm && /tmp/test_refiller_fsm
   g++ -std=c++17 -Wall -Wextra -Werror -Ilib/refiller_core tests/test_ui_model.cpp lib/refiller_core/ui_model.cpp lib/refiller_core/config.cpp -o /tmp/test_ui_model && /tmp/test_ui_model
   rm -f /tmp/test_config /tmp/test_refiller_fsm /tmp/test_ui_model
   ```

2. **Identificar o lote da sua `ESP32-2432S028R` e gravar o firmware:**
   - **Lote clássico (1 porta Micro-USB, controlador `ILI9341`):**
     ```bash
     pio run -e cyd_ili9341 -t upload
     ```
   - **Lote recente (2 portas USB — Micro-USB + USB-C, controlador `ST7789`):**
     ```bash
     pio run -e cyd_st7789 -t upload
     ```

> [!NOTE]
> **Nota de bancada para placas `ST7789` (`cyd_st7789`):** alguns lotes chineses com `ST7789` vêm com inversão de cores ou ordem RGB diferente. Se após gravar `cyd_st7789` a tela aparecer com cores invertidas (fundo branco/alaranjado em vez de azul-escuro), altere `cfg.invert = true;` ou `cfg.rgb_order = true;` em [`src/display_cyd.cpp`](../src/display_cyd.cpp#L84-L85) e regrave.

3. **Monitor serial (opcional para diagnóstico):**
   ```bash
   pio device monitor -b 115200
   ```

### 5.2 Primeiro uso e calibração do touch

1. Ao ligar a placa pela primeira vez (sem calibração prévia na NVS), aparece automaticamente a tela **`CALIBRACAO`** (`Toque nos 4 cantos indicados`).
2. Use uma caneta *stylus* ou a ponta da unha para tocar com precisão nas 4 setas/cruzes nos cantos da tela.
3. Os coeficientes do controlador `XPT2046` são salvos em memória não-volátil (NVS) e o aparelho abre a tela principal (`AUTO REFILL` / `ABASTECEDOR AUTOMATICO`).

### 5.3 Mapa das 3 páginas de configuração (`CFG`) na tela

Ao tocar em **`CFG`** no canto superior direito da tela principal, a tela muda diretamente para **`CONFIG` (`PAG 1/3`)** e o acionamento automático fica suspenso até você sair tocando em **`SALVAR`**:

| Página | Parâmetro / Botão na tela | Faixa / Opções | Padrão | Uso principal |
|---|---|---|---|---|
| **`PAG 1/3`** | `Timeout Auto` | `20 s` – `180 s` (passo `5 s`) | `60 s` | Tempo máximo de enchimento automático antes de acusar `ERRO: GALAO VAZIO` |
| **`PAG 1/3`** | `Timeout Manual` | `5 s` – `60 s` (passo `5 s`) | `20 s` | Limite de segurança para o botão `ENCHER AGORA` |
| **`PAG 1/3`** | `Potencia PWM` | `50%` – `100%` (passo `5%`) | `80%` | Reduz a tensão média no motor `3,7V` via MOSFET (use `100%` se usar relé) |
| **`PAG 2/3`** | `Polaridade` (`ALTERNAR`) | `ATIVO ALTO` / `ATIVO BAIXO` | `ATIVO ALTO` | Adapta à polaridade do seu módulo MOSFET (`ATIVO ALTO`) ou relé |
| **`PAG 2/3`** | `Debounce Inicio` | `0.5 s` – `5.0 s` (passo `0.5 s`) | `1.5 s` | Tempo contínuo de boias baixas para ignorar marolas antes de ligar a bomba |
| **`PAG 2/3`** | `Cooldown Bomba` | `5 s` – `60 s` (passo `5 s`) | `10 s` | Pausa mínima obrigatória após a bomba desligar |
| **`PAG 3/3`** | `Brilho Auto` (`ALTERNAR`) | `30 s` / `60 s` / `120 s` / `SEMPRE ON` | `60 s` | Tempo ocioso para reduzir o brilho da tela (1º toque apenas acorda a tela) |
| **`PAG 3/3`** | `TESTAR 2S` | Ação direta | — | Liga a bomba por `2 s` para teste em bancada (só atua se `BOIA SUP` estiver `BAIXO`) |
| **`PAG 3/3`** | `CALIBRAR` | Ação direta | — | Refaz a calibração dos 4 cantos do touch `XPT2046` |
| **`PAG 3/3`** | `PADRAO` | Ação direta | — | Restaura todos os parâmetros de fábrica e salva na NVS |

Navegue entre as páginas com **`< ANT`** e **`PROX >`**, e finalize sempre tocando em **`SALVAR`** para gravar as alterações na NVS.

### 5.4 Checklist obrigatório de validação em bancada (com água, antes de instalar na cafeteira)

Execute esta sequência na bancada usando uma jarra ou o próprio reservatório fora da cafeteira, com a tampa montada e um galão/recipiente com água para a bomba:

1. **Verificação das boias ao vivo na tela principal:**
   - Com os dois flutuadores **embaixo** (tanque vazio): a tela deve exibir `BOIA INF: BAIXO` e `BOIA SUP: BAIXO` (toque em **`PAUSAR`** antes para observar sem a bomba partir sozinha).
   - Levante manualmente o flutuador inferior: `BOIA INF` deve mudar para `OK`.
   - Levante manualmente o flutuador superior: `BOIA SUP` deve mudar para `OK`.
2. **Teste de segurança de fio/conector solto (*fail-safe*):**
   - Desconecte o chicote destacável da tampa (simulando tampa removida ou fio rompido):
     - Ambas as leituras devem ir para `OK` (`HIGH`).
   - Com o chicote ainda desconectado, toque em **`RETOMAR`** para sair de `PAUSADO` e voltar ao modo ativo (`IDLE` — banner verde **`PRONTO (CHEIO)`**):
     - Confirme que a caixa `BOMBA` permanece em `OFF` — mesmo fora do modo pausado, cabo desconectado **nunca** pode ligar a bomba.
   - Agora, em modo ativo (`IDLE`), segure o flutuador inferior embaixo (`BAIXO`), segure o flutuador superior levantado (`OK`, simulando fio rompido apenas na boia superior) e reconecte o chicote:
     - Após `1 s`, o banner deve ficar vermelho exibindo **`ERRO: SENSOR BOIA`** (`FAULT_SENSOR`) com a bomba travada desligada.
   - Com a boia superior ainda levantada (`OK`), toque em **`RESETAR ERRO`** para limpar a falha e voltar a **`PRONTO (CHEIO)`**.
3. **Teste de pulso `TESTAR 2S`:**
   - Toque em **`CFG`** (a tela muda diretamente para `CONFIG`, mantendo o modo automático suspenso), solte a boia superior para baixo (posição `BAIXO`) e garanta que a mangueira está dentro do recipiente de teste.
   - Navegue com `PROX >` → `PROX >` até `PAG 3/3` e toque em **`TESTAR 2S`**.
   - **Confirme:**
     - O cabeçalho mostra `TESTE 2S`, a bomba roda suavemente por 2 segundos e desliga.
     - A tela **não pisca nem reinicia** na partida do motor (confirma que o capacitor `470–1000 µF` e a fonte `5V 3A` estão segurando o pico).
     - Sai água pela mangueira sem respingar nos flutuadores.
4. **Calibração cronometrada do `Timeout Auto` (25% → 85%):**
   - Posicione a tampa com as duas boias sobre o reservatório com água logo abaixo da boia inferior (~25%, ambos em `BAIXO`).
   - Retorne à tela principal (`SALVAR`) e deixe em modo automático (ou toque em `RETOMAR`).
   - Após o `Debounce Inicio` (`1.5 s`), a bomba liga (`ENCHENDO (AUTO)`). **Cronometre** quantos segundos leva até a boia superior subir e desligar a bomba (`PRONTO (CHEIO)`).
   - Entre em `CFG` → `PAG 1/3` e ajuste **`Timeout Auto`** para aproximadamente **`1,3 ×` o tempo medido** (arredondado para o múltiplo de `5 s` acima).
     - *Exemplo:* se o enchimento real de 25% até 85% levou `28 s`, calcule `28 × 1,3 = 36,4 s` → ajuste `Timeout Auto` para **`40 s`**. Assim há folga para pequenas variações de nível do galão, mas a bomba desliga rápido caso o galão acabe.
   - Se o fluxo estiver muito forte (respingando na tampa), reduza **`Potencia PWM`** na `PAG 1/3` (ex.: `65%` ou `70%`) e remeça o tempo antes de fechar `Timeout Auto`.
5. **Teste do botão `PAUSAR` / `RETOMAR` (lavagem do tanque):**
   - Na tela principal, toque em **`PAUSAR`** (`PAUSADO`).
   - Desconecte o chicote ou levante a tampa da bancada e recoloque — confirme que a bomba não tenta partir enquanto você não tocar em **`RETOMAR`**.
6. **Teste de descanso de tela:**
   - Aguarde o tempo configurado em `Brilho Auto` (padrão `60 s`) sem tocar na tela; o brilho deve reduzir para `15%`.
   - Toque exatamente em cima do botão `ENCHER AGORA` ou `PAUSAR` com a tela escurecida: **o primeiro toque deve apenas acender a tela para `100%`, sem acionar a bomba nem pausar**.

Concluídos os 6 itens acima, o sistema está validado e pronto para uso diário na sua cafeteira!
