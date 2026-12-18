---
name: pro-sound-architecture
description: Regras de arquitetura modular do ProSound Arranger. Use sempre ao criar novos módulos, telas, diálogos, controllers ou funcionalidades para evitar concentrar lógica em MainWindow.cpp.
---

# Arquitetura Modular — ProSound Arranger

Sempre que implementar novas funcionalidades ou criar novos arquivos no projeto, siga esta separação estrita de responsabilidades:

## 1. Camadas e Diretórios
- **`src/ui/MainWindow.hpp/.cpp` (Apenas Coordenador):**
  - Monta os painéis principais e conecta sinais entre widgets (`MenuView`, `BrowserView`, `LcdPanel`, etc.) e controllers (`SoundLibraryController`, `ArrangerCore`).
  - **Proibido** colocar em `MainWindow`: carregamento de arquivos/SoundFonts, classificação de presets, manipulação direta de catálogo, criação inline de `QDialog`s complexos, ou troca direta de `ISoundSource*` no `AudioEngine`.
- **`src/core/` (Lógica de Aplicação e Domínio — Sem Widgets Qt):**
  - Controllers e modelos (`SoundLibraryController`, `SoundCatalog`, `CatalogPersistence`, `ArrangerCore`).
  - Não devem depender de `QWidget` / `QDialog` para permitir testes unitários rápidos via CTest.
- **`src/audio/` (Motor e Fontes de Áudio — Real-Time Safe):**
  - `AudioEngine`, `SoundBankManager`, `SoundFontSource`.
  - Nunca alocar memória, acessar disco ou destruir instâncias em uso pela thread de áudio; usar snapshots atômicos (`std::atomic<std::shared_ptr<...>>`) e filas *lock-free* (`SpscQueue`).
- **`src/ui/lcd/`, `src/ui/widgets/`, `src/ui/dialogs/` (Interface Isolada):**
  - Cada tela do LCD, painel ou diálogo (`PresetPickerDialog`, etc.) deve ficar em sua própria classe, apenas exibindo estado e emitindo sinais.

## 2. Checklist Obrigatório ao Criar Novos Módulos
1. Colocar o novo arquivo na pasta correta (`core/`, `audio/`, `ui/dialogs/`, `ui/lcd/`, `ui/widgets/`).
2. Registrar os novos `.hpp/.cpp` no `CMakeLists.txt` apenas nos alvos que realmente os utilizam.
3. Criar/atualizar testes unitários em `tests/` e registrá-los no `CTest`.
4. Compilar com `cmake --build --preset msys2-mingw64-debug` e validar com `ctest --test-dir build/debug --output-on-failure` (com `C:\msys64\mingw64\bin` no `PATH`).


## Regra de UI — validação obrigatória

Nenhuma alteração de UI sem validação prévia do usuário. Não criar tela, botão, painel, menu, aba, pop-up, indicador, atalho ou mudança de layout por conta própria.

Antes de qualquer etapa com UI, apresentar primeiro:
1. Onde exatamente vai mexer — tela / painel / aba atual.
2. Mock ou descrição exata do que vai aparecer — texto, posição, comportamento.
3. O que NÃO vai mudar no resto da tela.
4. Print / mock para aprovação.

Só depois da aprovação explícita do usuário a implementação pode começar.

Isso vale especialmente para:
- Status de verificação do teclado (`Desconectado` / `Porta Aberta - Não Verificado` / `KORG Pa700/Pa4X Verificado`)
- Seletor de modo `Laboratory` / `LiveShow`
- Log de auditoria / mensagens bloqueadas
- Qualquer coisa no painel principal de show

Sem aprovação, a etapa de UI não começa.

## Regra de Trust (Draft / Verified / Deprecated) — SOMENTE SysEx / comandos críticos

`MappingTrustStatus` e `OperationMode` NÃO se aplicam a notas, CC, Program Change, Pitch Bend ou Aftertouch.

- **`MidiFirewall::canSend`**: os bloqueios por trust (`Deprecated` sempre; `Draft` em `LiveShow`) valem **apenas quando `ctx.isSysEx == true`**. Para MIDI de canal (notas/CC/PC/PB), o firewall valida só **canal/topologia** e **sempre permite** — independentemente do modo.
- **Ritmos e Sons nunca dependem de `Verified`**: não existe "Promover Verified" para ritmos/sons — o botão foi **removido** do `BrowserView` (junto com o sinal `promoteRequested` e o marcador `.verified`) e `SetStyleImporter::promoteStyleToVerified/demoteStyleToDraft` foram **deletados**. Nada no browser de ritmos/sons usa trust.
- **`SoundLibraryController::selectSlot`** não bloqueia som por trust/modo (sons não são críticos).
- **Onde o trust permanece**: `MidiOutputManager::sendSysEx` (default `Verified`), `MidiFirewall::enqueueAndDrainSysEx`, **Identity Request** (`KorgIdentityVerifier`: `F0 7E 7F 06 01 F7`, fabricante `0x42`) e **SysEx Learn / `SysExActionMapping`** (`KorgMidiRouter`) — mapeamentos aprendidos nascem `Draft` (bloqueados em `LiveShow`) e são liberados ao promover.
- `LAB` vs `LiveShow` passa a diferir **apenas** em SysEx/comandos críticos.

## Convenção de armazenamento STYLE / SOUND (caminho único)

- **STYLE**: `imports/styles/user_<U>/slot_<S>/<Nome>.STY` (+ `.STY.meta.json`), com `U` = 1..10 e `S` = 1..16.
- O browser (`refreshStyleBrowser`) lê de `user_<U>/slot_<S>/`; **clique (`itemSelected`), `deleteRequested` e `promoteRequested` DEVEM usar o mesmo caminho** `user_<U>/slot_<S>/`, mapeando `absSlot` dentro do slot atual (`stb->currentBankIndex()`).
- Nunca ler o diretório "flat" `user_<U>/` (sem `slot_<S>`) — o arquivo não está lá.
- Slots/abas **vazios** ficam desabilitados e com visual apagado (opacidade) no `BrowserView`.

## Motor Korg — estado atual e invariantes (2026-12-18)

- **`src/core/KorgStyleModel.cpp` (NÃO sobrescrever):** decoder KORF (TOC v0/v1 + XRef `KBEG`, OC31/OC32/OC20); mapeia via MIDITrackMap + `trackMapping` + TrackConfig → 8 trilhas nomeadas (Drum/Perc/Bass/Acc1..5) com MSB/LSB/PC. Terreno também para **ChordTable** (`nChordEnt` → `entries[24]`) e **TrackConfig estendido** (`expression`, `keyLo/keyHi`, `ntt` global v0 / por trilha v2). `tempoBpm` = meta `0x51` ou **0** (nunca inventa 120; Ballada 1 = 0 → o scheduler usa 120 só internamente).
- **`src/core/KorgMidiStylePlayer.cpp`:** Bank/PC antes das notas; thread própria (384 PPQN); troca de seção **na virada do compasso**; **one-shot** (INTRO/FILL/BREAK) **arma parado**, toca e **volta ao MAIN** (clicar outra seção durante o one-shot vira destino, sem cortá-lo); **ENDING** toca até o fim e para (panic); **ACCOMP OFF = só canal 9**; **SYNC START** (1ª tecla MIDI IN inicia, respeita o gate); **acorde → CV (ChordTable) + transposição NTT** (Drum/Perc fixos; baixo segue a fundamental; Acc adapta 3ª/7ª; notas ativas rastreadas → note-off correto); STOP = panic; **Lab = simulação (log)**, **Live sem Korg = `BlockNoKorg`**.
- **`src/ui/widgets/RhythmStrip.cpp`:** botões de seção emitem `elementSelected` (modo Korg); **habilitação por disponibilidade de CV**; estado **aceso** (ativo) / **piscando** (pendente); START bloqueado desmarca; **nome do ritmo nunca sobrescrito** no LCD. Telemetria `Bar/Beat/Var` vem do player Korg (`updateTelemetry`) quando há estilo carregado.
- **`src/ui/MainWindow.cpp`:** `loadKorgStyleFile` carrega/inclui nome no LCD (`completeBaseName`); `setOperationMode` (Live trava simulação); `SYNC START` armado → `startStopButton()->setChecked(true)` via gate.
- **Mixer (Fase 2) — reuso do MIXER MIDI 16:** canais 8..15 (CH 9..16) controlam as trilhas Korg via `setTrackVolumeByChannel` / `setTrackMuteByChannel` (CC7 por trilha; volume do estilo = `TrackConfig.expression`); mute/solo em `MainWindow::refreshKorgMixerMutes`; nomes Drums/Perc/Bass/Acc1..5 e faders sincronizados no `loadKorgStyleFile`; o bloco antigo `STYLE MIX` do PadsAuxPanel foi removido.
- **Controles (Fases 3–5):** `RhythmStrip` ganhou **FADE** (Fade-In/Out por ramp de CC7) e **TAP/RESET** (TAP TEMPO parado; RESET ao compasso 1 tocando); `PadsAuxPanel` tem **SYNC STOP** (`kbdNotesHeld_[128]` → para ao soltar a última tecla), **BASS INV** (baixo root×bass; default root), **MAN BASS** (silencia o Bass do estilo e toca nota manual no canal do Bass), **STS 1..4** (PC 64..67 no **Control channel**, default MIDI 1, **nunca 16** — 9..16 são do estilo), **TEMPO LOCK** (mantém BPM ao carregar `.STY`), **MEMORY** (snapshot/restore de BPM/mixer/toggles/var) e **STYLE CHG** (atual↔anterior).
- **START/STOP auto-desmarca** quando o player para sozinho (ENDING/FADE OUT) via `syncKorgSectionState`; `loadKorgStyleFile` guarda `current/previousStylePath_`.
- **VALUE contextual (Fase 11):** `PadsAuxPanel::ValueTarget` = **None / Bpm / MixerChannel** — dial desabilitado em `None`; clique no **BPM do LCD** (`LcdPanel::bpmFieldClicked`/`setBpmFieldFocused`) ou num **fader do MIXER** (`ChannelStrip::focusRequested` → `MixerPanel::midiChannelFocused`) seleciona o alvo (sem label fixo sob o VALUE); **BALANCE/MASTER/OCT/TR sao independentes (nao sao alvos do VALUE)**; girar o VALUE despacha o valor e sincroniza o controle do alvo. `MixerPanel::nudgeMidiChannelVolume` apply no canal do mixer. Rolar listas/menus com o VALUE (browser/preset picker) fica como pendencia.
- **Knobs/BALANCE/MASTER:** `RoundKnob` (QDial custom-painted) para VALUE/BALANCE/MASTER no PadsAuxPanel; BALANCE = balanco KORG **Style x Keyboard** (-64..64) e MASTER = volume geral (0..127) aplicados como ganhos multiplicativos no `KorgMidiStylePlayer` (`setMasterGainPermille`/`setStyleBalanceGainPermille`, dentro de `scaledTrackVolume`) e no `KorgMidiRouter` (`setMasterGainPermille`/`setKeyboardBalanceGainPermille`, dentro de `effectiveVoiceVolume`).
- **Widgets/atalhos de UI:** `HwStripButton` (label `hwStripLabel` + `hwStripBtn` + LED `hwLed`; Toggle/Momentary; `setAvailable`) e o componente padrao de botao (RhythmStrip + card KORG CONTROLS).
- **Registration Memory (Fases 8–9):** `RegistrationBar` (`BANK/MEMORY/1..10/FREEZE`) com backend no `MainWindow`: `regMemory_[10][10]` de `KorgMemorySnapshot` (estado + `stylePath/styleIndex` + `voices[4]`) persistido em `registrations.json` (AppDataLocation). **MEMORY** arma gravacao; slot 1..10 grava/desarma ou restaura; **FREEZE** (Yamaha): ON = recall so as 4 vozes (UP1..3+LOWER: som+volume/mute/solo/oct); OFF = recall completo (recarrega o `.STY` do slot + BPM + mixer + toggles + variacao + vozes). Voz capturada em `voiceIdentity_[4]` (PresetPickerDialog + SoundBrowser) e aplicada via `korgRouter_->sendBankAndProgram` (kind=1 hardware) / `libraryController_->selectPatchOnChannel` (kind=2 library) + `MixerPanel::setVoice*` + `KbdSetView::setSoundPartName`. O toggle do card KORG CONTROLS chama-se **`SNAPSHOT`** (snapshot rapido local). Automacao: `automationSetVoice/automationVoiceName`.

- **Trava de regressão:** `KorgStyleModelTests` (8 trilhas + `tempoBpm == 0`); **CTest 23/23** (Release e Debug, `-UNDEBUG` nos alvos de teste; Release também valida asserts). Ver `korg-style-engine-roadmap/SKILL.md` para o inventário completo.
