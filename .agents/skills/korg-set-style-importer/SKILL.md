---
name: korg-set-style-importer
description: Especialista no sistema de importação de ritmos KORG (.SET / .STY) do ProSound Arranger. Use antes de alterar SetStyleImporter, SetStyleImportDialog, Style Browser ou o parser binário KORF.
---

# KORG .SET / .STY Style Importer — Skill Especialista

## 1. Estrutura Real Confirmada (KORG Pa700 / Pa4X)
- **`.SET` é uma pasta** contendo `STYLE/*.STY` (ex.: `FAVORITE01.STY`, `USER01.STY`).
- **1 arquivo `.STY` = 1 banco** com `N` ritmos internos (ex.: `FAVORITE01.STY` tem 22 ritmos; `FAVORITE03.STY` tem 1 ritmo).
- **Cabeçalho `KORF`:** os nomes reais dos ritmos internos ficam em registros de 24 bytes após `KORF` (`korfIdx + 13`).

---

## 2. Arquitetura e Arquivos
- **Core (`src/core/SetStyleImporter.hpp/.cpp`):**
  - `scanSetDirectory(setDirPath)`: lê `STYLE/*.STY` e extrai os ritmos internos via `KORF` (sem inventar BPM/variações quando não lidos: `bpm = 0` → `BPM: —`, `variationsSummary = "não lidas"`).
  - `importSelectedStyles(...)`: copia cada ritmo selecionado para `<projeto>/imports/styles/user_<N>/slot_<NN>_<NomeReal>.STY` sequencialmente a partir do `startSlot` do banco, consultando `onConflict(slotIdx, existingFile)` (`Overwrite` / `Skip` / `Cancel`).
  - `promoteStyleToVerified(path, opMode)` e `demoteStyleToDraft(path)`: gerenciam o marcador `.verified`.
- **UI (`src/ui/dialogs/SetStyleImportDialog.hpp/.cpp`):**
  - Tema escuro padrão (`#1c2026` / `#e6e8ec`), tamanho inicial `920x620` (mínimo `820x540`).
  - Esquerda: `Arquivos .STY no .SET` com checkbox + `Marcar Todos` / `Desmarcar Todos` + combo `Slot 1..16` **na mesma linha** (habilitado só quando o `.STY` está marcado).
  - Direita: `Ritmo dentro do .STY` com checkbox + `Marcar Todos` / `Desmarcar Todos` independentes.
  - Topo: `Destino: U1 (Ritmos) .. U10 (Ritmos) | Status inicial: Draft (bloqueado em LiveShow)`.
- **Style Browser (`src/ui/lcd/BrowserView.*`, `LcdPanel.*`, `MainWindow.cpp`):**
  - Topo `U1..U10`, 16 slots `Vazio`, botões `Renomear`, `Excluir`, `Promover Verified`, `Importar .SET`, `Voltar` (`Criar`/`Editar`/`Salvar` ocultos).
  - Exibe o nome real limpo (`<NomeReal> (BPM: —) [Draft|Verified]`).
- **Testes (`tests/SetStyleImporterTests.cpp`):**
  - Cobre pasta inexistente, alocação sequencial (`slot_01_`, `slot_02_`, `slot_03_`), conflito `Skip`, `promoteStyleToVerified` bloqueado em `LiveShow` e liberado em `Laboratory`, e `demoteStyleToDraft`.

---

## 3. Regras Invioláveis
1. **Sempre copiar para `<projeto>/imports/styles/user_<N>/`** — nunca depender de caminho externo/pendrive.
2. **Todo ritmo importado nasce `Draft`** — bloqueado em `LiveShow`, liberado em `Laboratory`.
3. **Nunca inventar dados não lidos** — se BPM ou variações não foram lidos do binário, exibir `BPM: —` e `Variações: não lidas`.
4. **Nunca sobrescrever slot ocupado ou rebaixar `Verified` em silêncio** — sempre perguntar ao usuário.
5. **Promoção `Draft → Verified` apenas manual em `Laboratory`** com confirmação explícita (e reversível via `demoteStyleToDraft`).
6. **Áudio no KORG conectado** — ritmos `.STY` disparam MIDI para o teclado, sem misturar com `.sf2` local.

---

## 4. Pendências Conhecidas para Evolução Futura
- **Parser completo de BPM e variações** dentro dos blocos binários após a tabela `KORF`.
- **Teste real no KORG Pa700** para validar tabela de canais e Family/Model Codes.
- **Reprodução/arranjo completo** do `.STY` importado enviando notas/CC/PC ao KORG via `MidiOutputManager` (passando pelo `MidiFirewall`).

## 5. Mapeamento Atual `U1..U10` e `Slot 1..16`
- **`U1..U10`:** correspondem às pastas `imports/styles/user_1/` até `imports/styles/user_10/`.
- **`Slot 1..16`:** geram o prefixo `slot_01_` .. `slot_16_` no arquivo `.STY` copiado e gravam `<arquivo>.STY.meta.json` com `styleName`, `bankName`, `internalIndex` e `slotIndex`.
- **Exibição atual no Style Browser:** `refreshStyleBrowser()` popula a **lista central** (paginada em 4 páginas de 8 itens = 32 itens). As 16 caixinhas laterais (`0..7` esquerda, `8..15` direita) ainda exibem `Vazio` e o sinal `bankSelected(0..15)` ainda não está conectado no `styleBrowser_`.

## 6. Estado Final Validado (Commit `5a4bed2`)
- **Modelo `Slot = Categoria`:** `imports/styles/user_<U+1>/slot_<Slot+1>/<NomeReal>.STY` + `.meta.json` (`internalIndex`) + `categories.json` (nomes das 16 categorias).
- **UI & Navegação:** `bankSelected(0..15)` e `renameRequested` conectados; `SetStyleImportDialog` (`920x620`) com `QCheckBox` + `QComboBox` inline por `.STY` carregando os nomes das categorias.

## 4. Especificação Técnica de Referência (`MOTOR_KORG.md`)
- **PPQN nativo KORG:** `kKorgPpqn = 384`.
- **TOC KORF:** `objectType = 2` (Style) e `objectType = 7` (STS / StylePerformances com BPM).
- **15 Style Elements (bits 0..14):** `Var1..4 (0..3)`, `Intro1..2 (4..5)`, `Fill1..2 (6..7)`, `Ending1..2 (8..9)`, `Break (10)`, `Intro3 (11)`, `Ending3 (12)`, `Fill3..4 (13..14)`.
- **8 trilhas de acompanhamento (canais 0-indexed `8..15`):**
  - `Bass = 8`, `Drum = 9`, `Percussion = 10`, `Acc1..Acc5 = 11..15`.
- **Diferença de saída no ProSound Arranger:** em vez de tocar em `SF2/SFZ` local, o `KorgStylePlayer` envia os eventos MIDI para o **teclado KORG conectado via `MidiOutputManager`** (passando pelo `MidiFirewall`, respeitando `Draft`/`Verified` e `LiveShow`/`Laboratory`).
- **Conflito em lote:** o diálogo de conflito oferece `Sim`, `Sim para Todos`, `Não`, `Não para Todos` e `Cancelar` (que interrompe todos os batches restantes).

## 7. Atualização de Exibição e Motor (CTest 19/19)
- **Exibição limpa:** removida a exibição de `(BPM: ...)` das listas do Style Play e do `SetStyleImportDialog` (exibe apenas `<Nome> [Draft|Verified]` e `<Nome>`), mantendo `bpm` no `.meta.json`.
- **Motor MIDI Out:** `KorgStyleModel` + `KorgMidiStylePlayer` (thread dedicada `std::thread` + `steady_clock`, bateria nunca transpõe) conectados ao `RhythmStrip`.

## 8. Significado Prático de `Draft` vs `Verified`
- **`Draft` ("Rascunho / Em Teste"):** status inicial obrigatório de todo item importado pelo usuário (`.SET`/`.STY`, `.ins`, `.csv`, `.sf2`, `SysEx`).
  - Em **`LIVE` (`LiveShow`):** itens `Draft` são **estritamente bloqueados** (não tocam no show).
  - Em **`LAB` (`Laboratory`):** itens `Draft` são **liberados** para teste seguro no teclado.
- **`Verified`:** status liberado para tocar em **`LIVE`**, obtido apenas após teste em `LAB` e promoção manual (`Promover Verified`), com opção de rebaixamento (`Draft ↔ Verified`).
