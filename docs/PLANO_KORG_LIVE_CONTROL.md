# PLANO: KORG → App ao vivo ("Live Control") — comandos reais do Korg

> Escopo: **Prosound-wk** (Windows/Qt, `C:\Users\Robson\source\Prosound-wk`).
> Base de referência: `C:\Users\Robson\source\arranjador-pro` (motor KORG mais maduro) **e a documentação oficial KORG** (Pa700 / Pa900 / Pa1000 / Pa4X / Pa300).
> Decisões já fechadas com o owner (2026-12-17):
> - **Repositório:** Prosound-wk.
> - **Arquitetura:** **os dois modos selecionáveis** (ver 4.3): (A) o **Korg é o arranjador** — o app controla o Korg pelo **Control channel**; (B) o **app é o arranjador** (o que fazemos hoje) — o Korg atua só como módulo de som. O modo Live/Laboratório continua existindo.
> - **Parser de entrada incluído** (Control channel → app), mesmo que o Pa não transmita esses PCs por padrão.
> - Documento do plano aqui no repo.

---

## 0. Fatos oficiais (KORG, manuais Pa300/Pa900/Pa1000/Pa4X)

### 0.1 Control channel (MIDI IN) é o único caminho de comando
O Pa **não** transmite os botões de estilo (Intro/Var/Fill/End/Start/Stop) por MIDI out. O que ele **transmite** é apenas a seleção de **SongBook Entry** (quando o MIDI OUT está no canal Control): NRPN init (CC99=2, CC98=64) + CC06 (milhar/centena) + CC38 (unidade).

**Todos os comandos de ritmo são recebidos pelo Pa no Control channel** (inbound), via **Program Change (0–127)**:

| PC | Comando | PC | Comando |
|---|---|---|---|
| 80 | Intro 1 | 88 | Fill 2 |
| 81 | Intro 2 | 89 | Fill 3 |
| 82 | Intro 3 / Count In | 90 | Fill 4 |
| 83 | Variation 1 | 91 | Break |
| 84 | Variation 2 | 92 | Ending 1 |
| 85 | Variation 3 | 93 | Ending 2 |
| 86 | Variation 4 | 94 | Ending 3 |
| 87 | Fill 1 | | |
| **95** | Fade In/Out | **100** | Manual Bass |
| **96** | Style→Kbd Set (Pa700) / **STS Mode (Pa900)** | **101** | Tempo Lock |
| **97** | Auto Fill | **102** | Style Change |
| **98** | Memory | **103** | **Start/Stop (Arranger)** |
| **99** | Bass Inversion | **104** | Play/Stop (Player) |
| | | **105** | Play/Stop (Player 2, Pa1000+) |

### 0.2 Korg Bank/PC de seleção de estilo/STS
- **KBD SET (Pa700/Pa4X)**: `CC00` = MSB do banco do estilo, `CC32` = LSB, `PC` = 64 (SET1) / 65 (SET2) / 66 (SET3) / 67 (SET4). (Se o estilo já está selecionado, só o PC.)
- **STS (Pa900/Pa1000/Pa3X)**: mesmo esquema (PC 64..67).
- **Selecionar estilo**: `CC00`/`CC32` + `PC` no Control channel. Lista de bancos (Pa4X): Factory=0, Favorite=1, User=2, Direct Favorite=3, Direct User=4, … — **confirmar a tabela do seu modelo/firmware** no Apêndice do manual.
- **SongBook Entry** (seleção remota): NRPN `CC99=2` + `CC98=64`, depois `CC06=milhar+centena` + `CC38=unidade` (ex.: #100 → 01, 00). Se um controlador quiser **voltar** ao app, estes bytes chegam no Control channel.

### 0.3 Música e MIDI — imutáveis que não mudam
- **Chord channel** (MIDI OUT): envia as notas reconhecidas pelo engine interno de acorde (para um harmonizador externo). Não é "comando".
- **Global channel**: notas para simular teclado integrado; IN apenas.
- O Pa nunca manda compasso/batida/carga; o **estado real (bar/beat/fill restante) não sai por MIDI** — ver §7.4.

### 0.4 Importante: nada de SysEx necessário para ritmo
Nenhum comando de ritmo exige SysEx. Os comandos são simples PC (+CC00/32/06/38 para banco/entry). Nosso `MidiFirewall` atual **bloqueia SysEx > 1 KB** — não precisamos mexer.

---

## 1. O que o `arranjador-pro` tem e podemos portar (mapa)

| Componente arranjador-pro | Porte p/ Prosound-wk | Ação |
|---|---|---|
| `KorgStyleModel` (parser KORF inteiro, ChordTable, NTT, export SMF) | Prosound-wk tem versão simplificada (P2.0/P2.1) — **hoje suficiente** p/ modo (B); para modo (A) não precisamos tocar | **Não portar agora**; manter opcional para fase “conteúdo próprio” |
| `KorgStylePlayer` (SPSC/RT, PLL, PAD, quantize BEAT/BAR/IMMEDIATE, NTT, SWAP) | Prosound-wk tem `KorgMidiStylePlayer` funcional (interagimos nele desde P2.0) — suficiente p/ (B) | Opcional: portar melhora de quantize na fase “NTT completo” |
| `KorgEngineSession` / `KorgSoundLoader` (PCG/KMP/KSF, Blowfish, ROM fallback) | Não portado; só necessário se o app tocar os sons Korg diretamente | **Não entra** neste plano |
| `MidiInput` (só Note/CC) | Prosound-wk já tem `MidiInputManager` com **`programChangeReceived(ch, pc)`** — meio caminho pronto | **Estender**: expor Control channel + filtro |
| `MidiOutputManager`/`MidiFirewall` | Já possui `KorgPaChannelRole::Control` (ch 16) no firewall | **Reutilizar** |
| `MainWindow` modo simulado/LIVE | Já com gates (`decideStyleStart`) | Virar modo "KORG ARRANGER" |
| Planejamento: `docs/MOTOR_KORG.md`, `PLANO_KORG_SET.md` | Referência para arquitetura SPSC/RT | Não portar |

**Resumo:** não há "implementação escondida de comandos Korg" no arranjador-pro — isso é um **vazio zero**. O que existe é o motor + parser + UI, sem a camada "Control channel". Vamos criar essa camada.

---

## 2. Como o usuário sente isso (UX)

Botão de modo **"KORG"** na barra (ao lado de LIVE/LAB):

```
[LIVE(LAB)]  →  [KORG → controlado pelo app]
[ar] (sync) ▶  [ Lab     Korg ]  ...
```

- **LAB (app é o arranjador, atual):** nosso `KorgMidiStylePlayer` toca (ou Yamaha), soando no Korg como módulo (ou no sinte interno). UI controla nosso motor.
- **LIVE·KORG (app controla o teclado):** nosso app envia os PCs acima no Control channel; o Korg executa intros/fills/endings/start/stop/fade etc. A UI espelha o estado "como se" tivesse sido apertado no teclado. O retorno de MIDI (ch Control) é usado para refletir comandos vindos de outros controladores/displays se houver (SongBook). Ninguém "adivinha" estado — ele é espelhado do que o app mandou.

Os botões físicos do Korg **continuam ativos** (como sempre foram): o usuário pode tocar INTRO 1 no próprio teclado; o app **não fica sabendo** (o Pa não transmite). → Ver §7.4.

---

## 3. Arquitetura proposta

```
┌───────────────────────────────────────────────────┐
│ UI (Aba "Korg" / painel lateral)                  │
│  Intro1-3 · Var1-4 · Fill1-4 · Break · End1-3     │
│  Fade · AutoFill · Style→KBD · Tempo Lock · Bass  │
│  Inver Inversion · Manual Bass · Start/Stop       │
└──────────────┬────────────────────────────────────┘
               ▼ (bitona)
┌───────────────────────────────────────────────────┐
│ KorgControlBridge (novo, src/midi)                │
│  enum KorgControlCommand { CmdIntro1=80, … }      │
│  encode(pc) / decode(pc) / label(pc)              │
│  sendCommand(cmd)  → MidiOutputManager            │
│  onProgramChange(ch, pc) (vindo do MidiInput)     │
└──────────────┬────────────────────────────────────┘
               ▼
┌─────────── MidiOutputManager ──► RtMidi ──► KORG (MIDI IN) ─┐
│  MidiFirewall: canal 16 = Control; envia PC/CC             │
└─────────────────────────────────────────────────────────────┘
┌─────────── MidiInputManager ──► onProgramChange(control) ──┘
└─ (inbound parser; também escuta SysEx SongBook NRPN)
```

### 3.1 Arquivos novos
```
src/midi/KorgControlChannel.hpp/.cpp
  - enum KorgControlCommand (PC 80..105)
  - QMap<int, KorgControlCommand> decode
  - CommandMetadata (label PT/EN, dica)
  - helper: sendControlCommand(MidiOutputManager&, int channel, KorgControlCommand)
src/midi/KorgControlInbound.hpp/.cpp (opcional, ou dentro do acima)
  - filtra PC no channel configurável → emite command
```

### 3.2 Arquivos alterados
```
src/ui/MainWindow.*        → modo KORG; wiring botões
src/ui/widgets/RhythmStrip.*→ botões disparam comando no modo KORG
src/midi/MidiInputManager.* → expor onProgramChangeRaw(ch, pc) com filtro de canal Control
src/midi/MidiOutputManager  → nada a fazer (já tem sendProgramChange/Bank/CC)
src/midi/MidiFirewall       → nada a fazer (Control=ch16 já existe)
src/ui/lcd/StatusBar / LcdPanel → indicar "KORG" + último comando enviado
tests/KorgControlChannelTests.cpp  (tabela completa PC↔enum, round-trip)
tests/KorgControlBridgeTests.cpp   (inbound: PC 92 → action Ending1)
tests/P2_*E2ETests.cpp             (modo KORG: clique → assert PC enviado 80..104)
```

### 3.3 Model de dados novo (pequeno)
```cpp
struct KorgLiveControlState {                 // espelhamento local
    KorgControlCommand lastCommand = None;
    int currentIntro = 0, currentVariation = 0, currentEnding = 0, currentFill = 0;
    bool autoFill = false, tempoLock = false, manualBass = false, bassInv = false;
    bool styleToKbdSet = false, fadeOut = false;
    bool arrangerRunning = false;             // melhor esforço
    int kbdSetIndex = 0;                      // 0..3 (STS)
};
```

---

## 4. Plano de Implementação

### Fase K0 — Pré-requisitos
- Confirmar o **modelo exato** (Pa700/1000/4X etc.) e a tabela **PC exata** (Apêndice do manual do modelo; a 95..105 pode variar entre modelos — Pa900 usa “STS Mode” em 96; Pa1000 acrescenta 105).
- Configuração do Korg (papel e foto do menu):
  1. `Global → MIDI → MIDI IN Channels` → **Control = 16**.
  2. Salvar como MIDI Preset (ex.: "ProSound Live").
  3. `MIDI Out Channels` → **Control** (opcional; só se quiser SongBook report).
  4. (Opcional) `MIDI → Filters`: cuidado para não filtrar PC no IN/OUT do control channel.
- Hardware test bench: MIDI monitor (MIDI-OX) externo + captura de `noteon/PC` (UI) + `KORG Pa700/700EX`/`Pa4X` ligado.

### Fase K1 — `KorgControlChannel` (núcleo)
- Enum `KorgControlCommand` com 25 comandos (Tabela §0.1).
- `label()`/`help()` PT/EN.
- `sendControlCommand(out, controlChannel, cmd)` — envia `0xC0|ch` + PC (sem Bank CC; PC puro).
- `sendStyleSelect(out, ch, cc0, cc32, pc)` (sanitização: nenhum requisito de banco, teclado do usuário escolhe estilo no Korg, ou usa caminho "SongBook entry" §4-K6).
- `decodeControlMessage(...)` para entrada.
- Unit tests (tabela 80..105) e teste de round-trip com MidiFirewall (tem que aceitar canal 16).

### Fase K2 — Configuração de usuário (UI)
- Configuração "MIDI → KORG (Control)": enable/disable; canal (1–16, default 16); label opcional "Korg Pa (Control ch 16)".
- Checkbox "Receber SongBook/chords do KORG" (default off).
- Persistência via ConfigManager (`preferences.json`): `midi/controlChannel`, `midi/receiveKorgCommands`.

### Fase K3 — Ligação na UI (botões viram comando KORG)
- `RhythmStrip` ganha modo/toggle `KORG_LIVE` (ou reusa o toggle "LIVE" com combo "Arranjador: Interno | KORG").
- Mapeamento dos cliques para `KorgControlBridge::send…`:
  - Intro1/2/3 → 80/81/82 · Var1..4 → 83..86 · Fill1..4 → 87..90 · Break → 91 · Ending1/2/3 → 92/93/94
  - Start/Stop → 103 · Fade In/Out → 95 (novo botão ou longo-pressionar) · Auto Fill → 97 (sync com estado) · Style→KbdSet → 96 · Tempo Lock → 101 · Memory → 98 · Bass Inversion → 99 · Manual Bass → 100 · Style Change → 102
  - STS/KBD SET 1..4 → PC 64..67 (com CC00/CC32 do estilo atualmente carregado)
- Atalhos de teclado mínimos: `F1..F6`=Start/Variation, `F7/F8`=Fill etc. (opcional).
- LCD mostra: modo "KORG", último comando ("→ KORG: Var 2 (#84)"), nome do estilo loaded (se externamente selecionado).
- **Arranjador interno continua disponível** ("Arranjador: Interno"): mesmos botões, mesmo rail visual, mas roteamento vai para `KorgMidiStylePlayer` (comportamento atual).

### Fase K4 — Entrada (Korg → app)
- `MidiInputManager`: expor filtro `setControlChannel(int)`; sinal `controlCommandReceived(KorgControlCommand)`.
- Decodificar PC 80–104; ignorar outros dados.
- Rota para o mesmo manipulador do K3 (mesma ação, sem reenviar pela saída).
- Teste com controlador MIDI externo (PC 92 → ENDING 1 no UI/teclado lógico). Testar loop-back com MIDI-OX.
- Nota: no Pa700 real, MIDI OUT Control só carrega SongBook; então a entrada servirá para controladores externos / futuro, e para "espelhar" seleções de SongBook para trocar o conjunto/screen remoto.

### Fase K5 — Commands avançados (opcional / fase 2)
- **Style Change** (102): troca entre estilo A/B (configurável no Korg ou na nossa config). Documentar.
- **Style→Kbd Set (96 / STS Mode no Pa900)**: alternar entre estilo e sequência STS.
- **Style selection remota** (CC00/CC32/PC): mat do Korg → Pa; permitir o app selecionar um estilo por lista local (mapeamento de slots) + carregar o preset Correspondente. **Problema:** não existe um catálogo universal bancário para estilos — depende do banco de cada unidade (User vs Factory vs pré-programado de fábrica). Solução: tabela editável pelo usuário "meu Korg tem estes 4 user styles carregados nas posições X/Y/Z".
- **SongBook**: envio NRPN (PC via ch control) — raramente útil aqui; deixar no backlog.
- **Chord channel** (IN): exibir `Pa chord text` no LCD (ex.: "Am7", veio do Korg) — ouro para sincronia visual sem tentar seguir acordes: use o texto do Korg em vez de nosso reconhecedor quando disponível.

### Fase K6 — Testes e validação
- `KorgControlChannelTests` (unit) — tabela de encoder/decoder.
- `KorgControlE2ETests` — modo KORG: clique em botão → spy on `MidiOutputManager::sendProgramChange` (ou porta virtual) recebe PC esperado; clique Start → PC 103; clique Ending1 → PC 92.
- Teste de round-trip: `Decode(Encode(x)) == x` para todos os 25 comandos.
- E2E no humano: checklist de 10 pontos no Pa700/Pa4X (seção 6).
- Listas de regressão: suíte atual 23/23 deve continuar verde.

### Fase K7 — Docs e skills
- Atualizar `.agents/skills/korg-style-engine-roadmap/SKILL.md` e `pro-sound-architecture/SKILL.md` mencionando o modo KORG.
- Atualizar `docs/PLANO_MOTOR_KORG.md` (motor interno continua) e este arquivo.
- RhythmStrip: documentar "KORG live vs Internal" em comentário do cabeçalho.

---

## 5. Riscos e decisões pendentes

1. **Style selection via MIDI é frágil**: depende de a unidade ter os estilos carregados nos mesmos slots 1–…. Sem banco, só controla elementos (não o estilo todo). → Decidimos: **P0 = controlar elementos & controles** (funciona 100%); **P1 = style select** com mapeamento manual.
2. **O Korg não reporta compasso/beat**: não existe "clock" no Control channel. UI em modo KORG mostrará apenas o estado dos botões; não mostrar "Bar/Beat" animado (ou mostrar "--"). Existe solução parcial: botão Tap Tempo no app gera TAP (não precisa ir ao Korg se o usuário está ditando o tempo via app; o Korg pode receber Start/Stop apenas).
3. **Dupla fonte da verdade**: se usuário apertar o próprio painel do Korg, o app não sabe. Soluções para depois: pode-se hackear reflexo (ler LED via foto?) — fora do escopo. Documentar: "em modo KORG instrumente só pelo app ou via controlador externo".
4. **Echo/loop**: se um PC entra no Control IN, o app age e **não reenvia**; prevenir loop com flag `fromExternal=true`.
5. **Flicker de LEDs**: reações de 50ms na UI (timer de telemetria) podem "apagar" estados com delay; usar `QTimer` de 33 ms consultando `KorgControlBridge`.
6. **Canal 16 vs 1**: alguns setups usam canal 1 para o arranger; permitir qualquer canal no Settings; preset "Korg Pa (ch 16)" para instalação default.
7. **Fade In/Out**: o app inicia o faded start; nosso LCD mostra "FADE IN →"; stop com fade = idem.
8. **"Start/Stop" do Player**: em Pa1000, PC 105 aciona Play/Stop do Player 2; nosso espelho pode manter dois botões (Player 1 / Player 2) opcional em modo "Arranger Avançado".

---

## 6. Checklist de validação no hardware

- [ ] MIDI IN no app **enxerga** a porta correta ("USB Audio Device" / "USB-MIDI")
- [ ] Control channel = 16 (ou configurado)
- [ ] UI → click **Variation 1**: Korg vai para Var 1 (painel acende)
- [ ] **Start/Stop** liga/desliga o arranger do Korg
- [ ] **INTRO 2** com arranjo parado → Korg começa pelo Intro 2 e volta ao Var
- [ ] **AUTO FILL** alternando muda o LED/comportamento do Pa
- [ ] **Tempo Lock** bloqueia mudanças de tempo no Korg
- [ ] **Ending 1** para a música
- [ ] **Fill 3** toca e volta ao Main
- [ ] **Loopback**: Controlador externo envia PC 80 → o app acende Intro 1 ✓
- [ ] **Sem Korg** conectado: comandos são logados ("TX PC …") e UI muda, MIDI não vai a lugar nenhum
- [ ] **Mididata real stays in [80..105]** (nunca enviar CC no canal errado; verificar com MIDI-OX)

---

## 7. Roadmap de entrega

1. **K1** `KorgControlChannel` + testes de tabela
2. **K2** Configuração (canal) no Settings
3. **K3** UI → comandos + botões adicionais (Fade/Tempo Lock/Memory/Manual Bass)
4. **K4** Parser de entrada + testes de loop-back
5. **K5** Style select / SongBook (opcional)
6. **K6** Validação com hardware

**Critério de pronto do modo KORG**: Pa toca um ritmo completo com Intro→Var→Fill→Var→Ending guiado pelo app, sem tocar no painel do teclado; mudança de modo volta ao "Interno" sem bloquear o app; CTest 23/23+ verde.

---

## Apêndice A — Referência rápida (manual Pa4X / Pa700 / Pa900)

- Estilo via PC na Control: 80–104 (tabela §0.1).
- STS/KBD SET: CC00(MSB)+CC32(LSB)+PC; PC=64..67.
- Seleção de estilo: CC00 + CC32 + PC (ver Apêndice do manual do seu modelo para a lista completa MSB).
- SongBook: NRPN (99=2, 98=64) + CC06/CC38.
- **Pa não envia os botões de estilo via MIDI OUT** (apenas SongBook no canal Control de saída).
- Chord channel (out): notas do acorde reconhecido (ex.: lower track) — útil para exibir “Am7” no LCD.
- Pa900: 96 = STS Mode; Pa1000: 105 = Player 2 Play/Stop. Pa4X tabela definitiva no Apêndice MIDI do manual do firmware.
