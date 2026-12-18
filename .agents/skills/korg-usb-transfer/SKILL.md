---
name: korg-usb-transfer
description: >-
  Especialista em Enviar/Receber ritmos pelo cabo USB do KORG (Pa700/Pa4X) no
  Prosound-wk (Arranjador Pro). Consulte ANTES de mexer em qualquer coisa de
  USB, Enviar, Receber, drive, Media > USB, Media > Load, substituir posicao,
  banco .STY, .SET, .meta.json ou categories.json. Resumo vivo de
  docs/PLANO-KORG-USB.md.
---

# KORG USB Transfer — Skill Especialista (Prosound-wk)

> Alvo: `C:\Users\Robson\source\Prosound-wk`. Nunca outro repositório.
> Esta SKILL NÃO substitui o plano. Fonte da verdade: `docs/PLANO-KORG-USB.md`.
> Se a SKILL e o código (ou o plano) discordarem: **pare e avise o usuário. Não decida sozinho.**

---

## 1. Quando consultar

Palavras-chave: `USB`, `Enviar`, `Receber`, `drive`, `pendrive`, `Media > USB`,
`Media > Load`, `Media > Save`, `substituir posição`, `banco`, `.SET`, `.STY`,
`STYLE/`, `meta.json`, `categories.json`, `KorgUsbTransfer`, `KorgUsbTransferDialog`,
`canTransfer`, `sendBankToDrive`, `receiveBankFromDrive`, `replaceStyleFromDrive`,
`korgUsbRequested`, `btnSendToKorg`, `btnRecvFromKorg`.

Consulte também `korg-set-style-importer` quando o assunto for o importador
`.SET` atual, a leitura KORF e o browser.

---

## 2. Fonte da verdade

- **Plano:** `docs/PLANO-KORG-USB.md` (revisado 2026-12-18, 17 seções).
- **Mock:** `docs/MOCK_KORG_USB_TRANSFER.md` (P-USB.0).
- **Esta SKILL** é o resumo vivo do plano: decisões, invariantes, fases, testes e
  status. Ao divergir, o plano vence até o usuário aprovar mudança.

---

## 3. Fato técnico base

- Em `Media > USB > Enable` o KORG vira **drive USB de massa** no PC.
- É **cópia de arquivo** (`QFile`/`QDir`/`QStorageInfo`). **Sem MIDI, sem SysEx.**
- `Media > Load` e `Media > Save` no teclado continuam manuais.
- Enquanto o KORG está em modo USB, ele **não toca via MIDI**.

---

## 4. Decisões travadas (D1–D5 + atalho §12)

Não mudar nenhuma sem aprovação explícita do usuário.

| ID | Decisão | Plano |
|---|---|---|
| **D1** | **Enviar = banco `.STY` existente no projeto.** Não há editor/save de `.STY` no Prosound-wk ainda. Origem: `*.SET/STYLE/*.STY` ou `imports/styles/user_*/slot_*/*.STY`. | §4.1 |
| **D2** | **Slot é do Receber.** O Enviar escolhe o `.SET` destino no drive (existente ou `+ Novo SET…`). No Enviar não aparece "Slot do sistema"; no Receber não aparece "SET destino". | §4.2 |
| **D3** | **IMPORTACAO e ritmo a ritmo (corrigido 2026-12-18):** a tela "Importar Ritmos de .SET" (`SetStyleImportDialog`) marca ritmos individuais dentro de cada banco; o Slot e **colecao/categoria do usuario** (ritmos de bancos diferentes), nao um banco. P-USB.5 (slot = arquivo-banco) esta **CANCELADO**. | §4.3 |
| **D4** | **Receber, Fase 1 = estilo a estilo** com `SetStyleImporter::importSelectedStyles` (ritmos marcados; um banco de 22 ritmos gera 22 `.STY` no mesmo `slot_<S>/`). **Fase 2 (P-USB.5) CANCELADA** (Slot nao e banco; ver D3). | §4.3 |
| **D5** | **Enviar a partir do ritmo selecionado** — 3 modos: **So o selecionado** (padrao) / **Escolher varios** / **Todos do Slot**. Monta `.STY` NOVO so com os marcados (nunca banco inteiro escondido); ordem = ordem do Slot; limite 48/banco; aviso de som. Receber **(substituir)** = 1 ritmo na posicao. | §4.4-4.7 |

**Atalho do Style Play (§12 / P-USB.3b):** botões `Enviar p/ KORG` e
`Receber do KORG` no Style Browser; habilitados só com item selecionado, em LAB e
parado. Abrem o mesmo dialog com `prefilledMode`, `userIdx`, `slotIdx`, `absSlot`.

---

## 5. Glossário real

| Termo | No código | Significado |
|---|---|---|
| **U1..U10** | `BrowserView::currentCategoryIndex()` 0..9 → `imports/styles/user_<U+1>/` | Abas User do Style Browser. |
| **Slot 1..16** | `BrowserView::currentBankIndex()` 0..15 → `slot_<S+1>/` | **Colecao/categoria montada pelo usuario** (ritmos de bancos diferentes), nao um banco. Nome vem de `categories.json` (`SetStyleImporter::loadCategoryNames`); default "Slot N". |
| **Posição N** | arquivos `.STY` em `slot_<S>/` ordenados por `QDir::Name`; `absSlot` = índice 0-based | "Posição 5" = índice 4. Ordenação por nome muda posição se o nome mudar. |
| **Item** | um `.STY` dentro de `slot_<S>/` | Exibido como `<baseName> [Verified]` (texto fixo, não lê `trustStatus`). |
| **Banco `.STY`** | ex.: `FAVORITE01.STY` | `KorgStyleBank::loadFromFile` → `styleSummaries()` (FAVORITE01 = 22 ritmos). No modelo real, o importador seleciona **ritmos individuais** de dentro do banco. |
| **`.SET`** | pasta `<Nome>.SET/` com `STYLE/*.STY` | Estrutura que o KORG carrega em `Media > Load`. |
| **`.meta.json`** | `<arquivo>.STY.meta.json` | `{styleName, bankName, internalIndex, slotIndex, bpm, bpmManual}`. |
| **`categories.json`** | `imports/styles/user_<U>/categories.json` | Nomes dos slots. Não alterar no Receber. |
| **Trust** | `MappingTrustStatus` | Draft/Verified: só comandos/SysEx. Cópia de arquivo não mexe nisso. |

---

## 6. Invariantes (nunca quebrar)

1. **Estrutura:** destino sempre `<drive>/<Nome>.SET/STYLE/<arquivo>.STY`. **Nunca** `.STY` na raiz do drive. Maiúsculas em `.SET` e `STYLE`.
2. **Nome no drive** = `meta.bankName` + `.STY` (`FAVORITE01.STY`), **não** `styleName`.
3. **Nunca sobrescrever sem perguntar.** Opções: `Sobrescrever` / `Manter os dois` / `Cancelar`.
4. **Manter os dois** → `BASE (2).STY` (próximo livre, `nextFreeName`), informando o nome final.
5. **Backup datado antes de sobrescrever no sistema:** `imports/styles/_backups/user_<U>/slot_<S>/<arquivo>.bak-YYYYMMDD-HHMMSS` (+ meta).
6. **Cópia atômica:** grava `<destino>.part` no mesmo diretório → `flush` → confere tamanho → `rename` ou `MoveFileExW(MOVEFILE_REPLACE_EXISTING)`. **Nenhum `.part` sobrando** após sucesso, cancelamento ou erro.
7. **Receber copia para dentro do projeto.** Nunca lê direto do drive.
8. **`canTransfer(mode, korgPlaying, corePlaying, midiFilePlaying)`** = `mode == Laboratory && !korgPlaying && !corePlaying && !midiFilePlaying`. Durante a cópia, se o play começar ou o drive sumir → aborta e remove `.part`.
9. **Espaço livre:** verificar antes de copiar (tamanho + margem de 1 MiB). Insuficiente → erro, sem criar arquivo.
10. **Sem MIDI/SysEx** no fluxo. Nada de `MidiOutputManager` / `KorgMidiRouter`.
11. **Não mexer em:** motor MIDI (`KorgMidiStylePlayer`/`KorgMidiRouter`), RhythmStrip, Style Play, simulação, Draft/Verified, importação `.SET` atual por pasta/pendrive.
12. **Nomes validados, nunca sanitizados em silêncio (R6):** nome de SET/arquivo inválido = erro com motivo (`setFolderNameError`), sem criar pasta. Proibidos: `..`, `/`, `\`, `:`, `* ? " < > |`, controle, vazio/só espaços, reservados (`CON PRN AUX NUL COM1..9 LPT1..9`), mais de 64 caracteres, terminar com ponto ou espaço. Único ajuste: acrescentar `.SET` se faltar.
13. **Case-insensitive no drive:** não criar `MeuSet.SET` se existir `MEUSET.SET`.
14. **Substituir posição** mantém o nome do arquivo-alvo, troca conteúdo e `.meta.json`, **não cria item extra** e **não muda de Slot**.
15. **Sem commit e sem push** sem autorização explícita do usuário.
16. **Asserts ativos em Release (intencional, R8):** o alvo compila com `-DNDEBUG ... -UNDEBUG`; o `-UNDEBUG` posterior desfaz o NDEBUG. **Não remover esse flag**: sem ele `KorgUsbTransferTests` vira vazio e o ALL PASSED não prova nada.
17. **`simulationLog_` e thread-safe (R12 resolvido):** protegido por `simulationLogMutex_` em `simulationLog()`, `clearSimulationLog()` e `appendSimulationLog()`. Sem mudar formato. Stress E2E 25/25 sem crash (antes 3/25). **`P2_3E2ETests` nao crasha mais.** `MainWindow.cpp:150-160` escreve `simulationLog_` na thread do `KorgMidiStylePlayer`, sem mutex, e a GUI le/limpa sem mutex. **Nao corrigir sem aprovacao do usuario** (toca o caminho do motor). Ate la, `P2_3E2ETests` pode crashar (~12%).
18. **Testes nunca apagam o diretorio de trabalho:** so `imports/` (`removeRecursively` em `build/.../imports`), nunca `QDir::currentPath()`. Testes de dialog usam `QTemporaryDir`.
19. **Drive: checar a pasta antes de copiar e a cada bloco:** worker usa `shouldAbort = abortRequested || !QDir(drv).exists()`; mensagem "O drive do KORG saiu..." e "Nada parcial foi mantido".

---

## 7. Arquitetura

- **Core `src/core/KorgUsbTransfer.{hpp,cpp}`** (puro, sem UI, sem MIDI):
  - Tipos: `UsbTransferDrive`, `UsbDriveBank`, `CopyConflict {Ask, Overwrite, KeepBoth, Cancel}`, `TransferResult`, `ReceiveOptions`.
  - Regras puras: `canTransfer`, `isValidSetFolderName`, `setFolderNameError`, `setFolderNameWithSuffix`, `isValidBankFileName`, `nextFreeName`.
  - Drives: `describeDrive`, `listUsbDrives` (so `DRIVE_REMOVABLE`, R18), `findKorgDriveCandidates`. `UsbTransferDrive` tem `bytesTotal`, `isRemovable`, `looksLikeKorg`.
  - Bancos: `scanDriveBanks`, `driveDestinationPath`.
  - Operações: `sendBankToDrive`, `receiveBankFromDrive`, `replaceStyleFromDrive`.
- **`KorgStyleBankBuilder.{hpp,cpp}` (novo, P-USB.6):** monta `.STY` novo so com os ritmos marcados. Formato KORF: container(0x01) + KORF hdr(0x02) + TOC(0x05) + chunks raiz + xref(0xFE "KBEG"). Copia cada chunk raiz verbatim (payload comprimido autocontido), reconstrói TOC no MESMO formato da fonte (ver 0/1) e xref com novos offsets; valida por reload + byte-a-byte; erro sem fallback. `KorgStyleBank` ganha acessores so de leitura: `styleRawChunk(i)` e `tocEntry(i)`.
- **`SetStyleImporter.{hpp,cpp}`** estendido: `SlotConflictAction` com `KeepBoth`; backup datado e escrita atômica. `ReceiveOptions.onConflict` é extensão **aprovada** (2026-12-18), usada quando `conflict == Ask`. Chamadores antigos (`SetStyleImportDialog`) devem continuar idênticos.
- **Dialog `src/ui/dialogs/KorgUsbTransferDialog.{hpp,cpp}`:** `QDialog` modal + `QStackedWidget`. Construtor: `(canTransferNow, blockReason, projectRoot, driveRootsOverride, Prefill, parent)`. `Prefill::Mode { None, Send, Receive, Replace }`. Sinais: `browserRefreshRequested(int,int)` (Receber), `itemReplaced(int user,int slot,int absSlot)` (Receber substituindo). Modo Replace: User/Slot travados, lista de RITMOS (um por linha), pre-selecao por `bankName + internalIndex`, botao "Substituir" com confirmacao. Copia em `QThread`. Drive ausente: erro "KORG nao encontrado" antes de copiar.
- **`MenuView`:** botão `korgUsbBtn_` (objectName `menuKorgUsbBtn`) entre Pacote e Configurações; sinal `korgUsbRequested()`.
- **`MainWindow`:** `openKorgUsbDialog()` (conecta `korgUsbRequested`); `refreshStyleBrowser(int user, int slot)` é método membro; `setupStyleBrowser()` faz as conexões do browser.
- **`BrowserView`:** `selectedAbsSlot()` / `selectAbsSlot(int)` / `hasUserSelection()` (escolha do usuario; auto-selecao interna nao conta). `selectionChanged(int)` no clique. Botoes `btnSendToKorg` e `btnRecvFromKorg` (visiveis via `setKorgUsbVisible(true)`); habilitacao via `setKorgUsbEnabled(enabled, tooltip)` feita pelo `MainWindow::updateKorgUsbButtons()` (timer 500 ms + `selectionChanged` + refresh).

---

## 8. Armadilhas conhecidas

1. **Blocos duplicados do Style Browser: RESOLVIDO no código (medido 2026-12-18).** Há 1 `setupStyleBrowser()` (`MainWindow.cpp:1826`, chamado em L831), 6 `connect(stb, ...)` (1 por sinal) e 1 handler de `itemSelected` no `stb` (L1854). Um clique em slot = 1 emit = 1 execução. Não reintroduzir blocos duplicados.
2. **Seleção no `BrowserView`:** `selectedAbsSlot()`/`selectAbsSlot()` existem. Ao `setItems`, a seleção deve ser preservada se válida, senão `-1`.
3. **Importador antigo apagava antes de copiar** (sem backup). Corrigido no plano com `.part` + backup + replace atômico. Não reintroduzir.
4. **Ordenação por nome muda a posição** ao renomear. Após Receber, reselecionar e informar a nova posição.
5. **FAT32 é case-insensitive** e tem nomes reservados. Validar antes de criar pasta.
6. **Drive pode sumir no meio da cópia.** Tratar como erro, remover `.part`, manter o destino antigo.
7. **Play iniciado no meio da cópia** aborta a operação.
8. **`processEvents` no loop de cópia é proibido.** Cópia em thread de trabalho.
9. **Disco fixo do PC virava `[KORG]` (R18):** D: com `.SET` na raiz era listado como KORG. So `DRIVE_REMOVABLE` entra; `[KORG]` so com marcador; sem removivel -> "KORG nao encontrado". Label mostra `total:` e `livre:`.
10. **Confirmacao de Enviar (R19):** inserir a confirmacao ANTES de `busy_`/`showPage(kProgress)`; inserida depois, o cancelamento deixava a UI presa em Progresso (bug achado por teste).
11d. **Seletor por id vence `:disabled` generico:** `QPushButton#usbSendStartBtn { bg azul }` sobrepoe `QPushButton:disabled`. Precisa de regra explicita `QPushButton#usbSendStartBtn:disabled`. Check ✓ precisa `image: url(...)` no `::indicator:checked` (QSS sozinho pinta o quadrado). Compactar: sem `addStretch` + `resizeToContent()`; imprimir prova com `QWidget::grab().save()` em `build/release/usb_ui_proof/`.
11c. **QSS do dialog deve cobrir QRadioButton/QLineEdit/QListWidget::indicator:** o tema global (`prosound_dark.qss` via ThemeLoader) nao tem regra base para esses widgets; sem regra, usam a paleta clara e ficam ilegiveis no dialog escuro. O builder copia e valida estilo+STS (mesmo pos) byte a byte (`KorgStyleBankBuilderTests`).
11b. **Combo repopulado precisa de selecao explicita:** apos `clear()` + `addItem`, `currentIndex` pode ficar -1 (Enviar desabilitado). Apos repopular, `setCurrentIndex(itemAnterior >= 0 ? itemAnterior : 0)`. "Enviar" so habilita com drive+SET (`refreshSendButtons`); no modo 1 a origem e texto travado (`usbSendOriginLabel`); a nota de sons (`usbSendSoundNote`) fica sempre visivel.
11. **Enviar monta banco novo (R20/R23):** 3 modos; nunca banco inteiro escondido; builder le TOC v0/v1 e **emite v0**, copiando o par estilo(objectType 2/chunk 6)+STS(objectType 7/chunk 9); valida reabrindo + byte a byte. Limite **48** ritmos/banco (R21). Aviso de som obrigatorio na confirmacao (R22).

---

9. **Auto-selecao virava escolha do usuario:** `setItems` selecionava o item 0 e isso habilitava os botoes KORG. Corrigido com `userSelected_` (teste: "auto-selecao interna nao conta").
10. **QSS com objectName antigo:** apos renomear objectNames (R5) os estilos sumiram sem erro. Teste `testQssSelectorsMatchObjectNames` garante que todo `Tipo#nome` aponta para um objectName existente.
11. **Backup de substituicao tem `.meta.json` junto:** `backupFileTo` copia `<arquivo>.bak-<ts>` e `<arquivo>.bak-<ts>.meta.json`. Ao contar backups, ignorar `.meta.json`.
12. **Windows nao remove pasta com arquivo aberto:** nao e possivel simular a remocao do drive no meio da escrita de forma deterministica. Use predicado (`transferMustAbort`) + teste do bloco 9 do core.
13. **`MainWindow` sai de LAB e desliga a simulacao:** o teste precisa chamar `setSimulateNoKorg(true)` de novo apos voltar para LAB.
14. **Mensagem de LIVE no MainWindow:** o texto do codigo e "Indisponivel em LIVE - mude para LAB." (hifen, nao travessao). O catalogo do plano foi alinhado.

## 9. Fases e gates

| Fase | Entrega | Status (2026-12-18) | Gate |
|---|---|---|---|
| **P-USB.0** | Mock + revisão do plano | **FECHADA** (aprovada pelo usuário) | — |
| **P-USB.1** | Core + extensão SetStyleImporter + `tests/KorgUsbTransferTests.cpp` | **CONCLUÍDO (2026-12-18).** Matriz §18 do plano: 36/36 PASS. CTest Debug 24/24 e Release 24/24. | CTest 100% Debug+Release e matriz 36/36 — atendido |
| **P-USB.2** | Consolidar browser; `refreshStyleBrowser` membro; seleção no `BrowserView` | **Código FEITO** (medido). **Gate manual pendente** (smoke do browser). | Smoke manual sem mudança visual |
| **P-USB.3** | Dialog + botao `MenuView` + wiring `MainWindow` + objectNames + QSS + deteccao de drive (R18) + confirmacao de Enviar (R19) | **CONCLUIDO (2026-12-18)**: `KorgUsbUiTests` 168/168; CTest Release 26/26 e Debug 26/26; stress E2E 25/25 (R12). | Gate CTest 100% — atendido |
| **P-USB.3b** | Botoes `btnSendToKorg`/`btnRecvFromKorg` ligados ao dialog, a selecao e a LIVE/tocando | **CONCLUIDO (2026-12-18)**: habilitacao, Enviar pre-preenchido, Receber substituindo (pre-selecao, confirmacao, backup, mesma posicao, selecao mantida, sem item extra, Slot travado). CTest Release 26/26 e Debug 26/26. | Gate CTest 100% — atendido |
| **P-USB.4** | Validacao manual no KORG Pa700 | **ABERTA - NAO TESTADO no hardware.** Roteiro: plano §23. | Checklist no Pa700 |
| **P-USB.6** | Enviar: montar banco novo `.STY` so com os ritmos marcados (3 modos) | **CONCLUIDO (2026-12-18)**: `KorgStyleBankBuilder` + UI 3 modos; `KorgStyleBankBuilderTests` PASS; `KorgUsbUiTests` 168/168; CTest Debug/Release 26/26. | mock + testes — atendido |
| **P-USB.5** | ~~1 arquivo-banco `.STY` por slot~~ | **CANCELADO (2026-12-18): conceito errado.** Slot nao e banco; importacao e ritmo-a-ritmo. Nao e fase futura. | — |

**Regra de gate:** parar em cada gate, esperar aprovação do usuário e só então avançar.

---

## 10. Testes
- **Suite de UI:** `tests/KorgUsbUiTests.cpp` — 138 checagens (dialog + `MainWindow`): LIVE/tocando, Enviar nos **3 modos** (1/varios/todos), contador, regras (nenhum marcado, nome repetido, >48), conflito, confirmacao com aviso de som, Receber e Receber substituindo, menu, QSS, deteccao de drive.
- **Comandos:** `ninja -C build/release KorgUsbUiTests KorgStyleBankBuilderTests KorgUsbTransferTests`; `ctest --test-dir build/release`. Flag `-UNDEBUG` nos alvos de teste.
- **Estado (2026-12-18):** CTest Debug 26/26 e Release 26/26; `KorgUsbUiTests` 168/168; `KorgStyleBankBuilderTests` ALL PASSED; stress E2E 15/15 sem crash (R12).

### 10.1 Automatizados (`tests/KorgUsbTransferTests.cpp`)
- **Matriz item a item (36 linhas) está em `docs/PLANO-KORG-USB.md` §18.** Resumo atual: **36 PASS**, 0 PARCIAL, 0 NOT COVERED, 0 FAIL.
- **Asserts ativos em Release:** flags `-DNDEBUG ... -UNDEBUG` (o `-UNDEBUG` posterior desfaz o NDEBUG). Não remover esse flag, senão o teste vira vazio.
- Usar `QDir::temp()` para drive simulado e `projectRoot`. **Nunca** escrever em `imports/` do repositório.
- **Validação (R6):** `setFolderNameError` / `isValidSetFolderName` rejeitam `..`, `/`, `\`, `:`, `*?"<>|`, reservados e vazio, com motivo; nada é sanitizado em silêncio. `isValidBankFileName` valida `*.STY`.
- **Enviar:** cria `<drive>/MeuSet.SET/STYLE/FAVORITE01.STY`; sem `.STY` na raiz; sem `.part`; conteúdo idêntico. Conflito: `KeepBoth` → `(2)`, `Overwrite` substitui, `Cancel` não altera, `nextFreeName` com `(3)`. `..` ou barra no SET é rejeitado. Cancelamento no meio remove `.part` e mantém o destino antigo.
- **Receber:** `scanDriveBanks` acha o banco e a contagem; `receiveBankFromDrive` cria `user_1/slot_1/*.STY` + `.meta.json` e não toca `categories.json`; conflito cria backup em `_backups/` e substitui; `KeepBoth` cria `(2)`.
- **`replaceStyleFromDrive`:** mesmo nome, conteúdo novo, backup, meta atualizado, posição preservada.
- **Regras puras de `canTransfer`:**
  - `(LiveShow,false,false,false)` → false
  - `(Lab,true,false,false)` → false
  - `(Lab,false,true,false)` → false
  - `(Lab,false,false,true)` → false
  - `(Lab,false,false,false)` → true
- **Sem MIDI:** `KorgUsbTransfer.cpp` não referencia `MidiOutputManager` nem `KorgMidiRouter`.
- **Regressão:** `KorgStyleModelTests`, `P2_3E2ETests`, `RhythmStripElementTests`, `KorgMidiStylePlayerTests`, `KorgStartGateTests`, `P2_3IntegrationTests`.

### 10.2 E2E leve (P-USB.3) — sem hardware
- Abrir o dialog pelo menu (`menuKorgUsbBtn`), com `driveRootsOverride` apontando para pasta fake.
- LAB parado: `usbBtnSend`/`usbBtnRecv` habilitados. LIVE: desabilitados com aviso. Tocando: desabilitados com aviso.
- Enviar com conflito → arquivo no drive fake. Receber → arquivo no projeto temporário.
- Pré-seleção do §12 (P-USB.3b): `selectAbsSlot(4)` habilita os botões; Enviar pré-preenche `FAVORITE01.STY`; substituir mantém o nome e cria backup.

### 10.3 Manual no hardware (P-USB.4)
Checklist §13.3 do plano: detectar drive, enviar e carregar no `Media > Load`, editar e receber, substituir a posição 5, bloquear em LIVE e tocando, desligar o cabo no meio sem arquivo quebrado.

### 10.4 Como rodar
```powershell
# Release
$env:PATH = "C:\msys64\mingw64\bin;" + $env:PATH
ninja -C build/release ProSoundArranger P2_3E2ETests
ctest --test-dir build/release --output-on-failure
```
```powershell
# Debug (preset msys2-mingw64-debug, pasta build/debug) — confirmado 2026-12-18
cmake --preset msys2-mingw64-debug
ninja -C build/debug
ctest --test-dir build/debug --output-on-failure
```
Ambos os presets: 26/26 em 2026-12-18 (inclui KorgStyleBankBuilderTests; stress E2E sem crash apos R12).

---

## 11. Como atualizar esta SKILL

Ao fechar cada fase, acrescentar uma entrada em §13 (log de fases) com:
- o que foi feito;
- arquivo e linha;
- teste que prova (nome do teste e resultado);
- decisão nova, se houver.

Regras:
- **Não apagar regra antiga** sem autorização do usuário.
- **Não mudar decisão travada (D1–D5)** sem aprovação.
- **Não inventar regra** que não esteja no plano. Se faltar algo, perguntar.
- Atualizar o status da §9 ao fechar gate.

---

## 12. Divergências plano × código — registro de decisões (2026-12-18)

Fonte: `docs/PLANO-KORG-USB.md` §19 (R1–R8).

| ID | Tema | Decisão | Estado |
|---|---|---|---|
| R1 | Duplicados do browser | Medido: 1 setup, 1 handler `itemSelected` no `stb`, 1 emit por clique. Código = plano. | Plano atualizado |
| R2 | Dialog | `Prefill` + `canTransferNow` + `blockReason`. | Aprovado |
| R3 | `ReceiveOptions.onConflict` | Extensão aprovada. | Aprovado |
| R4 | Botões do Style Play | `btnSendToKorg` / `btnRecvFromKorg`. Não ligados ao dialog. | Aprovado; P-USB.3b parcial |
| R5 | objectNames do dialog | 36 nomes distintos (plano §11); nenhum repetido; QSS coberto por teste. | **RESOLVIDO** |
| R6 | Nome de SET inválido | Rejeitado com erro (`..`, `/`, `\`, `:`, vazio, reservados). Não sanitiza. Único ajuste: `.SET` acrescentado. `sanitizeSetFolderName` removida. | **RESOLVIDO** |
| R7 | P-USB.1 | Concluído: matriz 36/36 PASS; CTest Debug e Release 26/26 (apos builder). | **CONCLUÍDO** |
| R8 | Asserts em Release | `-UNDEBUG` intencional (ver invariante 16). Não remover. | Registrado |

**Regra de sincronia (vigente):** código melhor que plano → atualizar plano e SKILL e avisar. Código pior que plano → corrigir código. Plano, SKILL e código devem dizer a mesma coisa; se não disserem, parar e avisar.

## 13. Log de fases (atualizar a cada gate)

- **2026-12-18 — P-USB.0:** plano revisado e mock aprovado. FECHADA.
- **2026-12-18 — P-USB.1 (parcial):** `src/core/KorgUsbTransfer.{hpp,cpp}` (arquivo e linhas no plano §18), `tests/KorgUsbTransferTests.cpp`, registro no CMake (`CMakeLists.txt`, `KorgUsbTransferTests`). Debug 24/24; Release 24/24; teste ALL PASSED nos dois. Matriz §18: 26 PASS, 4 PARCIAL, 6 NOT COVERED, 0 FAIL. Pendente: cobrir NOT COVERED/PARCIAL e decidir R6.
- **2026-12-18 — P-USB.2 (código feito):** `MainWindow::setupStyleBrowser()` consolidado (`MainWindow.cpp:1826`), `refreshStyleBrowser(int,int)` membro (L1775), `BrowserView::selectedAbsSlot()/selectAbsSlot()`. Contagem: 1 setup, 6 connects no `stb`, 1 handler de `itemSelected`, 1 emit por clique. Pendente: smoke manual.
- **2026-12-18 — P-USB.3 (parcial):** `KorgUsbTransferDialog.{hpp,cpp}` (Prefill + canTransferNow + blockReason); `MenuView::korgUsbRequested` (`MenuView.cpp`); `MainWindow::openKorgUsbDialog` (L1976). Compila em Release e Debug. Pendente: objectNames (R5) e E2E com drive fake.
- **2026-12-18 — P-USB.3b (parcial):** `btnSendToKorg`/`btnRecvFromKorg` criados e ocultos em `BrowserView.cpp`, sem ligação ao dialog. Pendente: ligação e R4 concluído.
- **Não iniciado:** P-USB.4 (hardware). P-USB.5 cancelado (conceito errado).
| R9 | Extensões de API | `setFolderNameWithSuffix`, `setFolderNameError` (novas); `sanitizeSetFolderName` (removida); `sendBankToDrive(..., freeBytes)` (seam de teste, último parâmetro); `ReceiveOptions.failedNames` e `importSelectedStyles(..., failedNames)` (saída de falhas). | Registrado |
| R10 | Checagem de espaço | Antes de criar pastas. `0` bytes livres agora bloqueia (antes passava). | Registrado |
| R11 | Fim de linha | `core.autocrlf=true`; CRLF no working tree nao gera diff. | Registrado |
| R12 | Race do log de simulacao | **RESOLVIDO**: `simulationLogMutex_` em getter/clear/append. Stress E2E 25/25 sem crash (antes 3/25). Aprovado pelo usuario. | **Resolvido** |
| R13 | Seams de teste | `MainWindow::setKorgUsbDriveRootsOverride(QStringList)` (so teste); `sendBankToDrive(..., freeBytes)`. | Registrado |
| R14 | objectNames novos | `usbSendInfoLabel`; QSS coberto por teste. | Registrado |
| R15 | Textos | Catalogo alinhado ao codigo (hifen em "Indisponivel em LIVE - mude para LAB."). | Registrado |
| R16 | Granularidade da substituicao | Lista de RITMOS (22 para FAVORITE01), pre-selecao por `bankName + internalIndex`. | Registrado |
| R17 | Asserts em teste | `-UNDEBUG` nos alvos de teste (inclui `KorgUsbUiTests`). Nao remover. | Registrado |
| R18 | Deteccao de drive | So `DRIVE_REMOVABLE`; disco fixo nunca (D: virava [KORG]); `bytesTotal`; [KORG] so com marcador; sem removivel -> "KORG nao encontrado". | **Resolvido** |
| R19 | Confirmacao de Enviar | "Confirmar envio" (Drive/Pasta/Arquivo/ritmos) antes de copiar; Nao cancela sem copiar. | **Resolvido** |
| R20 | Enviar = montar banco novo (3 modos) | So o selecionado / Escolher varios / Todos do Slot. Ordem do Slot. **Implementado.** | **Resolvido** |
| R21 | Limite por banco | **48** (Pa700: 24x48=1.152; manual `BANKxx.STY 1-1...1-48`). Acima bloqueia. | Registrado |
| R22 | Aviso de som | Confirmacao: "leva so os ritmos; sons precisam ja estar no SET de destino." | Registrado |
| R23 | TOC sempre v0 | Le v0/v1, emite v0; par estilo+STS. | Registrado |
| R24 | UI Enviar P1/P2 | Origem travada no modo 1; Enviar so com drive+SET; erro junto do drive; placeholders; acentos; nota de sons; modal 470px. P3 em backlog (plano §4.8). | **Implementado** |
| R25 | UI Enviar P3 | Lista/dica altura fixa (140px); nome do banco pelo Slot + validacao inline; ajuda sem SET no combo; resumo no modo 1; modal 540px. | **Implementado** |
| R26 | Correcao visual pos-print | Disabled cinza (regra id:disabled vence id), resizeToContent (sem stretch), check ✓ via `assets/icons/usb_check.png`, prints em `build/release/usb_ui_proof/`. Regra: mudanca de tela so apos aprovacao visual do print/mock. | **Implementado** |

- **2026-12-18 — P-USB.1 CONCLUÍDO:** R5 (objectNames unicos), R6 (SET inválido = erro, sem sanitizar), buracos da matriz fechados. Matriz plano §18: 36/36 PASS. Arquivos: `src/core/KorgUsbTransfer.{hpp,cpp}` (`setFolderNameError` ~L212, `sendBankToDrive` espaço logo após `root.exists()`), `src/core/SetStyleImporter.{hpp,cpp}` (`failedNames`), `tests/KorgUsbTransferTests.cpp` (blocos 6 e 7, L417 e L438). Debug 24/24, Release 24/24, teste ALL PASSED nos dois. Sem commit.
- **2026-12-18 — P-USB.3 e P-USB.3b (codigo e testes):** dialog completa (modo Replace, itemReplaced, drive sumido, cancelar, progresso, menu); botoes do Style Play ligados (habilitacao por selecao/LIVE/tocando; Enviar e Receber substituindo a partir da selecao). `KorgUsbUiTests` 168/168 (Release). Arquivos: `src/ui/dialogs/KorgUsbTransferDialog.{hpp,cpp}`, `src/ui/MainWindow.{hpp,cpp}` (`openKorgUsbFromSelection`, `updateKorgUsbButtons`, `korgUsbCanNow`, `slotStylePath`), `src/ui/lcd/BrowserView.{hpp,cpp}` (`hasUserSelection`), `src/core/KorgUsbTransfer.{hpp,cpp}` (`transferMustAbort`), `tests/KorgUsbUiTests.cpp`, `tests/KorgUsbTransferTests.cpp` (blocos 8 e 9).
- **2026-12-18 — revisao final:** 9 bugs (ver plano §21): QSS obsoleto, auto-selecao como escolha, erro generico com drive sumido, drive sumido entre blocos, motivo de aborto do worker, falhas do Receber nao exibidas, substituicao de posicao inexistente, e 2 de processo (arquivo fora do repo e risco de wipe em teste). Cada bug tem teste; dois foram reintroduzidos temporariamente e a suite falhou (sensibilidade).
- **2026-12-18 — R12 aplicado e aprovado:** `simulationLogMutex_`; stress E2E 25/25 sem crash; CTest Release 26/26 e Debug 26/26; gate CTest 100% fechado.
- **2026-12-18 — R18/R19 implementados:** drive so removivel (D: fixo com `.SET` na raiz deixou de virar [KORG]; label mostra total) e confirmacao de Enviar com lista de ritmos. `KorgUsbUiTests` 168/168. Conceito corrigido: importacao ritmo-a-ritmo, Slot = colecao (P-USB.5 cancelado).
- **2026-12-18 — decisao R20:** Enviar monta banco novo `.STY` so com os ritmos marcados (design 4.6-4.7 no plano). Fase P-USB.6 implementada (R20/R21/R22/R23).
- **2026-12-18 — P-USB.6 CONCLUIDO:** `src/core/KorgStyleBankBuilder.{hpp,cpp}` (monta `.STY` novo com estilo+STS; TOC v0; validacao byte a byte) + acessores em `KorgStyleModel`; UI Enviar com 3 modos; `tests/KorgStyleBankBuilderTests.cpp`; `KorgUsbUiTests` 168/168; CTest 26/26 (R20/R21/R22/R23).
- **2026-12-18 — Correcao visual pos-print:** disabled cinza (regra id:disabled), janela compacta (resizeToContent, sem stretch), checkbox com ✓ (PNG `assets/icons/usb_check.png`), prints `sem_drive.png`/`com_drive.png`/`com_drive_marcados.png` em `build/release/usb_ui_proof/`. `KorgUsbUiTests` 168/168; CTest 26/26. Regra nova: mudanca de tela so depois de aprovacao visual do print/mock.
- **2026-12-18 — UI Enviar P3:** lista/dica altura fixa; nome padrao do banco pelo Slot (SERTANEJO.STY) + validacao inline e edicao manual preservada; ajuda sem SET no combo; resumo "Enviar: X → Y" no modo 1; modal 540px. `KorgUsbUiTests` 168/168; CTest 26/26.
- **2026-12-18 — UI Enviar P1/P2:** origem travada no modo 1, Enviar so com drive+SET, erro junto do drive, placeholders, acentos pt-BR, rotulos (Origem / Banco novo (.STY) / SET no KORG), nota de sons, modal 470px. `KorgUsbUiTests` 168/168; CTest 26/26. P3 registrado como backlog (plano §4.8). Bug 14: combo SET vazio apos repopular (currentIndex -1) -> selecao explicita.
- **Pendente (NAO PRONTO):** P-USB.4 hardware Pa700 (roteiro plano §23); aborto em runtime durante a copia (remocao fisica do drive) nao reproduzivel deterministicamente no Windows.
- **Proximo passo (2026-12-18):** (1) aprovacao visual dos prints em `build/release/usb_ui_proof/`; (2) P-USB.4 no Pa700 (roteiro plano §23; validar .STY montado TOC v0 + STS + som); (3) opcional: regras base no QSS global (design system).
