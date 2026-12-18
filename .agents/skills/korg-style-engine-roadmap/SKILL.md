---
name: korg-style-engine-roadmap
description: Estado completo e atual (2026-12-18) do motor de ritmos KORG no ProSound Arranger — parser .STY (KORF), Elementos/CVs/NTT, motor real-time, botoes Korg (MAIN/INTRO/FILL/BREAK/ENDING/SYNC START/AUTO FILL/ACCOMP/SYNC STOP/FADE/TAP-RESET), MIXER MIDI 16 reaproveitado (CC7/mute/solo das trilhas), BASS INVERSION/MANUAL BASS, STS 1..4 via Control channel, TEMPO LOCK/MEMORY/STYLE CHANGE, telemetria no LCD, acordes->CV/NTT, testes e invariantes. Use ao mexer em KorgStyleModel / KorgMidiStylePlayer / RhythmStrip / MixerPanel / PadsAuxPanel / MainWindow.
---

# KORG Style Engine + Controles + Registration Memory (P2.0 → Fase 9) — Estado Atual

> Leia junto com `pro-sound-architecture/SKILL.md` (regras de camadas) e `korg-set-style-importer/SKILL.md` (importacao `.SET`/`.STY`). Nunca sobrescreva `KorgStyleModel.cpp` inteiro: alteracoes sao incrementais e o `KorgStyleModelTests` guarda a regressao.
> Docs do plano: `docs/PLANO_KORG_LIVE_CONTROL.md` (arquitetura App=arranjador, Korg=modulo sonoro + fases 1..5) e `docs/PA700_SETUP.md` (setup do Pa700: canais MIDI IN, Control, STS).

## 1. Build & testes (comandos reais)

```powershell
cd C:\Users\Robson\source\Prosound-wk
$env:PATH = "C:\msys64\mingw64\bin;" + $env:PATH
cmake --preset msys2-mingw64-debug      # ou msys2-mingw64-release
cmake --build --preset msys2-mingw64-debug
ctest --test-dir build/debug --output-on-failure   # 23/23
```

- Testes usam `assert` — por isso **todos os alvos de teste compilam com `-UNDEBUG`** (o `-DNDEBUG` do Release desligava as assercoes). O app `ProSoundArranger` continua com `NDEBUG`.
- `P2_3E2ETests.exe` (em `build/*`) instancia o `MainWindow` de verdade, carrega `sf2/OriginalJan2025.SET/STYLE/FAVORITE01.STY`, clica nos botoes (`QTest::mouseClick`) e valida motor + `simulationLog` + LCD. **Reporter `[PASS]`/`[FAIL]`**, grava `P2_3E2ETests.result.txt` ao lado do `.exe`, e pausa so se aberto por duplo clique (console interativo). `Qt6Test.dll` e copiada no pos-build dos testes que usam `QTest`.
- Testes de motor (sem UI): `KorgMidiStylePlayerTests`, `KorgStyleModelTests`, `KorgStartGateTests`, `P2_3IntegrationTests`, `RhythmStripElementTests`.

## 2. Arquitetura

```
.STY (.SET) → KorgStyleBank::loadFromFile → parseStyleByIndex
      → KorgStyleDocument (elements[15], cada 1..6 CVs)
      → KorgMidiStylePlayer (thread propria) → sender →
           SIMULATION: simulationLog_ ("SIM ch=…", "SIM SECT …", "SIM CTRL …") (Laboratory)
           LIVE: MidiOutputManager → RtMidiOut → KORG (canais do estilo 8..15 = MIDI 9..16)

Teclado MIDI IN (KORG/USB) → MidiInputManager → noteOn/noteOff →
      korgChordRecognizer_ → player.setChord(root, quality, bass, valid)  (CV + NTT)
      kbdNotesHeld_[128]  (SYNC STOP)
      SYNC START (1a tecla com start)

MIXER MIDI 16 (MixerPanel)  → volume/mute/solo (ch 0..15) →
      channels 8..15 (CH 9..16) tambem: player.setTrackVolumeByChannel / setTrackMuteByChannel
      (os demais continuam no SoundLibraryController/SF2)
```

Arquivos principais:
- `src/core/KorgStyleModel.{hpp,cpp}` — parser KORF: TOC/XRef `KBEG`, descompressao OC31/OC32/OC20, containerwalking, mapeamento `MIDITrackMap` + `trackMapping` do CV → 8 trilhas nomeadas (`Drum`, `Perc`, `Bass`, `Acc1..5`) com `MSB/LSB/PC`, `expression`, `ntt` e `keyLo/keyHi` por trilha. Guarda: `KorgStyleModelTests` exige **8 trilhas** e `tempoBpm == 0` (Ballada 1 sem meta `0x51`).
- `src/core/KorgMidiStylePlayer.{hpp,cpp}` — motor. Thread `std::thread` + `steady_clock`, 384 PPQN, Bank/PC **antes das notas**, troca de secao **na virada do compasso**, CC7 por trilha (volume do estilo), fade, reset, NTT, chord->CV, one-shots, bass inversion/manual bass.
- `src/core/ChordRecognizer.{hpp,cpp}` — `ChordResult{valid, root, bass, name, quality}`; `quality` = indice do template (0=Major, 1=Minor, 2=Dim, 3=Aug, 4=Sus2, 5=Sus4, 6=Maj7, 7=Dom7, 8=m7, 9=mMaj7, 10=dim7, 11=m7b5, 12=6, 13=m6, 14=add9).
- `src/ui/widgets/RoundKnob.{hpp,cpp}` — `QDial` com pintura propria (trilho escuro, arco ativo, ticks, ponteiro); API igual ao QDial (range/value/valueChanged). Usado em VALUE (contextual: faixa vem do alvo), BALANCE (-64..64, centro 0) e MASTER (0..127).
- `src/ui/widgets/HwStripButton.{hpp,cpp}` — componente padrao de botao do sistema: label (`hwStripLabel`) + `QPushButton` (`hwStripBtn`) + LED (`hwLed`, `ledRole`/`ledOn`); `Mode::Toggle` (LED aceso quando checked) e `Mode::Momentary` (LED aceso enquanto pressionado); `setAvailable()`, `setChecked()` (sem sinais), `button()`. Usado pelo `RhythmStrip` e pelo card KORG CONTROLS.
- `src/ui/widgets/RhythmStrip.{hpp,cpp}` — botoes de secao (`elementSelected(id)`), disponibilidade (`setElementAvailability`), ativo/pendente (`setActiveElement`/`setPendingElement`, blink 80 ms), `setKorgElementMode` (Korg vs Yamaha), **SYNC START** e **SYNC STOP** (na barra, lado a lado: `syncStartToggled`/`syncStopToggled`, accessors `syncStartButton()`/`syncStopButton()`), **FADE** (`fadeRequested`) e **TAP/RESET** (`tapResetRequested`), `autoFillButton()`/`fadeButton()`/`tapResetButton()`.
- `src/ui/widgets/MixerPanel.{hpp,cpp}` + `ChannelStrip.{hpp,cpp}` — **MIXER MIDI 16** (reaproveitado para as trilhas Korg nos canais 8..15), setters/getters usados pelo SNAPSHOT/Registration: `setMidiChannelVolume/Mute/Solo` + `midiChannelVolume()`; **voice strips** (UP1/UP2/UP3/LOW) com `setVoiceInstrument/Volume/Mute/Solo`; `ChannelStrip` tem `volume()/setMuted()/setSoloed()`.
- `src/ui/widgets/PadsAuxPanel.{hpp,cpp}` — card **KORG CONTROLS** (padrao `HwStripButton`): toggles `BASS INV`, `MAN BASS`, `TEMPO LOCK`, `SNAPSHOT`; momentary `STS 1..4`, `STYLE CHG`. Accessors (retornam o `QPushButton` interno): `bassInvButton()`, `manualBassButton()`, `tempoLockButton()`, `snapshotButton()`, `styleChangeButton()`, `stsButton(i)`; signal `snapshotToggled`. Tambem o card GENERAL (**Opcao A — linha unica**, `docs/ui_mockups/`): `valueDial()` = **VALUE contextual (Fase 11)** — `ValueTarget { None, Bpm, MixerChannel }`, default **None** (dial desabilitado); **BALANCE/MASTER/OCT/TR sao controles independentes (como os knobs/botoes fisicos do KORG)** — nao sao alvos do VALUE, sem clique/highlight/sincronizacao; o **campo BPM do LCD** (`lcdBpmSpin` -> `LcdPanel::bpmFieldClicked` -> `ValueTarget::Bpm`, highlight via `setBpmFieldFocused`) ou um **fader do MIXER** (`ChannelStrip::focusRequested` -> `MixerPanel::midiChannelFocused`) seleciona o alvo (highlight `valueFocus=true` no QSS); **NAO ha label fixo sob o VALUE** (nada de "BPM 120" embaixo do dial); girar VALUE aplica no alvo e sincroniza o controle dele nos dois sentidos; sinais `valueTargetChanged(target, ch)`, `mixerValueChanged(ch, v)`. `setBpmValue()` atualiza `bpm_`/label e so o VALUE quando o alvo e Bpm. Bloco `OCT/TR` 2x3 (`hwCompactBtn`), `balanceDial()` (-64..64; `balanceChanged(int)`), `masterDial()` (0..127; `masterVolumeChanged(int)`). `RoundKnob` com knob ~0.62 do arco; card GENERAL sem stretch interno (hug) e `auxCol` com stretch antes do KORG CONTROLS.
  > **SNAPSHOT x MEMORY (Fases 8–9):** o toggle do card KORG CONTROLS e **`SNAPSHOT`** (snapshot local de um slot: `KorgMemorySnapshot`; ligar guarda, desligar restaura). O botao **`MEMORY`** da `RegistrationBar` (barra sob o LCD) e a **Registration Memory real**: liga = arma a gravacao; clicar um slot 1..10 grava e desarma; desligado = slot 1..10 restaura; `BANK` = 10 bancos; persistido em `registrations.json` (AppDataLocation). O slot guarda: BPM, variacao, mixer (volumes/mute/solo ch 0..15), BASS INV, MAN BASS, SYNC STOP, TEMPO LOCK, AUTO FILL, **ritmo (`stylePath`/`styleIndex`)** e **vozes UP1/UP2/UP3/LOWER** (`kind` 1=hardware KORG Bank+PC / 2=library SF2; msb/lsb/pc, name, volume, mute, solo, octave). **FREEZE (Yamaha-style):** OFF = recall completo (ritmo + vozes + estado); **ON = recall troca SO as 4 vozes** (som + volume/mute/solo/octave); ritmo/BPM/mixer/toggles/variaction ficam intactos.
- `src/ui/MainWindow.{hpp,cpp}` — orquestra: `loadKorgStyleFile`, `setOperationMode`, feed de acorde, telemetria do LCD, gate START, SYNC START/STOP, ACCOMP, armar one-shots, mixer (por canal), FADE/TAP/RESET, STS (Control channel), TEMPO LOCK, STYLE CHANGE, SNAPSHOT (`captureKorgSnapshot`/`applyKorgSnapshot`) e Registration Memory (`handleRegistrationSlot`, `loadRegistrations`, `saveRegistrations`, `registrations.json`, `regMemory_[10][10]`). Vozes: `voiceIdentity_[4]` (voz atual de UP1..3/LOW, capturada no `PresetPickerDialog` e no `SoundBrowser.itemSelected`), `applyVoicesFromSnapshot`, `applyKorgSnapshot(s, onlyVoices)`. Automacao: `automationSetVoice(layer, msb,lsb,program,name)`, `automationVoiceName(layer)`. Voz: `korgRouter` getters `voiceVolume/Muted/Soloed/Octave` + `sendBankAndProgram`; library `selectPatchOnChannel(layer, address)`; `KbdSetView::setSoundPartName`.
- `src/ui/widgets/RegistrationBar.{hpp,cpp}` — barra `BANK / MEMORY / 1..10 / FREEZE` com sinais (`memoryToggled`, `freezeToggled`, `slotTriggered(slot0..9)`, `bankChanged(bank0..9)`, `saveRequested`) e accessors `memoryButton()`, `freezeButton()`, `slotButton(i)`, `setMemoryArmed()`, `setFreeze()`, `selectSlot()`. O backend fica no MainWindow.

## 3. Modelo KORF (o que e parseado)

`KorgStyleElement` (15 slots, ordinal do enum `KorgStyleElementId`: Var1..4=0..3, Intro1=4, Intro2=5, Fill1=6, Fill2=7, Ending1=8, Ending2=9, Break=10, Intro3=11, Ending3=12, Fill3=13, Fill4=14):

| Campo | Origem | Uso |
|---|---|---|
| `numerator/denominator` | StyleElementInfo `encTs` | `ticksPerBar` |
| `chordTable.entries[24]` | `nChordEnt` + entries | quality → indice de CV |
| `trackCfg[8]` (`expression/msb/lsb/program/keyLo/keyHi/ntt`) | TrackConfig (8x6) + NTT global (v0) ou 8 bytes NTT (v2) | NTT, transposicao, volume |
| `cvs[]` (`available`, `tracks[]`, `lengthTicks`) | Chord Variation | conteudo/ativacao |
| `cvWithDataMask` | StyleElementInfo | quantos CVs validos |
| `KorgStyleTrackData.expression` | TrackConfig `expression` (default 127 se faltar) | CC7 por trilha |

**NTT (transposicao):**
- Drum (track 0) e Percussion (1) **nunca** transpõem.
- NTT tipo `(ntt >> 5) & 0x07 == 1` (**Fixed**) nao transpõe.
- **Bass (track 2)**: com **BASS INVERSION OFF** (default) → **root** do acorde; com **BASS INVERSION ON** → **bass** (nota mais grave do acorde, `chordBass`); fallback root.
- Acc (track 3..7): `target = root + adapt(interval)` (adapta 3a/7a conforme `quality`), wrap para semitom mais proximo (delta>6 => -12), respeitando `keyLo/keyHi` (`fitNoteIntoRange`).
- **Premissa:** estilos gravados em C (sourceRoot=0). CVs usam o `ChordTable`; sem chord table cai em **CV0**.

## 4. Motor: comportamento (KorgMidiStylePlayer)

- `setDocument(doc, Verified)`: para, clona o doc; **BPM: 0 → clock interno 120** (so scheduler; LCD mostra 0); `numerator` → beats/bar; `totalBars` = lengthTicks/ticksPerBar.
- **Bank/PC antes das notas** (CC0/CC32/PC), channel-encoded; em seguida **CC7 = volume do estilo** (via `scaledTrackVolume(i)` = `effectiveTrackVolume` x fade gain).
- **Volume/mute por trilha (Fase 2):**
  - `setTrackVolume(trackId, 0..127 | -1 auto)`, `setTrackMute(trackId, bool)` — enviam CC7 na hora (canal ativo).
  - `scaledTrackVolume(i) = base x fadeGain x masterGain x styleBalanceGain` (permille 0..1000; `setMasterGainPermille` / `setStyleBalanceGainPermille` reenviam CC7 das trilhas ativas).
  - `setTrackVolumeByChannel(ch, val)` / `setTrackMuteByChannel(ch, muted)` — usado pelo MIXER MIDI 16: mapa canonico `9→Drum(0), 10→Perc(1), 8→Bass(2), 11..15→Acc1..5(3..7)` (demais canais retornam false).
  - `effectiveTrackVolume` = mute ? 0 : (override>=0 ? override : expression do estilo). `activeChannel_[8]`, `trackExpression_[8]`, `trackVolumeOverride_[8]`, `trackMuted_[8]` sao atomicos.
- **ACCOMP ON** = todas as trilhas; **OFF** = so `ch 9` (drums).
- `setActiveElement(id)`: **agendado na virada** (`loopTick % ticksPerBar == 0`); VAR aplica na virada; um VAR selecionado define a base (`variationElement_`) de retorno dos one-shots.
- `setActiveElementImmediate(id)`: aplica **agora** (parado: MAIN imediato; one-shots **armados** para o START).
- `setActiveCv(cv)`: agendado (CV forcado/acorde).
- **One-shots** (INTRO/FILL/BREAK): tocam e voltam ao `baseVar`; clicar outra secao **durante** o one-shot vira **destino** (nao corta; consumido no wrap). **ENDING** toca ate o fim + stop + panic; troca durante ending cancela na virada.
- **`setChord(root, quality, bass, valid)`** (via `korgChordRecognizer_`): CV do VAR pelo `ChordTable` agendado na virada; NTT em tempo real; notas ativas rastreadas (`activeOut[16][128]`) → note-off com a nota transposta certa; **flushActive** ao trocar secao/CV (e libera o bass manual).
- **BASS INVERSION / MANUAL BASS (Fase 4):** `setBassInversion(bool)` (default **false** = root); `setManualBassEnabled(bool)` — silencia a trilha Bass do estilo (skip de `trackId==2` no envio + flush do canal) e toca uma nota manual no canal do Bass (`48 + pc`, C3..B3) seguindo `bassInv ? chordBass : root`; libera em troca de acorde/secao/desligar/stop.
- **FADE / RESET (Fase 3):** `armFadeIn(ms)` (antes de `start()`: gain 0→1), `startFadeOut(ms)` (1→0, depois para+panic), `cancelFade()`, `resetToBarStart()` (volta ao inicio do compasso 1 da secao atual, reenvia Bank/PC+CC7). Ramp de CC7 ~1% por passo (`fadeGainPermille_`), `scaledTrackVolume`.
- **STOP** = stop + `korgRouter_->panicActiveChannels()`; START apos fade-out reseta o gain.
- **`start()`** junta worker antigo; se `fadeTarget_==0` (fade-out concluido) reseta gain/target para 1000.

**Telemetria:** `currentBar/currentBeat/beatsPerBar/totalBars` (compasso DENTRO da secao → em secao de 1 compasso `currentBar` fica sempre 1); `MainWindow::updateTelemetry()` exibe no LCD (`Bar: N | Beat: N | Var: X` + beat indicator) quando `korgStyleLoaded_`.

## 5. Controles na UI × motor (Korg)

### RhythmStrip (barra inferior)
| Acao | Parado | Tocando |
|---|---|---|
| MAIN A–D | troca **imediata** | agenda → virada; AUTO FILL ON: FILL correspondente (A→F1..D→F4) e entra no MAIN |
| INTRO 1–3 / FILL 1–4 / BREAK | **arma** (START inicia por ele; volta ao MAIN) | agenda → toca e volta ao MAIN |
| ENDING 1–3 | **arma** | agenda → toca ate o fim e para (panic) |
| AUTO FILL | — | Off: MAIN direto; On: FILL na virada |
| SYNC START | arma; 1a tecla MIDI IN inicia (respeita gate) | — |
| ACCOMP | ON: todas as trilhas; OFF: so drums (ch9) | idem |
| **SYNC STOP** (toggle) | arma; ao soltar a **ultima tecla** do MIDI IN com o player tocando → para (desmarca START/STOP) | idem |
| START/STOP | inicia; STOP = stop+panic; desmarca sozinho quando o player para sozinho (ENDING/FADE OUT) | — |
| **FADE** | Fade-In (600ms) e inicia | Fade-Out (600ms) e para (com panic) |
| **TAP/RESET** | **TAP TEMPO**: >=2 cliques (intervalo <2.5s) → media → BPM 32..300 (LCD/player) | **RESET** ao compasso 1 |

### PadsAuxPanel — card "KORG CONTROLS" (padrao `HwStripButton`)
- (SYNC STOP fica na barra inferior, ao lado do SYNC START — ver tabela do RhythmStrip.)
- **BASS INV** toggle → `player.setBassInversion`.
- **MAN BASS** toggle → `player.setManualBassEnabled`.
- **STS 1..4** (push) → `sendKorgControlProgram(64+idx, "STS n")` — PC **64..67** no **Control channel** (`korgControlChannel_`, 0-based, default 0 = **MIDI 1**; **nao usar 9..16**, ocupados pelo estilo). Em simulacao loga `SIM CTRL PC=64 (STS 1) ch=1`.
- **TEMPO LOCK** toggle: `loadKorgStyleFile` mantem o BPM atual (`bpmBefore`) ao carregar outro `.STY`.
- **SNAPSHOT** toggle (`snapshotToggled`/`snapshotButton()`): ON guarda, OFF restaura o snapshot rapido — mesmo payload `KorgMemorySnapshot` (ver 'Registration Memory' abaixo).
- **STYLE CHG** (push): alterna `currentStylePath_/Index` <-> `previousStylePath_/Index` chamando `loadKorgStyleFile` (que atualiza o "anterior" a cada troca).

### Mixer (reuso do MIXER MIDI 16)
- `MixerPanel` 16 `ChannelStrip`s (fader/M/S). `midiChannelVolumeChanged/MuteToggled/SoloToggled` vao para `libraryController_` (SF2) **e** para o player Korg por canal (8..15).
- Solo do Korg: `midiMixMute_[16]`/`midiMixSolo_[16]` no MainWindow; `refreshKorgMixerMutes()` → se ha solo em 8..15, muta os nao-solo; senao aplica mute.
- `loadKorgStyleFile` nomeia CH 9..16 (indices 8..15): Drums/Perc/Bass/Acc1..5 e sincroniza os **faders** com `TrackConfig.expression` (`setMidiChannelVolume` bloqueia signals → nao dispara override).
- **Nao existe mais** o bloco antigo `STYLE MIX` no PadsAuxPanel (removido na Fase 2).


### Registration Memory (Fases 8–9) — `RegistrationBar` + `KorgMemorySnapshot`

**Widget `RegistrationBar`** (barra sob o LCD: `BANK | MEMORY | 1..10 | FREEZE`): emite `memoryToggled(bool)`,
`freezeToggled(bool)`, `slotTriggered(slot0..9)`, `bankChanged(0..9)`, `saveRequested()`; accessors para testes/automacao:
`memoryButton()`, `freezeButton()`, `slotButton(0..9)`, `setMemoryArmed()`, `setFreeze()`, `selectSlot()`, `currentBank()`.
`BANK` abre o dialogo com 10 bancos (seleciona o banco atual; `Salvar` → `saveRequested`; `Renomear`/`Excluir` **desabilitados**).

**Payload de um slot — `MainWindow::KorgMemorySnapshot`** (`regMemory_[10 bancos][10 slots]`):
`valid`, `bpm`, `variation`, `volumes[16]`, `mute[16]`, `solo[16]`, `bassInv`, `manualBass`, `syncStop`, `tempoLock`,
`autoFill`, **`stylePath` + `styleIndex`** (ritmo `.STY`), **`voices[4]`** (indice 0=UP1, 1=UP2, 2=UP3, 3=LOWER):
`valid`, `kind` (**1** = hardware KORG → Bank/PC no canal da camada; **2** = library SF2 → endereco do patch),
`msb`, `lsb`, `program`, `name`, `volume`, `mute`, `solo`, `octave`.

**Gravacao:** `MEMORY` ligado (armado) + clique em slot 1..10 → `regMemory_[banco][slot] = captureKorgSnapshot()`,
`saveRegistrations()`, desarma `MEMORY` e marca o slot. Sem `MEMORY` armado, clique em slot restaura.
`captureKorgSnapshot()` junta: estado atual + `currentStylePath_/Index` + `voiceIdentity_[i]` (som) + valores do
`KorgMidiRouter` (`voiceVolume/Muted/Soloed/Octave`).

**Recall (`applyKorgSnapshot(snapshot, onlyVoices)`):**
- **FREEZE OFF (`onlyVoices=false`) = recall completo:** se `snapshot.stylePath` existe e difere do atual →
  `loadKorgStyleFile(stylePath, styleIndex)` (recarrega o **ritmo**); depois aplica BPM, mixer (volumes/mute/solo
  ch 0..15 + `refreshKorgMixerMutes`), BPM/toggles (SYNC STOP, BASS INV, MAN BASS, TEMPO LOCK, AUTO FILL), variacao
  e, por fim, as **vozes**.
- **FREEZE ON (`onlyVoices=true`) = igual YAMAHA com "tudo congelado, exceto Voice":** aplica **somente as 4 vozes**
  (`applyVoicesFromSnapshot`); ritmo, BPM, mixer, toggles e variacao ficam como estao.
- `applyVoicesFromSnapshot`: por camada → `korgRouter_->setVoiceVolume/Mute/Solo/Octave`; `mixerPanel_->setVoiceInstrument`
  + `setVoiceVolume/Mute/Solo`; `lcdPanel_->kbdSetView()->setSoundPartName`; som conforme `kind` (1 →
  `korgRouter_->sendBankAndProgram(layer, msb,lsb,pc)`; 2 → `libraryController_->selectPatchOnChannel(layer, core::MidiAddress{msb,lsb,pc})`); atualiza `voiceIdentity_`.

**Captura da voz (`voiceIdentity_[4]`)**: feita em `openChannelPresetPicker` (PresetPickerDialog aceito) e no
`SoundBrowser.itemSelected`, quando `isVoice && targetCh in 0..3`; `kind` = 1 se Korg externo + patch `isHardwareKorg`, senao 2.
`automationSetVoice(layer, msb, lsb, program, name)` faz o mesmo caminho (kind=1) para testes/E2E.

**Persistencia** (`registrations.json` em `QStandardPaths::AppDataLocation`): `{ "currentBank": 0..9, "banks": [ { "slots": [ null | { bpm, variation, volumes[16], mute[16], solo[16], bassInv, manualBass, syncStop, tempoLock, autoFill, stylePath, styleIndex, voices[4] } x10 ] } x10 ] }`. Slot antigo sem `voices`/`stylePath` continua valido (campos ausentes = valid=false / vazio).

- **Nome do ritmo no LCD nunca e sobrescrito** (sem `sectionLabelRequested → setStyleStateText`).
- `START` em **LIVE sem Korg** (`BlockNoKorg`): nao inicia; START/STOP desmarca; `cancelFade()`.
- Secao sem dados = botao desabilitado + LED cinza; pendente pisca (80ms); ativo solido; nunca 2 MAIN solidos.
- `setKorgElementMode(true)` (default ao carregar `.STY`) → `elementSelected`; Yamaha usa `variationSelected`/`fillTriggered`.

## 6. MainWindow: pontos de encaixe

- `loadKorgStyleFile(path, index)` — carga unica: parser (KorgStyleBank) + `setDocument` + `configureKorgStripForDocument` + `setStyleLoaded(true)` + BPM/nome no LCD + **TEMPO LOCK** + nomes/faders do MIDI 16 + guarda `current/previousStylePath_` + `korgStyleLoaded_` + `korgChordRecognizer_.clear()` + `player.setChord(...,false)`.
- `setOperationMode()` — Live bloqueia simulacao (setSimulationLocked); Laboratory libera.
- `playToggled`: gate `decideStyleStart` (`BlockNoKorg`: desmarca + `cancelFade()`; `Simulate`: limpa log) → `korgStylePlayer_->start()`.
- `elementSelected`: parado = MAIN imediato / one-shot **armado** (`setActiveElementImmediate`); tocando = `setActiveElement` + AUTO FILL; log `SIM SECT …`; `setPendingElement`.
- `syncKorgSectionState` (timer 80ms): quando `player.activeElement()` muda → `setActiveElement` + `setPendingElement(-1)`; **desmarca START/STOP** se o player parou sozinho (ENDING/FADE OUT).
- `noteOnReceived`: `kbdNotesHeld_[note]=true`; `korgChordRecognizer_.noteOn` → `player.setChord`; SYNC START (se armado & parado → `startStopButton()->setChecked(true)`). `noteOffReceived`: `kbdNotesHeld_[note]=false`; **SYNC STOP** (se habilitado, tocando e nenhuma tecla segurada → `startStopButton()->setChecked(false)` → para); `korgChordRecognizer_.noteOff` → `setChord`.
- `fadeRequested`: tocando → `startFadeOut(600)`; parado → `armFadeIn(600)` + `startStopButton()->setChecked(true)`.
- `tapResetRequested`: tocando → `resetToBarStart()`; parado → TAP TEMPO (2+ cliques, media dos intervalos, 2.5s reset, clamp 32..300, `lcdPanel_->setBpmValue` + `emit bpmChanged`).
- `mixerPanel` signals: volume por canal → `player.setTrackVolumeByChannel` (8..15) + SF2; mute/solo → `midiMixMute_/Solo_` + `refreshKorgMixerMutes()` + SF2.
- Fase 11: `mixerPanel::midiChannelFocused(ch)` (fader tocado) → `padsAuxPanel_->setValueTarget(MixerChannel, ch)` + `setValueDialValue(mixerPanel_->midiChannelVolume(ch))`; `padsAuxPanel::mixerValueChanged(ch, v)` → `mixerPanel_->nudgeMidiChannelVolume(ch, v)`; `mixerPanel::midiChannelVolumeChanged` → sincroniza o VALUE quando o alvo e aquele canal.
- `padsAuxPanel::balanceChanged(val)` (KORG Pa: **BALANCE = Style x Keyboard**): val>0 (KBD) → `styleGain = 1000*(64-val)/64`, `player.setStyleBalanceGainPermille(styleGain)`; val<0 (STYLE) → `kbdGain = 1000*(64+val)/64`, `router.setKeyboardBalanceGainPermille(kbdGain)`; 0 = 1000/1000. `padsAuxPanel::masterVolumeChanged(val)` (KORG Pa: **MASTER = volume geral**): permille = round(val*1000/127) → `player.setMasterGainPermille` + `router.setMasterGainPermille` (0..1000).
- `padsAuxPanel` signals: bassInversion/manualBass/tempoLock/**snapshot** toggles, stsSelected, styleChangeRequested (ver §5). `rhythmStrip_` signals: syncStartToggled/syncStopToggled/fadeRequested/tapResetRequested.
- `regBar_` signals (Registration Memory): memoryToggled → `registrationArmed_`; slotTriggered → `handleRegistrationSlot`; freezeToggled → `registrationFreeze_`; bankChanged → `currentRegBank_`; saveRequested → `saveRegistrations()`. `loadRegistrations()` + `setCurrentBank` no start.
- `korgControlChannel_` (0-based, default 0 = MIDI 1) — usado por `sendKorgControlProgram` (LIVE: `midiOutput_->sendProgramChange`; sim: log `SIM CTRL`). Ainda sem UI de configuracao.

## 7. Testes (CTest 23/23 — Debug e Release)

| Teste | Cobre |
|---|---|
| `KorgStyleModelTests` | guarda 8 trilhas / `tempoBpm == 0`; elementos/CVs; expression/chord table |
| `KorgMidiStylePlayerTests` | Bank/PC/elemento, troca na virada, armar INTRO parado, destino durante FILL, CV por acorde, NTT (Drum fixo), **bloco 10 Mixer** (CC7 do estilo, mute/override, ByChannel), **bloco 11 Fase 3** (Fade-In 0→100, Fade-Out para+panic, Reset barra 2→1), **bloco 12 Fase 4** (Bass Inversion ON/OFF, Manual Bass on/off) |
| `KorgStartGateTests` | `decideStyleStart` |
| `RhythmStripElementTests` | disponibilidade, ativo/pendente (blink), `elementSelected` vs `variationSelected`, `autoFillEnabled`, texto MAIN C sem "AUTO FILL" |
| `P2_3IntegrationTests` | contrato do motor (VAR1→FILL→MAIN), immediate vs virada |
| `P2_3E2ETests` | **E2E real**: MainWindow + FAVORITE01, cliques reais, `activeKorgElement()`, `simulationLog()`, LCD (nome/Bar/Beat/Var), BPM 0, SYNC START, INTRO→MAIN, FILL armado, LIVE sem Korg, **4d** (Fade Out desmarca + TAP + Fade In), **4e** (Sync Stop + toggles Bass/Manual), **4f** (STS 1/4 no log, Tempo Lock mantem BPM, SNAPSHOT restaura BPM), **4g** (RegistrationBar: MEMORY arma, slot grava/desarma, recall restaura BPM, FREEZE mantem BPM), **4h** (Fase 9: slot grava voz+ritmo; FREEZE ON so voz; FREEZE OFF voz+BPM; JSON contem stylePath) |

## 8. Invariantes / armadilhas

1. **Nunca sobrescrever `KorgStyleModel.cpp`** sem rodar `KorgStyleModelTests`.
2. `tempoBpm == 0` **e legal** (Ballada 1). UI mostra 0; scheduler usa 120 interno.
3. **NTT**: NUNCA transpor Drum/Perc. Bass = root (default) ou bass/inversao se `bassInversion_`; Acc adapta 3a/7a. NTT Fixed nao transpoe. `sourceRoot = 0` assumido.
4. **BASS INVERSION default = OFF (root)**; `chordBass` so e usado quando ON.
5. **MANUAL BASS**: quando ON, a trilha Bass do estilo e ignorada (skip `trackId==2` + flush do canal) e a nota manual e enviada via `activeOut` no canal do Bass; sempre liberar no off/secao/stop.
6. **MIXER MIDI 16 e a fonte unica** de volume/mute/solo das trilhas Korg (canais 8..15). Nao recriar blocos paralelos (o antigo `STYLE MIX` foi removido). `setMidiChannelVolume` usa `blockSignals` (nao dispara override do player); o player usa `expression` do estilo ate o usuario mexer.
7. **Canais**: estilo ocupa MIDI 9..16 (0-based 8..15; Bass=8(→ch9), Drum=9(→10), Perc=10(→11), Acc1..5=11..15(→12..16)); por isso o **Control channel (STS 1..4, PC 64..67) deve ser um canal livre** (default MIDI 1 = 0-based 0), **nunca 16**.
8. **Notas ativas** (`activeOut`) → note-off com a nota transposta certa; flush ao trocar secao/CV; `flushChannel` para o bass manual.
9. **Nome do ritmo no LCD nunca e sobrescrito**.
10. Em **stopped**, one-shots ficam **armados** (o START executa).
11. **START/STOP desmarca sozinho** quando o player para sozinho (ENDING/FADE OUT) — `syncKorgSectionState`.
12. `assert` ativo tambem no Release (`-UNDEBUG` nos alvos de teste).
13. **TEMPO LOCK** so afeta o carregamento de estilo (mantem BPM); **SNAPSHOT** e a Registration Memory sao estado local (nao MIDI).
15. **FREEZE (Yamaha)**: `applyKorgSnapshot(s, onlyVoices)`; **ON ⇒ recall troca SO as 4 vozes** (UP1..3 + LOWER: som + volume/mute/solo/octave); **OFF ⇒ recall completo** (recarrega o `.STY` do slot se existir e for diferente + BPM + mixer + toggles + variacao + vozes). Nao ha lista configuravel de grupos; o grupo "Voice" e fixo.
16. **Vozes**: `voiceIdentity_[4]` (0=UP1,1=UP2,2=UP3,3=LOW) so e atualizado nos caminhos de selecao (`openChannelPresetPicker`, `SoundBrowser.itemSelected`) e por `automationSetVoice`. `kind=1` (hardware KORG) → `sendBankAndProgram(layer, msb,lsb,pc)`; `kind=2` (library SF2) → `selectPatchOnChannel(layer, address)`. Volume/mute/solo/octave vivem no `KorgMidiRouter::layers_` (getters `voiceVolume/Muted/Soloed/Octave`); ao aplicar, refletir tambem em `MixerPanel::setVoiceVolume/Mute/Solo` e `KbdSetView::setSoundPartName`.
17. **Registro `.STY` no slot e por caminho absoluto** (`stylePath`/`styleIndex`); se o arquivo sumir/mudar de lugar, o recall mantem o estilo atual (nao quebra). `Registrations` e persistido em `registrations.json` a cada gravacao; slot antigo sem `voices`/`stylePath` continua valido.
14. **`currentBar` e barra DENTRO da secao** — em secao de 1 compasso fica sempre 1 (nao usar para "compasso absoluto").
18. **VALUE e contextual (Fase 11)**: NAO voltar a amarrar `valueDial_` ao BPM nem colocar nome/valor fixo embaixo do dial. `ValueTarget = { None, Bpm, MixerChannel }` (so campos da tela). **BALANCE/MASTER/OCT/TR sao independentes** — nunca como alvo do VALUE, sem clique/highlight/sync. O alvo e escolhido no campo BPM do LCD (`LcdPanel::bpmFieldClicked`) ou no fader do MIXER; o BPM so muda com `ValueTarget::Bpm`. `MixerPanel::nudgeMidiChannelVolume` e o caminho do VALUE para o MIXER (seta fader + emite `midiChannelVolumeChanged`).

## 9. Limitacoes / Roadmap (nao implementados)

- **Selecao de estilo no Korg** via CC00/CC32+PC no Control channel — depende de tabela de bancos por modelo; nao implementado.
- **UI de configuracao do canal Control** e do `korgControlChannel_` (hoje constante/member default MIDI 1).
- **Validacao no hardware Pa700** (checklist `docs/PA700_SETUP.md`: MIDI IN Bass=8/Drum=9/Perc=10/Acc=11..15; `Control = 1` para STS; arranger interno/Local Off) — pendente de teste real; loopback MIDI.
- **NTT completo**: NTT types 2–7, NTT Table, RTR; `sourceRoot` real (assumido C).
- **Zona de acordes (split/lower)**: `korgChordRecognizer_` usa todas as notas do MIDI IN.
- **Sem audio interno** para o estilo (modo atual: MIDI para o Korg; simulacao so loga).
- **BPM real do STS** (`StylePerformances`) nao lido (tempo so pelo meta `0x51`, ou 0 → 120 interno).
- **FADE**: tempo fixo 600ms na UI; passo de CC7 sem curva log.
- **TAP/RESET**: reset so ao compasso 1 da secao atual; TAP com 2+ cliques.
- **MANUAL BASS**: nota manual fixa em C3..B3 (48+pc) e monofonica (nao segue as notas reais do teclado).
- **Registration Memory / SNAPSHOT (Fases 8–9)**: `Renomear`/`Excluir` do dialogo BANK desabilitados; FREEZE sem lista configuravel de grupos (fixo: tudo congelado exceto Voice); `stylePath` depende do arquivo `.STY` no mesmo caminho; `kind=2` (library) restaura pelo Bank/PC do patch; `voiceIdentity_` cobre apenas os caminhos de selecao atuais; snapshot nao cobre PADs/efeitos globais nem o estado do `ArrangerCore` Yamaha.
- **VALUE — rolagem de listas/menus** (como no KORG: browser de estilos, preset picker, pop-ups) ainda NAO implementada; hoje o VALUE cobre apenas BPM (campo do LCD) e o fader do MIXER. BALANCE/MASTER/OCT/TR sao controles independentes (nunca alvos do VALUE).
- **STYLE CHANGE**: alterna apenas o estilo anterior em memoria (nao ha tabela de estilos nem "Style Change" do Korg).
- **Yamaha→Korg paridade** nao e objetivo; engine Yamaha (`ArrangerCore`) convive em paralelo.
- `korgRouter_->handleIncomingNoteOn` encaminha o lower split (8) ao Korg no modo `ExternalKorgMidi`.
