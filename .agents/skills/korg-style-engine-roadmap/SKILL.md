---
name: korg-style-engine-roadmap
description: Mapa técnico completo do que já existe no ProSound Arranger (UI, Core, MIDI, Segurança, .SET/.STY) para servir de base ao desenvolvimento do motor de ritmos KORG (com áudio saindo do teclado KORG conectado).
---

# KORG Style Engine — Estado Atual & Mapa Técnico do Sistema

## 1. Objetivo
Construir o motor de execução de ritmos KORG (`.STY` importados de `.SET`) no **ProSound Arranger**, onde:
- Os botões de transporte e variações da UI já existem.
- A seleção e organização (`U1..U10` → `Slot 1..16` categorias → ritmos internos) já existem.
- **O áudio dos ritmos sai do próprio teclado KORG conectado** (via MIDI Out), sem misturar com `.sf2` local.

---

## 2. O Que Já Existe Hoje no Código

### A. Interface (`src/ui/`)
- **`RhythmStrip` (`src/ui/widgets/RhythmStrip.hpp/.cpp`):**
  - Botões físicos na base da tela já prontos e emitindo sinais:
    - `INTRO 1`, `INTRO 2`, `INTRO 3`
    - `MAIN A`, `MAIN B`, `MAIN C`, `MAIN D` (`variationSelected`)
    - `AUTO FILL`, `FILL 1`, `FILL 2`, `FILL 3`, `FILL 4` (`fillTriggered`)
    - `BREAK`
    - `END 1`, `END 2`, `END 3`
    - `SYNC START`, `START / STOP` (`playToggled`)
- **`LcdPanel` & `BrowserView` (`src/ui/lcd/`):**
  - `styleBrowser_`: `U1..U10` no topo, 16 categorias laterais (`Slot 1..16` renomeáveis via `categories.json`), lista central paginada (`Acustico 2 (BPM: —) [Draft]`), botões `Renomear`, `Excluir`, `Promover Verified`, `Importar .SET`, `Voltar`.
  - Cabeçalho superior: `BPM`, `Chord`, `LIVE / LAB` (`OperationModeDialog`), `KORG: Desconectado / Não Verificado / Verificado` (`DeviceVerificationDialog`).
- **`MixerPanel` (`src/ui/widgets/MixerPanel.hpp/.cpp`):**
  - `MIXER 24` (`CH 1..24` com faders, Solo, Mute) e `MIXER VOICE` (`UP1`, `UP2`, `UP3`, `LOW`).
- **`PadsAuxPanel` & `RegistrationBar`:** já montados e conectados no `MainWindow`.

### B. Core & Importação (`src/core/`)
- **`SetStyleImporter` (`src/core/SetStyleImporter.hpp/.cpp`):**
  - Escaneia `.SET/STYLE/*.STY` via cabeçalho `KORF` e extrai os ritmos internos.
  - Copia para `imports/styles/user_<U+1>/slot_<Slot+1>/<NomeReal>.STY` + `.meta.json` (`styleName`, `bankName`, `internalIndex`, `slotIndex`).
  - Gerencia `Draft ↔ Verified` (`.verified`) e nomes das 16 categorias (`categories.json`).
- **`ArrangerCore` & `ChordRecognizer` (`src/core/ArrangerCore.*`, `ChordRecognizer.*`):**
  - Reconhecimento de acordes em tempo real já implementado.
- **`SoundLibraryController` (`src/core/SoundLibraryController.*`):**
  - Bloqueio centralizado de `.sf2` `Draft` em `LiveShow` (`selectSlot()`).

### C. MIDI & Segurança (`src/midi/`)
- **`MidiOutputManager` (`src/midi/MidiOutputManager.*`):**
  - Ponto único obrigatório de envio para `RtMidiOut` (passa por `MidiFirewall::canSend()` e `enqueueAndDrainSysEx()`).
- **`MidiFirewall` (`src/midi/MidiFirewall.*`):**
  - Bloqueia `Draft` e `Deprecated` em `LiveShow`; libera `Draft` em `Laboratory`.
  - Tabela provisória de canais KORG Pa700/Pa4X (`0..2` Upper1..3, `3` Lower, `4` Bass, `5` Drum, `6` Percussion, `7..11` Accomp1..5, `15` Control) — **pendente validação no Pa700 real**.
- **`KorgMidiRouter` (`src/midi/KorgMidiRouter.*`):**
  - `panicActiveChannels()`: envia `Note Off` nas notas rastreadas + `CC 123` apenas nos canais ativos (**sem `CC 121` global**).
- **`KorgIdentityVerifier` & `MidiAuditLogger`:**
  - Handshake `F0 7E 7F 06 01 F7` (`0x42` KORG) e log JSONL em `AppDataLocation/midi_audit.jsonl`.

---

## 3. O Que Ainda Falta Implementar (Motor de Ritmos KORG)
1. **Parser completo de `.STY` (`KORF`):** ler BPM real, compasso, seções (`Intro 1-3`, `Main A-D`, `Fill 1-4`, `Break`, `Ending 1-3`), tracks MIDI e tabelas de transposição/acordes a partir do `internalIndex`.
2. **Motor de Clock & Playback de Estilo:** sequenciador em tempo real que lê o acorde atual do `ChordRecognizer`, aplica as regras de transposição do `.STY` e dispara `Note On/Off`, `CC`, `PC` para os canais de acompanhamento do KORG via `MidiOutputManager` (respeitando `Draft`/`Verified` e `LiveShow`/`Laboratory`).
3. **Ligação com `RhythmStrip`:** conectar `playToggled`, `variationSelected`, `fillTriggered`, `Intro`, `Break`, `Ending`, `Sync Start` ao motor de estilo.
4. **Validação em hardware real (Pa700):** confirmar canais de acompanhamento, *Identity Reply* e resposta do teclado.

## 4. Implementado e Validado (CTest 19/19 — 100%)
- **`KorgStyleModel` (`src/core/KorgStyleModel.hpp/.cpp`):** leitura de TOC `KORF`, `parseStyleByIndex()`, `formatElementsMask()`, e busca de Meta Tempo (`FF 51 03`) sem inventar `120 BPM`.
- **`KorgMidiStylePlayer` (`src/core/KorgMidiStylePlayer.hpp/.cpp`):** thread dedicada (`std::thread` + `steady_clock`) fora da UI, bateria/percussão nunca transpõem, troca de seção na virada de compasso, `panicActiveChannels()` no `stop()`, e contadores lock-free (`currentBar`, `totalBars`, `currentBeat`, `beatsPerBar`).
- **`KbdSetView` (`src/ui/lcd/KbdSetView.hpp/.cpp`):** 4 barras visuais de compasso (`setBeatIndicator` com ocultação dinâmica para `3/4` vs `4/4`), `setClockProgress(bar, totalBars, beat, var)` e `setBankAndMeterText()`.
- **`MainWindow.cpp`:** `stb->itemSelected` carrega automaticamente o `.STY` + `internalIndex` no `korgStylePlayer_` e atualiza o `KbdSetView`.
- **Descompressão `OC31` + BPM Real (`KorgStyleModel.cpp` + `MainWindow.cpp`):** `loadFromFile()` lê a tabela XRef `KBEG` (`dataOffset` por ritmo) e `parseStyleByIndex()` descomprime chunks `OC31`/`OC32`/`OC20` (com fallback bruto), extraindo `tempoBpm` via Meta Tempo `FF 51 03` (mantendo `0` se ausente, sem inventar `120`). Ao selecionar o ritmo em `stb->itemSelected`, se `doc.tempoBpm > 0`, sincroniza o spinbox do cabeçalho via `lcdPanel_->setBpmValue(doc.tempoBpm)`.
