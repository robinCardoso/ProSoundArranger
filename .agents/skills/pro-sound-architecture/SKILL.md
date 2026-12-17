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

## Motor Korg � estado atual e invariantes (2026-12-16)

- **`src/core/KorgStyleModel.cpp` (N�O sobrescrever):** decoder KORF propriet�rio � container `0x01`/`0x02 "KORF"`, **TOC v0/v1** + **XRef `KBEG`** (`dataOffset` por objeto), **decompress�o OC31/OC32/OC20**, decode do **stream compacto** (NoteOn/Off, CC, Aftertouch, PitchBend, Meta, DeltaTime). `parseStyleByIndex` mapeia via **MIDITrackMap** + **CV.trackMapping** + **TrackConfig** ? **8 trilhas nomeadas** (Drum/Perc/Bass/Acc1..5) com **MSB/LSB/PC**. `tempoBpm` = **meta 0x51** se existir, sen�o **0** (nunca 120 default). BPM real Korg vive no **STS/StylePerformances** (futuro).
- **`src/core/KorgMidiStylePlayer.cpp`:** no `start()` envia **Bank/PC por trilha ANTES das notas** (`CC0=MSB`, `CC32=LSB`, `PC` � status **channel-encoded** `0xB0|ch` / `0xC0|ch`); **sem transposi��o** no app (Op��o A: o teclado KORG faz NTT/acompanhamento); **ACCOMP ON/OFF** (OFF ? s� **Drums**/canal 9); **STOP ? panic**; **Modo Simula��o** loga sem enviar (sem �udio/SysEx).
- **`src/ui/widgets/RhythmStrip.cpp`:** controles do ritmo (START/STOP, INTRO/MAIN/FILL/BREAK/ENDING, SYNC START, **ACCOMP**, AUTO FILL) **desabilitados** quando **nenhum ritmo** est� selecionado (`setStyleLoaded`).
- **BPM no LCD:** sempre o do ritmo selecionado; **sem ritmo ? 0** (`LcdPanel` range `0..300`).
- **Trava de regress�o:** `KorgStyleModelTests` exige **8 trilhas** + `tempoBpm == 0` (Ballada 1). Se `KorgStyleModel.cpp` for trocado por um stub, o teste **quebra** � � o guarda contra sobrescrita. **N�o rodar outro agente/writer sobre esse arquivo.**
