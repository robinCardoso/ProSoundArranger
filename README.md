# ProSound Arranger

Estação arranjadora e reprodutor MIDI/SF2 em **C++20 + Qt 6 (Widgets)**, projetada com separação estrita entre UI, lógica de domínio e motor de áudio em tempo real.

![ProSound Arranger](docs/screenshots/prosound_main.png)

## Arquitetura do Projeto

Consulte sempre a skill [pro-sound-architecture](.agents/skills/pro-sound-architecture/SKILL.md) antes de criar novos módulos:

- **`src/ui/MainWindow.hpp/.cpp`:** Apenas coordenador da interface (monta painéis e conecta sinais). Não deve conter parsing, I/O de arquivos nem manipulação direta de áudio.
- **`src/ui/lcd/`, `src/ui/widgets/`, `src/ui/dialogs/`:** Telas do LCD (`LcdPanel`, `BrowserView`, `KbdSetView`, `PadView`, `SplitView`, `AudioView`, `MenuView`, `MidiPlayerView`), painéis (`MixerPanel`, `PadsAuxPanel`, `RegistrationBar`, `RhythmStrip`, `ChannelStrip`) e diálogos (`PresetPickerDialog`).
- **`src/core/`:** Lógica de aplicação sem dependência de widgets Qt:
  - `ArrangerCore`, `ChordRecognizer`
  - `SoundCatalog`, `CatalogPersistence` (JSON via `QSaveFile` em `AppDataLocation`)
  - `SoundLibraryController` (coordena packs `U1–U10`, 16 famílias GM e canal 10 de bateria)
  - `MidiLibraryManager` (biblioteca compartilhada de `.mid` e múltiplas setlists nomeadas persistentes)
  - `MidiFilePlayer` (leitor SMF Format 0/1 com transporte `Play/Pause/Stop/Seek`, restauração de estado no seek e `Lyrics`)
  - `SpscQueue` (*lock-free* SPSC)
- **`src/audio/`:** Motor de áudio *real-time safe* (sem locks, alocações ou I/O em `renderAudio()`):
  - `AudioEngine` (MiniAudio / WASAPI, contador atômico `totalFramesProcessed()`)
  - `ISoundSource` (interface comum de motores)
  - `SoundFontSource` (TinySoundFont — MIT, com fila crítica + controles contínuos coalescidos `CC 7`, `CC 11`, `PitchBend`)
  - `FluidSynthSource` (FluidSynth 2.5.1 — LGPL-2.1 via linking dinâmico, Reverb/Chorus, moduladores SF2, `sm24`, Exclusive Class, interpolação 7ª ordem)
  - `SoundBankManager` (múltiplos `.sf2` simultâneos com snapshot atômico e seleção de backend)
  - `OfflineMidiRenderer` (renderização determinística offline MIDI+SF2 para WAV)
- **`src/midi/`:** `MidiInputManager` (RtMidi).
- **`ComandosAgents/`:** Histórico e planejamento passo a passo do projeto (`08 Passo` .. `23 Passo`).

## Pré-requisitos (Windows + MSYS2 MinGW64)

Instale o MSYS2 em `C:\msys64` e os pacotes MinGW64:

```bash
pacman -S --needed mingw-w64-x86_64-gcc mingw-w64-x86_64-cmake mingw-w64-x86_64-ninja mingw-w64-x86_64-qt6-base mingw-w64-x86_64-fluidsynth mingw-w64-x86_64-pkgconf
```

## Build e Testes (PowerShell)

```powershell
cmake --preset msys2-mingw64-debug
cmake --build --preset msys2-mingw64-debug

# Necessário incluir C:\msys64\mingw64\bin no PATH para localizar Qt6 e libfluidsynth-3.dll
$env:PATH = "C:\msys64\mingw64\bin;" + $env:PATH
ctest --test-dir build/debug --output-on-failure
```

> **Testes:** os alvos de teste são compilados com `-UNDEBUG`, então `assert()` também
> vale em Release (o `-DNDEBUG` do Release desligaria as asserções). A `Qt6Test.dll`
> é copiada ao lado dos executáveis de teste no pós-build ("rodam por duplo clique").

Para executar a aplicação:

```powershell
.\build\debug\ProSoundArranger.exe
```

## Licenças e Empacotamento (FluidSynth)

- **TinySoundFont (`third_party/tinysoundfont/tsf.h`):** MIT.
- **FluidSynth (`PROSOUND_ENABLE_FLUIDSYNTH=ON`):** LGPL-2.1 (linking dinâmico via `libfluidsynth-3.dll`).
- **Atenção para distribuição fechada:** a DLL do MSYS2 possui dependência transitiva de `libreadline8.dll` (GPL-3.0). Antes de distribuir comercialmente, execute [scripts/build_fluidsynth_noreadline.ps1](scripts/build_fluidsynth_noreadline.ps1) para compilar `libfluidsynth-3.dll` com `-Denable-readline=OFF`.

## Distribuição (Instalador)

- A distribuição para usuários finais será feita via **instalador** (ex.: Inno Setup ou NSIS) empacotando a build **Release** (`msys2-mingw64-release`) junto com todas as DLLs necessárias (Qt 6 via `windeployqt6`, runtime do MinGW64 e `libfluidsynth-3.dll`) e plugins do Qt (`platforms/`, `styles/`, `imageformats/`, etc.).
