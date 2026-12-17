---
name: korg-style-engine-roadmap
description: Estado completo e atual (2026-12-17) do motor de ritmos KORG no ProSound Arranger — parser .STY (KORF), modelo Elementos/CVs/NTT, motor real-time, botões Korg (MAIN/INTRO/FILL/BREAK/ENDING/SYNC START/AUTO FILL/ACCOMP), telemetria no LCD, acordes→CV/NTT, testes e invariantes. Use ao mexer em KorgStyleModel / KorgMidiStylePlayer / RhythmStrip / MainWindow / MainWindow widgets.
---

# KORG Style Engine — Estado Atual Completo (P2.0 → P2.4)

> Leia junto com `pro-sound-architecture/SKILL.md` (regras de camadas) e `korg-set-style-importer/SKILL.md` (importação `.SET`/`.STY`). Nunca sobrescreva `KorgStyleModel.cpp` inteiro: alterações são incrementais e o `KorgStyleModelTests` guarda a regressão.

## 1. Build & testes (comandos reais)

```powershell
cd C:\Users\Robson\source\Prosound-wk
$env:PATH = "C:\msys64\mingw64\bin;" + $env:PATH
cmake --preset msys2-mingw64-debug      # ou msys2-mingw64-release
cmake --build --preset msys2-mingw64-debug
ctest --test-dir build/debug --output-on-failure   # 23/23
```

- Testes usam `assert` — por isso **todos os alvos de teste compilam com `-UNDEBUG`** (o `-DNDEBUG` do Release desligava as asserções). O app `ProSoundArranger` continua com `NDEBUG`.
- `P2_3E2ETests.exe` (em `build/*`) instancia o `MainWindow` de verdade, carrega `sf2/OriginalJan2025.SET/STYLE/FAVORITE01.STY`, clica nos botões (`QTest::mouseClick`) e valida motor + `simulationLog` + LCD. **Reporter `[PASS]`/`[FAIL]`**, grava `P2_3E2ETests.result.txt` ao lado do `.exe`, e pausa só se for aberto por duplo clique (console interativo). `Qt6Test.dll` é copiada no pós-build dos testes que usam `QTest`.
- Testes de motor (sem UI): `KorgMidiStylePlayerTests`, `KorgStyleModelTests`, `KorgStartGateTests`, `P2_3IntegrationTests`, `RhythmStripElementTests`.

## 2. Arquitetura

Fluxo:
```
.STY (.SET) → KorgStyleBank::loadFromFile → parseStyleByIndex
      → KorgStyleDocument (elements[15], cada 1..6 CVs) 
      → KorgMidiStylePlayer (thread própria) → sender →
           SIMULATION: simulationLog_ ("SIM ch=…") (Laboratory)
           LIVE: MidiOutputManager → RtMidiOut → Korg (canal 8..15)
```

Arquivos principais:
- `src/core/KorgStyleModel.{hpp,cpp}` — parser KORF: TOC/XRef `KBEG`, decompressão OC31/OC32/OC20, containerwalking, mapeamento `MIDITrackMap` + `trackMapping` do CV → 8 trilhas nomeadas (`Drum`, `Perc`, `Bass`, `Acc1..5`) com `MSB/LSB/PC`. Guarda de regressão: `KorgStyleModelTests` exige **8 trilhas** e `tempoBpm == 0` (Ballada 1 não tem meta `0x51`).
- `src/core/KorgMidiStylePlayer.{hpp,cpp}` — motor. Thread `std::thread` + `steady_clock`, 384 PPQN, reprodução com ticks, Bank/PC **antes das notas**, troca de seção **na virada do compasso**.
- `src/core/ChordRecognizer.{hpp,cpp}` — `ChordResult{valid, root, bass, name, quality}`; `quality` é o índice do template (0=Major, 1=Minor, 2=Dim, 3=Aug, 4=Sus2, 5=Sus4, 6=Maj7, 7=Dom7, 8=m7, 9=mMaj7, 10=dim7, 11=m7b5, 12=6, 13=m6, 14=add9).
- `src/ui/widgets/RhythmStrip.{hpp,cpp}` — botões de seção (`elementSelected(id)`), disponibilidade (`setElementAvailability`), ativo/pendente (`setActiveElement`/`setPendingElement`, blink 80 ms), `setKorgElementMode`, modos Korg vs Yamaha (`variationSelected`/`fillTriggered` só no modo Yamaha).
- `src/ui/MainWindow.{hpp,cpp}` — orquestra: carrega `.STY` (`loadKorgStyleFile`), `setOperationMode`, feed de acorde (`korgChordRecognizer_` → `player.setChord`), telemetria do LCD, gate START (Live/Laboratory), SYNC START, ACCOMP, armar INTRO/ENDING/FILL/BREAK.

## 3. Modelo KORF (o que é parseado)

`KorgStyleElement` (15 slots, ordinal do enum `KorgStyleElementId`: Var1..4=0..3, Intro1=4, Intro2=5, Fill1=6, Fill2=7, Ending1=8, Ending2=9, Break=10, Intro3=11, Ending3=12, Fill3=13, Fill4=14):

| Campo | Origem | Uso |
|---|---|---|
| `numerator/denominator` | StyleElementInfo `encTs` | `ticksPerBar` |
| `chordTable.entries[24]` | `nChordEnt` + entries (StyleElementInfo) | quality → índice de CV |
| `trackCfg[8]` (`keyLo/keyHi/ntt/msb/lsb/program/expression`) | TrackConfig (8×6 bytes) + NTT global (v0) ou 8 bytes NTT (v2) | transposição |
| `cvs[]` (`available`, `tracks[]`, `lengthTicks`) | Chord Variation | conteúdo/ativação |
| `cvWithDataMask` | StyleElementInfo | quantos CVs válidos |

**NTT (transposição):**
- Drum (track 0) e Percussion (1) **nunca** transpõem.
- NTT tipo `(ntt >> 5) & 0x07 == 1` (**Fixed**) não transpõe.
- Bass (track 2): segue a fundamental do baixo (slash) do acorde.
- Demais (Bass já incluído acima; Acc track 3..7): `target = root + adapt(interval)` (adapta 3ª/7ª conforme `quality`), wrap para o semitom mais próximo, respeitando `keyLo/keyHi`.
- **Premissa:** estilos gravados em C (sourceRoot=0). CVs usam o `ChordTable` do arquivo; sem chord table, cai em **CV0**.

**Subonhos importantes:** MIDITrackMap mapeia trilha crua → slot; cada trilha referencia a trilha crua via `map[rel]`; trilhas fora de range são ignoradas (proteção OOB adicionada — ver `KorgStyleModel.cpp`).

## 4. Motor: comportamento (KorgMidiStylePlayer)

- `setDocument(doc, Verified)`: para, clona o doc; **BPM: 0 → clock interno 120** (só scheduler; o LCD continua mostrando 0); head-beats por compasso = `numerator`; `totalBars` = lengthTicks/ticksPerBar.
- **Bank/PC antes das notas** (CC0/CC32/PC), channel-encoded.
- **ACCOMP ON** = todas as trilhas; **OFF** = só `ch 9` (drums).
- `setActiveElement(id)`: **agendado na virada** do compasso (`loopTick % ticksPerBar == 0`); VAR aplica na virada; um `VAR` selecionado define a "base" (`variationElement_`) para retorno de one-shots.
- `setActiveElementImmediate(id)`: aplica **agora** (usado com o player parado: troca imediata de MAIN; e nos "one-shots armados").
- `setActiveCv(cv)`: **agendado** (CV por acorde/forçado).
- **One-shots** (`INTRO*`, `FILL*`, `BREAK`): tocam e retornam ao `baseVar`; se o usuário clicar outra seção **durante** o one-shot, ela vira **destino** (não corta o one-shot).
- `ENDING`: toca até o fim e **stop + panic**; se clicar outra seção durante o ending, ele é cancelado na virada.
- **`setChord(root, quality, bass, valid)`** (feed do `MidiInputManager` via `korgChordRecognizer_`):
  - No próximo compasso, se o CV do `VAR` for outro e houver ChordTable, troca o CV na virada.
  - Transpõe as notas por NTT em tempo real (drum/percussion fixos; baixo segue a fundamental; Acc adapta 3ª/7ª).
  - Notas ativas são rastreadas → **note-off sempre com a nota transposta correta**; flush de ativas ao trocar seção/CV.
- **STOP** = stop + `korgRouter_->panicActiveChannels()` (Note Off rastreadas + `CC 123` por canal ativo; sem `CC 121` global).

**Telemetria:** `currentBar/currentBeat/beatsPerBar/totalBars` são atualizados no laço; `MainWindow::updateTelemetry()` os exibe no LCD (`Bar: N | Beat: N | Var: X` + pauzinhos de beat) quando um estilo Korg está carregado; caso contrário usa o `ArrangerCore` (Yamaha) como antes.

## 5. Botões do RhythmStrip × motor (Korg) — tabela consolidada

| Ação | Parado (player stop) | Tocando |
|---|---|---|
| MAIN A–D | troca **imediata** (só aceso) | agenda → **virada**; com **AUTO FILL** ligado: toca `FILL n` (A→F1, B→F2, C→F3, D→F4) e entra no MAIN |
| INTRO 1–3 | **arma** (START inicia por ele; ao terminar volta ao MAIN) | agenda → toca e volta ao MAIN |
| FILL 1–4 | **arma** | agenda → toca e volta ao MAIN |
| BREAK | **arma** | agenda → toca e volta ao MAIN |
| ENDING 1–3 | **arma** | agenda → toca até o fim e **para** |
| AUTO FILL ON/OFF | — | Off: MAIN direto; On: FILL na virada |
| SYNC START | **arma**; a 1ª tecla/acorde (`noteOn` do MIDI IN) inicia o ritmo (respeita o gate Live/Lab) | — |
| ACCOMP ON/OFF | ON: todas as trilhas · OFF: só drums (ch9) | idem |
| START/STOP | START inicia; STOP = stop + panic (e desmarca botão se bloqueado sem Korg) | — |

- **Nome do ritmo no LCD nunca é sobrescrito** (removida a conexão `sectionLabelRequested → setStyleStateText`). O clique de seção não altera o nome.
- `START` em **LIVE sem Korg** (`BlockNoKorg`): **não inicia**; o botão START/STOP volta a apagado; a instalação permanece em Trial/Live. O nome do ritmo permanece.
- Seção só é clicável no engine quando há dados; elemento sem dados = botão desabilitado + LED cinza.
- One-shot clicado durante VAR: ficam como "pendente" piscando; VAR mostra aceso estável; nunca dois MAINs sólidos.
- **Modo Yamaha vs Korg**: `setKorgElementMode(true)` (default ao carregar `.STY`) → cliques emitem `elementSelected`; botões MAIN/FILL etc. só vão ao motor Korg nesse modo. No modo Yamaha continuam `variationSelected`/`fillTriggered`.

## 6. MainWindow: pontos de encaixe

- `loadKorgStyleFile(path, index)` — caminho único de carga (parser + `configureKorgStripForDocument` + `setBpmValue` + **salva nome do ritmo no LCD** + `korgStyleLoaded_`). Todos os sites de carga (7 pontos) chamam este método.
- `setOperationMode()` — Live bloqueia simulação (`setSimulationLocked`); Laboratory libera.
- `PLAY (STRIP toggle)`: gate `decideStyleStart` (`LiveShow`+sem Korg → `BlockNoKorg`: botão desmarca) → `korgStylePlayer_->start()`.
- `noteOnReceived`: alimenta `korgChordRecognizer_` → `player.setChord(...)`; se `SYNC START` armado e parado → `startStopButton()->setChecked(true)` (→ `playToggled(true)` → gate).
- `elementSelected`: roteamento stopped/playing + AUTO FILL + log de simulação (`SIM SECT …`).
- `configureKorgStripForDocument`: disponibilidade por CV + `setKorgElementMode(true)` + marcação do ativo.
- `korgChordRecognizer_` usa **todas** as notas dos MIDI INs (sem zona de acordes) — ver Limitações.

## 7. Testes (CTest 23/23 — Debug e Release)

| Teste | Cobre |
|---|---|
| `KorgStyleModelTests` | guarda 8 trilhas / `tempoBpm == 0`; elementos/CVs parseados |
| `KorgMidiStylePlayerTests` | Bank/PC/elemento, troca de seção na virada, armar INTRO parado, **destino durante FILL**, CV por acorde (ChordTable), transposição NTT (inclui Drum fixo) |
| `KorgStartGateTests` | `decideStyleStart` (Live+sem Korg ⇒ Block; Lab ⇒ Simulate) |
| `RhythmStripElementTests` | disponibilidade, ativo/pendente (blink), `elementSelected` (Korg) vs `variationSelected` (Yamaha), `autoFillEnabled` |
| `P2_3IntegrationTests` | contrato do motor (VAR1→FILL→MAIN), immediate vs virada |
| `P2_3E2ETests` | **E2E real**: MainWindow + `.STY` FAVORITE01, cliques reais, `activeKorgElement()`, `simulationLog()`, LCD (nome/Bar/Beat/Var), BPM 0, **SYNC START via MIDI IN**, INTRO→MAIN A, **FILL armado parado**, LIVE sem Korg (START bloqueado + FILL armado) |

## 8. Invariantes / armadilhas

1. **Nunca sobrescrever `KorgStyleModel.cpp`** sem rodar `KorgStyleModelTests` (mata o arquivo em sobrescritas anteriores).
2. `tempoBpm == 0` **é legal** (Ballada 1). UI mostra 0; o scheduler usa 120 **interno** apenas para a thread do player.
3. **NTT**: NUNCA transpor Drum/Perc. Bass segue a fundamental; Acc adapta 3ª/7ª. NTT Fixed (`(ntt>>5)&7 == 1`) → sem transposição.
4. **NTT assumido `sourceRoot = 0`** (estilo em C) e mapa de qualidade simplificado (ver `korgChordSlotForQuality`/`adaptIntervalForQuality` em `KorgMidiStylePlayer.cpp`).
5. **LiveShow sem Korg = `BlockNoKorg`** (sem simular); botão START/STOP desmarca sozinho.
6. **ACCOMP OFF = só canal 9**; nunca escrever no Korg fora dos canais 8..15 pelo `MidiOutputManager` (fica pelo gate do firewall — canal de drums 9 existe no Korg).
7. **Notas ativas são rastreadas** (`activeOut`) → note-off sempre consistente; **flush** ao trocar seção/CV (evita "nota presa").
8. **Nome do ritmo no LCD nunca é sobrescrito** (removido `sectionLabelRequested → setStyleStateText`).
9. Em **stopped**, FILL/INTRO/BREAK/ENDING não "tocam no vazio" — ficam **armados** (o START executa; o one-shot volta/para conforme o tipo).
10. `assert` ativo também no Release (`-UNDEBUG` nos alvos de teste).

## 9. Limitações / Roadmap (não implementados)

- **NTT completo**: NTT types 2–7 detalhados (ex.: retransposição por arquivo/tabela `NTT Table`), NTT>5, e RTR (Retrigger/Release) — hoje: Fixed + transposição simples.
- **`sourceRoot`** real (extrair do `SMF`/tail do track) — assumido **0 (C)**.
- **Zona de acordes (split/lower)**: o acorde detectado usa todas as notas do MIDI IN; não há filtragem de zona (lower) ainda.
- **SYNC START**: não tem botão de "tap" nem opção de 1/2/4 tempos de antecipação; inicia no 1º acorde.
- **Sem áudio interno** para o estilo (Opção A atual: MIDI para o Korg; simulação só loga). Falta decisão sobre FluidSynth/sonoro local (ex.: pré-escuta local sem Korg).
- **BPM real do STS** (`StylePerformances`, submódulo `0x04000108`) — ainda não lido; tempo vem do meta `0x51` (pode faltar → 0 → 120 interno).
- **Yamaha→Korg paridade** não é objetivo aqui; o engine Yamaha existe em paralelo (`ArrangerCore`) e o RhythmStrip usa `setKorgElementMode` para alternar.
- **Validação em hardware** KORG Pa700/Pa4X (canais 8–15, Bank/PC, SysEx identity `0x42`).
- **SYNC START + INTRO**: iniciar com INTRO via armar funciona; não há UI para encadear FILL de INTRO→MAIN automaticamente em cadeias longas (ex.: INTRO→MAIN→ENDING) — usuário aciona cada um.
- **LiveShow + FILL armado**: mantém aceso após STOP; re-clique no MAIN limpa.
- `korgRouter_->handleIncomingNoteOn` ainda encaminha o lower split (8) ao Korg quando `ExternalKorgMidi` — verificar contra a zona de acorde ao integrar no teclado.
