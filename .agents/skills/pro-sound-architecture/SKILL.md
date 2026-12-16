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
