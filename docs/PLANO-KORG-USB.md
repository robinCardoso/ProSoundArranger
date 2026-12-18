# Plano — KORG USB: Enviar / Receber Ritmo via Cabo (revisado 2026-12-18)

> Pasta: `C:\Users\Robson\source\Prosound-wk`.
> **Contexto:** o usuario quer enviar um banco `.STY` do sistema para o KORG (Pa700/Pa4X) pelo cabo USB (sem pendrive) e o inverso: editar no KORG, salvar, e trazer para o sistema pelo cabo.
> **Fato tecnico:** em `Media > USB > Enable` o KORG vira **drive USB de massa** no PC. E **copia de arquivo** (sem MIDI/SysEx). O `Media > Load` no teclado continua manual.
> **Regra de ouro:** nao quebrar o que existe. Motor MIDI (`KorgMidiStylePlayer`/`KorgMidiRouter`), RhythmStrip, Style Play, simulacao, Draft/Verified (so SysEx) e importacao `.SET` atual ficam intactos.
> **Implementacao:** nenhuma antes de aprovacao do mock (P-USB.0). Parar em cada gate.

---

## 0. Resumo das correcoes/ampliacoes desta revisao (vs. versao anterior)

1. **Glossario preciso do modelo real** (U1..U10 x Slot 1..16, `categories.json`, item = arquivo `.STY` dentro de `slot_N`, "posicao N" = indice em `QDir::Name`).
2. **Browser consolidado (verificado 2026-12-18, P-USB.2 código feito):** `MainWindow::setupStyleBrowser()` é a única função que conecta o `stb` (style browser). Contagem: `setupStyleBrowser()` chamado 1x (`MainWindow.cpp:831`); `connect(stb, ...)` = 6 (`categorySelected` L1832, `bankSelected` L1835, `renameRequested` L1838, `itemSelected` L1854, `deleteRequested` L1884, `importSetRequested` L1900); `connect(..., &BrowserView::itemSelected)` no `stb` = **1**. Um clique em slot (`BrowserView.cpp:156-160`) emite `itemSelected` **1x** → handler roda **1x**. O `sb` (soundBrowser, L1225-1319) é outro widget, não duplicado. Os "7 blocos" do texto anterior estavam desatualizados. Gate manual de P-USB.2 ainda pendente.
3. **`BrowserView` com seleção (já existe no código):** `selectedAbsSlot()` (`BrowserView.hpp`) e `selectAbsSlot(int)`; `selectedAbsSlot_` preservado ao clique (`BrowserView.cpp:158`). Sinal `selectionChanged(int)` emitido no clique e `itemSelected(bank, absIdx)`. Falta apenas o uso de `selectedAbsSlot()` pelos botões do §12 (P-USB.3b).
4. **"Enviar a partir do item selecionado"**: 3 modos (So o selecionado / Escolher varios / Todos do Slot). Monta um **banco `.STY` NOVO so com os ritmos marcados** (4.4-4.7); nunca envia o banco inteiro escondido. `.meta.json` (`styleName`, `bankName`, `internalIndex`) identifica o ritmo no Slot.
5. **"Receber substituindo posicao"**: o browser exibe o **nome do arquivo** (`baseName + " [Verified]"`). Para manter a posicao, substituir o **conteudo** do arquivo-alvo mantendo o mesmo nome (atualizando `.meta.json`); se o nome mudar, a ordenacao muda — entao re-selecionar e informar a nova posicao. Nova regra explicita.
6. **`SetStyleImporter` precisa de extensao para o nosso fluxo**: hoje `SlotConflictAction = { Overwrite, Skip, Cancel }` e o overwrite apaga antes de copiar (**sem backup**) e nao existe `KeepBoth` ("Manter os dois"). Adicionar `KeepBoth` + `backup` opcional, mantendo o comportamento dos chamadores atuais (`SetStyleImportDialog`).
7. **`canTransfer()` completo**: `!LiveShow && !korgStylePlayer_->isPlaying() && !core_.sharedState().isPlaying && !midiFilePlayer_->isPlaying()`; e **abortar durante a copia** se o play comecar (ou o drive sumir).
8. **Detalhes de copia atomica**: `.part` no mesmo diretorio, `Flush`, verificacao de tamanho, rename/replace atomico (`MoveFileExW(..., MOVEFILE_REPLACE_EXISTING)`), espaco livre com margem, limpeza de `.part` em cancelar/erro, bloqueio de caminhos com `..`/separadores, nomes FAT32, `.SET`/`STYLE` em maiuscula, busca case-insensitive.
9. **Deteccao de drive (R18, 2026-12-18)**: **so `DRIVE_REMOVABLE`** entra na lista. Disco fixo (C:, D:...) nunca, mesmo com pasta `.SET` na raiz (D: virava `[KORG]`). `bytesTotal` exibido. `[KORG]` so com marcador real (`*.SET`/`STYLE` na raiz). Sem drive removivel -> "KORG nao encontrado" (nunca chuta). `GetDriveTypeW` (WinAPI) para `DRIVE_REMOVABLE`; se varios candidatos -> dropdown; botao `Atualizar`; timer para ao fechar; se o drive sumir com o dialog aberto -> volta para "aguardando".
10. **Testes sem poluir o projeto**: `importSelectedStyles`/`importBankFromDrive` aceitam `projectRootPath` (usar `%TEMP%` nos testes) e o dialog aceita `driveRootsOverride` para testes.
11. **Fluxos com estados/erros completos** (catalogo de mensagens pt-BR), confirmacao de cancelar durante copia, UI em thread de trabalho (nao usar `processEvents` no loop de copia).
12. **P-USB.0 ja executado** (mock corrigido em `docs/MOCK_KORG_USB_TRANSFER.md`); fases abaixo com gates e criterios precisos.

---

## 1. Ideia em 1 frase

Escolhi um banco `.STY` no sistema e mando para o KORG pelo cabo USB, sem pendrive; editei um ritmo no KORG e trago para o sistema pelo cabo, sem pendrive.

## 2. O que isso NAO e

- Nao e enviar ritmo por MIDI tocando ao vivo (isso e o motor atual).
- Nao e o sistema controlando a tela do teclado (`Media > USB > Enable` e `Media > Load` continuam manuais).
- Nao e sincronizacao automatica: so transfere quando o usuario clica.
- **Enquanto o KORG esta em modo USB (drive), nao toca via MIDI** — ou se transfere arquivo, ou se toca.
- Nao usa SysEx nem MIDI: **so copia de arquivo** (`QFile`/`QDir`/`QStorageInfo`, sem `MidiOutputManager`/`KorgMidiRouter`).

## 3. Glossario (modelo real do sistema)

| Termo | No codigo | Significado |
|---|---|---|
| **U1..U10** | `BrowserView::currentCategoryIndex()` (0..9) / `imports/styles/user_<U+1>/` | Abas "User" do Style Browser (10). |
| **Slot 1..16** | `BrowserView::currentBankIndex()` (0..15) / `slot_<S+1>/` | Os 16 botoes laterais. Nome exibido = `categories.json` (`SetStyleImporter::loadCategoryNames(userIdx)`; default "Slot 1".."Slot 16"). Ex.: "Slot 7 — SERTANEJO". |
| **Item / posicao N** | arquivos `.STY` dentro de `slot_<S>/` ordenados por `QDir::Name` | Cada item exibido = um arquivo `.STY` (nome = `completeBaseName()` + " [Verified]" fixo). "Posicao 5" = indice 4 nessa lista (`absSlot` de `BrowserView::itemSelected(bankIndex, absoluteSlotIndex)`). |
| **Banco `.STY`** | arquivo `.STY` (ex.: `FAVORITE01.STY`) | Parser: `KorgStyleBank::loadFromFile` -> `styleSummaries()` = N ritmos (FAVORITE01 = **22**). "1 ritmo vive dentro do banco". |
| **`.SET`** | pasta `<Nome>.SET/` com `STYLE/*.STY` | Estrutura que o KORG carrega em `Media > Load`. `SetStyleImporter::scanSetDirectory` le `STYLE/` (ou a propria raiz se nao houver `STYLE/`). |
| **`.meta.json`** | `<arquivo>.STY.meta.json` no slot | `{styleName, bankName, internalIndex, slotIndex, bpm, bpmManual}` gravado por `SetStyleImporter::importSelectedStyles`. Usado para carregar o ritmo (`internalIndex`) e pelo Enviar a partir do selecionado (`bankName`). |
| **Trust** | `MappingTrustStatus` | Draft/Verified e so para comandos/SysEx; a copia de arquivo nao mexe nisso. |

## 4. Decisoes travadas

### 4.1 D1 — Enviar = banco existente no projeto (ainda sem editor)
- O Prosound-wk **nao tem editor/save de `.STY`**. Hoje ele le `.STY` e importa de `.SET`.
- No **Enviar**, a origem e um **banco `.STY` que ja existe no projeto**: ex. `sf2/OriginalJan2025.SET/STYLE/FAVORITE01.STY`, ou o arquivo de banco guardado no slot (copia do banco original). A lista e montada varrendo `.SET` do projeto + `imports/styles/user_*/slot_*/*.STY` (deduplicar por conteúdo/nome de banco; mostrar `— N ritmos` via `styleSummaries`).
- Quando existir editor de STY (fase futura), o mesmo fluxo envia o banco editado.

### 4.2 D2 — Slot e do Receber; o Enviar escolhe o SET destino no drive
- **Enviar:** origem = banco `.STY` (sistema) -> destino = pasta `*.SET` no drive do KORG (existente, dropdown) **ou** `+ Novo SET…` (`Nome.SET/STYLE/`). **Nunca** `.STY` na raiz do drive.
- **Receber:** origem = banco `.STY` no drive do KORG -> destino = **U1..U10 + Slot 1..16** (nome da categoria) no sistema.
- No menu do Enviar NAO mostrar "Slot do sistema"; no Receber NAO mostrar "SET destino".

### 4.3 D3 — Granularidade do Receber (modelo real, corrigido em 2026-12-18)

**CONCEITO CORRIGIDO:** o importador do projeto importa **ritmo a ritmo**, nunca o `.STY` inteiro como banco. A tela real e `SetStyleImportDialog` ("Importar Ritmos de .SET"): bancos a esquerda, **ritmos do banco a direita** (marca so os que quer, ex.: Ballada 1 e Pop 2), cada ritmo com destino User+Slot escolhido. O Slot e **colecao/categoria montada pelo usuario**, com ritmos vindos de bancos diferentes. `importSelectedStyles` recebe `selectedStyles()` (ritmos marcados), nao o arquivo de banco inteiro.

- **Fase 1 (este plano):** import estilo-a-estilo com `SetStyleImporter::importSelectedStyles` (ritmos marcados), gravando em `imports/styles/user_<U>/slot_<S>/<arquivo>.STY` + `.meta.json` (`styleName`, `bankName`, `internalIndex`, `slotIndex`, `bpm`). Ja e o comportamento real.
- **P-USB.5 (1 arquivo-banco `.STY` por slot, browser expandindo N ritmos via `styleSummaries()`):** **CANCELADO — conceito errado para o uso real.** O usuario nao quer slot = banco. Slot e colecao propria; importacao e individual por ritmo.
- **Fase 1 (este plano):** import estilo-a-estilo com o importador atual (`SetStyleImporter::importSelectedStyles`), gravando em `imports/styles/user_<U>/slot_<S>/<styleName>.STY` + `.meta.json` + `categories.json`. Um banco de 22 ritmos selecionado inteiro gera **22 arquivos `.STY`** dentro do **mesmo** `slot_<S>/` (um item por ritmo no browser). Nao quebra o browser.
- **Fase 2 (P-USB.5, separada):** **CANCELADO** — Slot nao e banco; importacao e ritmo a ritmo (ver 4.3). Nao misturar com a transferencia USB.

### 4.4 D4 — Enviar: 3 modos, banco NOVO so com os ritmos escolhidos (DECIDIDO/IMPLEMENTADO 2026-12-18)

A tela Enviar tem um seletor no topo com 3 modos. Os 3 usam o mesmo builder; muda so quantos ritmos entram na lista.

| Modo | Nome | Comportamento |
|---|---|---|
| 1 (padrao) | **So o selecionado** | Sem lista/checkbox. Envia 1 ritmo (o selecionado). Caminho rapido: selecionou, enviou. |
| 2 | **Escolher varios** | Abre a lista do Slot com checkbox; pre-marcado so o selecionado; o usuario marca mais. Contador ao vivo. |
| 3 | **Todos do Slot** | Lista toda marcada para conferencia (ex.: mandar a categoria inteira de uma vez). |

**Ordem = ordem da lista no Slot** (nao a ordem dos cliques). Um ritmo por checkbox (sem duplicata).

**Regras de selecao:**
- Nenhum marcado -> nao envia, erro claro ("Nenhum ritmo marcado...").
- Nome repetido no Slot -> avisa antes ("Ha ritmos com o mesmo nome (X). Enviar assim mesmo?"); o usuario decide.
- Acima do limite de ritmos por banco do Pa700 -> bloqueia e avisa. **Limite = 48** (documentado: Pa700 = 24 bancos x 48 = 1.152 localizacoes; manual de midia mostra `BANKxx.STY 1-1 ... 1-48` e `USER12.STY 12-1 ... 12-48`). Nao e chute.

**Regras do banco montado:** posicoes renumeradas na ordem nova; chunk de cada ritmo byte a byte; validacao reabrindo antes de enviar; nome do banco destino valido e editavel (default `MEUSET.STY`, validado por `isValidBankFileName`); conflito no destino pergunta.

**Aviso de som (obrigatorio, nao bloqueia):** "Este envio leva so os ritmos. Os sons precisam ja estar no SET de destino." Um ritmo referencia timbres; se o `.SET` destino nao tem os sons, no KORG toca faltando/trocado.

### 4.5 D5 — Enviar a partir do ritmo selecionado (secao 12)
O item selecionado vem **pre-marcado** (modo 1 por padrao; se abrir pelo menu, cai no modo 2). O conteudo enviado e o **banco novo montado so com os marcados**; o arquivo original do Slot **nao e tocado**. Receber **(substituir)** continua valendo: 1 ritmo naquela posicao.

### 4.6 Builder do banco novo — `KorgStyleBankBuilder` (IMPLEMENTADO)

**Formato .STY (KORF), confirmado dissecando `FAVORITE01.STY`:** container de chunks `{id(4 BE: tipo,verMaj,verMin,flags) | size(4 BE)}`:
`container(0x01)@0 -> korfHdr(0x02,size 12,"KORF")@8 -> TOC(0x05)@28 -> chunks raiz -> xref(0xFE "KBEG") no fim`.
- **TOC (versao 0):** linhas de 24 bytes: nome(16) + 0,0 + objectType + bank + pos + flag,0,0. (Versao 1 usa propriedades; o builder **sempre emite versao 0** — formato de `FAVORITE01.STY`, valido no Pa — e le qualquer versao via `KorgStyleBank`.)
- **Cada ritmo = 2 entries:** objectType 2 (estilo, chunk tipo 6) + objectType 7 (STS, chunk tipo 9, mesmo `pos`). O builder copia o par inteiro.
- **xref:** payload = `"KBEG"` + offsets(4 cada) + `"KEND"` + contagem; `span = nXref*4 + 20`.
- Cabecalhos `container/korfHdr/tocHdr/xref` tem ids fixos entre os bancos do Pa (so o byte de versao da TOC muda).

**O que copia vs reconstroi:** copia **byte a byte** o chunk de cada ritmo (estilo+STS); reconstroi so o esqueleto (TOC + xref + offsets + size do container). O payload de cada chunk e **comprimido e autocontido** (o decompressor so referencia o proprio output), por isso mover o chunk entre arquivos preserva o ritmo intacto.

**Validacao (obrigatoria, sem fallback):** reabre o arquivo montado com `KorgStyleBank::loadFromFile`: contagem == marcados, nomes na ordem; cada `rawChunk` **byte-identico** ao original. Se TOC de versao desconhecida, fonte sem xref, ou qualquer passo falhar -> **erro, nada enviado**. Nunca usa o banco inteiro como alternativa.

**Acessores novos (so leitura) em `KorgStyleBank`:** `rawData`, `tocEntries`, `tocVersionMajor/Minor`, `rawChunkSpan(i)`, `rawChunk(i)`.

**Fluxo no dialog:** monta em arquivo temp (`QDir::tempPath()/sonus_usb_send/<nome>`) -> conflito no destino -> confirmacao (drive/pasta/banco/lista/sons) -> `sendBankToDrive(temp)` em thread -> remove temp ao final.

### 4.7 Provas do builder e da tela (IMPLEMENTADO — ver §20)

**Core (`tests/KorgStyleBankBuilderTests.cpp`):**
1. Modo 1: banco montado com 1 ritmo (`Acustico 2` de `FAVORITE01.STY`); reabrir: 1 estilo, nome ok, chunk do estilo byte-identico e **chunk do STS pareado byte-identico, com o mesmo pos**. PASS.
2. Modo 2: 3 ritmos de bancos diferentes (FAVORITE01/FAVORITE02/USER01, v0 e v1) na ordem; reabrir: 3 na ordem, chunks byte-identicos. PASS.
3. Modo 3: todos (22) do banco de origem; reabrir: 22 na ordem. PASS.
4. Negativos: vazio, >48 (limite), origem inexistente -> bloqueiam, sem `.part`. PASS.

**UI (`tests/KorgUsbUiTests.cpp`):** modos 1/2/3 no dialog real; contador ao vivo; nenhum marcado bloqueia; nome repetido avisa; >48 bloqueia; conflito Cancelar/Manter os dois; confirmacao mostra drive/pasta/banco/lista + aviso de sons; banco montado tem a contagem certa e a ordem do Slot. 168/168 PASS.

### 4.8 Ajustes de UI da tela Enviar — P1/P2 implementados (2026-12-18); P3 backlog

**P1 (implementado):**
- Modo "Só o selecionado": origem travada — combos User/Slot ocultos e texto `User 1 · Slot 1 — SERTANEJO` no lugar (`usbSendOriginLabel`); nos modos 2/3 os combos aparecem.
- "Enviar agora" desabilitado até haver drive + SET + `canTransfer`; tooltip com o motivo. "+ Novo SET…" desabilitado sem drive.
- Erro junto do campo "Drive do KORG:"; sem drive o combo mostra "Nenhum KORG encontrado" e o botao vira "Procurar de novo".
- Pluralizacao: "1 ritmo" / "N ritmos"; combo de Slot "Slot 1 — SERTANEJO"; combo de User "User 1".

**P2 (implementado):**
- Titulo: janela "KORG USB"; header da pagina "ENVIAR PARA O KORG" (sem repetir 3x).
- Rotulos: "SET no KORG:" e "Banco novo (.STY):"; "Origem:".
- Nota fixa na tela: "Leva só os ritmos; os sons precisam já estar no SET de destino." (`usbSendSoundNote`).
- Acentos pt-BR padronizados nas strings visiveis (não encontrado, inválido, ATENÇÃO, já, só, possível, transferência).
- Drive/SET combos com placeholder ("Nenhum KORG encontrado" / "Nenhum SET no drive").
- Modal compactado (700x470).
- (2026-12-18, apos print) QSS do dialog ganhou QRadioButton/QRadioButton::indicator, QLineEdit e QListWidget::indicator (antes usavam a paleta clara: radios ilegiveis e campo branco); rotulo do Slot corrigido para "Slot 1 — nome".

**P3 (IMPLEMENTADO 2026-12-18):**
1. Lista de ritmos com altura fixa (140px, scroll) e, no modo 1, area de dica de altura igual (`usbSendSingleHint`) — sem "pulo" de layout ao trocar de modo.
2. Nome padrao do banco sugerido pelo nome do Slot (ex.: `SERTANEJO.STY`; fallback `MEUSET.STY`); edicao manual nao e sobrescrita ao trocar o Slot (`sendDestEdited_`); validacao inline no campo (borda vermelha quando invalido).
3. Sem SET: ajuda no proprio combo ("Nenhum SET no drive — use + Novo SET…") em vez de erro vermelho.
4. Modo 1: resumo "Enviar: Acustico 2 → MEUSET.STY" no lugar da linha "Ritmo selecionado" duplicada; contador so nos modos 2/3.
5. Modal 700x540 com a area de dica/lista de altura fixa (sem espaco vazio grande).

**Correção visual (2026-12-18, apos print):**
- "Enviar agora" desabilitado: regra especifica `QPushButton#usbSendStartBtn:disabled` (o seletor por id vencia `QPushButton:disabled` e ficava azul). Agora fundo `#1a1e24`, borda `#2a2f38`, texto `#69737f`.
- Compactacao real: removido `addStretch` da pagina Enviar e adicionado `resizeToContent()` (janela na altura do conteudo da pagina atual, chamado em `showPage`, `refreshSendSets`, `updateSendMode`). Botoes logo abaixo do conteudo.
- Checkbox marcado: `QListWidget::indicator:checked` usa imagem `assets/icons/usb_check.png` (✓ branco 14x14) sobre o quadrado azul.
- Provas visuais (headless grab no `KorgUsbUiTests::testExportSendScreenshots`): `build/release/usb_ui_proof/sem_drive.png` (Enviar cinza), `com_drive.png` (Enviar azul), `com_drive_marcados.png` (modo varios com ✓). Asserts por pixel: dominante do botao (26,30,36) vs (25,118,210); check branco no indicador (0 desmarcado / 30px marcado).
- Regra: mudanca de tela so depois de aprovacao visual do print/mock (P3 foi implementado antes da aprovacao visual; registrado).

## 5. Onde fica na tela

### 5.1 MENU DO SISTEMA (`MenuView`)
```
MENU DO SISTEMA
  Pack Instalacao (Importar / Exportar)
  KORG USB — ENVIAR / RECEBER RITMO     <-- NOVO (entre Pack e Configuracoes)
  Configuracoes
```
- Novo `QPushButton` no estilo dos existentes; clicar emite `MenuView::korgUsbRequested()` -> `MainWindow` abre `KorgUsbTransferDialog` modal (`exec()`).
- Textos genericos: **KORG** (nao "Pa700"); sem artefatos de template.

### 5.2 Dialog inicial (`KorgUsbTransferDialog`, QDialog + QStackedWidget)
```
KORG USB — ENVIAR / RECEBER RITMO

  [ Enviar para o KORG ]
  [ Receber do KORG    ]

  [ Fechar ]
```
- **LIVE (`midiOutput_->operationMode() == OperationMode::LiveShow`)**: o item do menu continua abrindo o dialog, porem aparece aviso `Indisponivel em LIVE — mude para LAB` e os dois botoes ficam desabilitados.
- **Tocando** (`korgStylePlayer_->isPlaying()` ou `core_.sharedState().isPlaying` ou `midiFilePlayer_->isPlaying()`): botoes desabilitados com aviso `Dê STOP antes de transferir`.
- Reavaliar o estado `canTransfer()` toda vez que o dialog e exibido e antes de cada acao (e periodicamente enquanto na tela inicial, via QTimer ~500ms).

### 5.3 Atalho no Style Play (secao 12)
Botoes contextuais ao lado das acoes existentes do Style Browser (ou menu de contexto no item selecionado):
`[ Enviar p/ KORG ] [ Receber do KORG ]` — habilitados somente com item selecionado, em LAB e parado.

---

## 6. Fluxo ENVIAR — sistema -> KORG (generico)

**E1 — Escolher origem (banco no projeto)**
- Dropdown: bancos encontrados no projeto (`*.SET/STYLE/*.STY` em `sf2/` e `imports/styles/`; dedupe por nome/conteudo), exibidos como `FAVORITE01.STY — 22 ritmos` (`KorgStyleBank::styleSummaries().size()`). Se o banco falhar ao abrir: item mostra `(invalido)` e nao selecionavel.
- Sem banco disponivel: estado vazio "Nenhum banco .STY no projeto".

**E2 — Aguardar o drive KORG**
```
ENVIAR PARA O KORG
1. Ligue o cabo USB no KORG (porta USB Device)
2. No teclado: Media > USB > Enable

Status: aguardando o KORG aparecer como drive...     [ Cancelar ]
```
- `findKorgDriveCandidates()` a cada ~1s (QTimer ligado apenas enquanto aguarda/esta no dialogo; para no `reject`/close):
  - `QStorageInfo::mountedVolumes()`: `isValid() && isReady()`, `rootPath() != QStorageInfo::root().rootPath()`, tamanho > 0;
  - preferencia por `GetDriveTypeW(root)==DRIVE_REMOVABLE` (WinAPI) (se indisponivel, aceitar nao-sistema);
  - candidato KORG = tem pasta `*.SET` (busca case-insensitive) ou subpasta `STYLE`; se nenhum candidato com marca, listar todos os removiveis prontos mesmo assim (pode ser drive vazio para recem-criar SET);
  - se houver mais de um: dropdown `Drive: [ E:\ (MeuSet.SET) ▼ ]`; botao `Atualizar`; mostrar espaco livre.
- Quando detectado: `OK — KORG detectado (E:\)` -> `[ Enviar agora ]`.

**E3 — Destino no drive**
- Listar pastas `*.SET` do drive selecionado (case-insensitive), ex. `MeuSet.SET`; + item `+ Novo SET…` que pede o nome (validado; invalido = erro, ver §9.12) e cria `Nome.SET/STYLE/` (maiusculas).
- Validar: destino final SEMPRE `<drive>/<Nome>.SET/STYLE/<arquivo>.STY`. Se a pasta `.SET` existir sem `STYLE/`, criar `STYLE/`. Proibido qualquer caminho fora dessa estrutura (rejeitar `/`, `\\`, `..`, drive diferente do drive escolhido).

**E4 — Conflito (se ja existe `<arquivo>.STY` no destino)**
```
ATENCAO — ja existe FAVORITE01.STY em E:\MeuSet.SET\STYLE
[ Sobrescrever ]   [ Manter os dois ]   [ Cancelar ]
```
- `Manter os dois`: encontra primeiro nome livre `FAVORITE01 (2).STY`, `FAVORITE01 (3).STY`... e informa o nome final no fim.
- `Cancelar`: nada e alterado. **Nunca sobrescrever sem confirmar.**

**E5 — Copia (atômica, com progresso)**
```
Copiando para o KORG...
MeuSet.SET/STYLE/FAVORITE01.STY   ████████░░ 80%   (12,3 / 15,4 MB)
[ Cancelar ]
```
- Antes: checar `bytesAvailable()` >= tamanho do arquivo + 1 MiB de margem; se insuficiente -> erro claro.
- Copia em blocos (1 MiB) em **thread de trabalho** (QThread/QtConcurrent — sem `processEvents`), com progresso (throttle ~50 ms) e flag de cancelamento.
- Escreve `...STY.part` no **mesmo diretorio** do destino; ao final `flush()` + `close()` e confere tamanho; entao:
  - destino nao existe: `rename(.part -> destino)`;
  - destino existe (Overwrite): **replace atomico** com `MoveFileExW(part, dest, MOVEFILE_REPLACE_EXISTING)` (fallback: remove + rename).
- Cancelado / erro / drive sumiu / espaco acabou: fecha e **remove `.part`**; destino antigo permanece intacto. Mensagem clara.
- `.part` residual de execucao anterior: ignorar ou remover (apenas arquivos `.part` dentro do diretorio de destino que pertencem ao mesmo nome).

**E6 — Pronto (carregar no teclado e manual)**
```
OK — FAVORITE01.STY copiado para o KORG
(ou FAVORITE01 (2).STY quando "Manter os dois")

Agora no teclado:
1. Media > USB > Disable
2. Media > Load > MeuSet.SET > STYLE > FAVORITE01.STY
```
- `[ Concluir ]` fecha o dialog. Nenhuma alteracao no estado do app (nao carrega, nao toca).

---

## 7. Fluxo RECEBER — KORG -> sistema (generico)

**R1 — Aguardar o drive KORG**
```
RECEBER DO KORG
1. No teclado, salve antes: Media > Save > Save All / Style
2. Depois: Media > USB > Enable
3. Aguardando o KORG aparecer como drive...
[ Cancelar ]
```
- Mesma deteccao de E2. Ao detectar, listar pastas `*.SET` do drive (presentes) para montar a lista de bancos:
  - `<SET>/STYLE/*.STY` (ou `STYLE` ausente: `<SET>/*.STY`), via `SetStyleImporter::scanSetDirectory(<drive>/<SET>)` + `KorgStyleBank::styleSummaries()`.
  - Mostrar `MeuSet.SET/STYLE/FAVORITE01.STY (22 ritmos)`; falha ao ler banco -> `(ilegivel)` desabilitado.
  - Se a leitura dos bancos for lenta (muitos `.STY`), fazer em thread de trabalho com estado "Lendo bancos..." e progresso/cancelar (nao travar UI).

**R2 — Escolher o que trazer + destino**
```
RECEBER DO KORG — drive E:\

☑ MeuSet.SET/STYLE/FAVORITE01.STY   (22 ritmos)
☐ MeuSet.SET/STYLE/FAVORITE02.STY   (18 ritmos)

Destino: User [ U1 ▼ ]   Slot [ 7 — SERTANEJO ▼ ]
[ Receber ]   [ Cancelar ]
```
- Checkbox por banco (marcar = todos os ritmos do banco). Opcional: expandir para marcar ritmos individuais (estilo-a-estilo).
- Destino = `imports/styles/user_<U>/slot_<S>/` (indices 0-based no codigo; exibicao 1-based: U1..U10, Slot 1..16 + nome de `categories.json`).
- Se o slot nao existir, sera criado.

**R3 — Conflito no sistema**
- Para cada arquivo cujo nome ja exista no slot destino (ex.: `Ballada 2.STY`):
```
Ja existe "Ballada 2.STY" no Slot 7 — SERTANEJO.
[ Sobrescrever (faz backup) ]  [ Manter os dois ]  [ Cancelar tudo ]
```
- **Sobrescrever**: copia o atual para `imports/styles/_backups/user_<U>/slot_<S>/Ballada 2.STY.bak-YYYYMMDD-HHMMSS` (e `.meta.json` correspondente) e so entao substitui (atomico `.part` -> replace).
- **Manter os dois**: grava `Ballada 2 (2).STY` (+ meta) e informa o nome final.
- **Cancelar tudo**: aborta o recebimento inteiro; nada alterado.
- Tambem mostrar a opcao "Aplicar a todos" (para nao perguntar 22 vezes) — opcional P-USB.3.

**R4 — Copia (para dentro do projeto)**
```
Recebendo do KORG...
FAVORITE01.STY   ██████░░░░ 60%      [ Cancelar ]
```
- Copia do drive para `imports/styles/user_<U>/slot_<S>/<styleName>.STY.part` (no projeto), depois rename/replace; **nunca usa direto do drive**.
- Grava `.meta.json` (`styleName`, `bankName`, `internalIndex`, `slotIndex=slotIdx`, `bpm`, `bpmManual=false`) igual ao importador atual.
- Erro/cabo caiu: remove `.part`; o que ja foi concluido anteriormente? **Politica**: cada arquivo e atomico; em erro no meio, manter os ja concluidos e listar os que falharam (nao reverter os anteriores), com mensagem clara. (Regra explicita.)
- Se o slot nao tinha nome de categoria (default "Slot N"), manter — nao altera `categories.json`.

**R5 — Pronto**
```
OK — 22 ritmos recebidos para User U1 · Slot 7 — SERTANEJO
Ballada 1, Ballada 2, Pop 1, ... (22)

[ Concluir ]
```
- Chamar `refreshStyleBrowser(userIdx, slotIdx)` (metodo membro, P-USB.2) e manter a selecao (item/posicao se aplicavel).

---

## 8. Fluxo a partir do ritmo selecionado (Style Play — secao 12)

### 8.1 Onde fica
- Botoes na barra do Style Browser (ao lado das acoes existentes: `Renomear`, `Excluir`, `Importar .SET`...):
  `[ Enviar p/ KORG ] [ Receber do KORG ]` (ou menu de contexto no item).
- Habilitacao: **so com item selecionado**, em **LAB** e **parado**. Sem selecao/LIVE/tocando -> desabilitado + tooltip (`Escolha um ritmo`, `Indisponivel em LIVE — mude para LAB`, `Dê STOP antes`).
- Nao mudar layout de Slot 1..16, lista, Kbd Set/Pad/Split/Audio/Menu. **Gate de UI antes de implementar** (mock aprovado).

### 8.2 Enviar a partir do selecionado
Exemplo: `5: Ballada 2 [Verified]` em User U1 / Slot 7.
1. Dialog abre pre-preenchido:
   - `Ritmo selecionado: 5: Ballada 2`
   - `Banco de origem: FAVORITE01.STY (22 ritmos)` (via `.meta.json`: `bankName`; se faltar, `completeBaseName()` do arquivo).
   - Aviso (a definir em 4.4): mostra a lista de ritmos que vao (ex.: `FAVORITE01.STY: Ballada 1, Pop 2, ... (N ritmos)`) e exige confirmacao. Nao envia N ritmos sem mostrar.
2. Segue E1–E6 usando:
   - **arquivo de origem** = arquivo do slot selecionado (conteudo = banco inteiro);
   - **nome no drive** = `<meta.bankName>.STY` (ex.: `FAVORITE01.STY`), **nao** `<styleName>.STY`;
   - destino = pasta `.SET` no drive / `+ Novo SET…`; conflito/`(2)`/copia atomica iguais.
3. (Futuro) enviar 1 ritmo isolado exige writer `.STY` — fora desta fase.

### 8.3 Receber (substituir) a partir do selecionado
Exemplo: editar `5: Ballada 2` no KORG, salvar e trazer de volta **para a mesma posicao**.
1. Dialog pre-preenchido:
   - `Posicao destino: User U1 / Slot 7 — SERTANEJO / posicao 5`
   - `Ritmo atual: Ballada 2 [Verified]` (nome do arquivo)
2. Aguardar drive (R1). Listar **ritmos** do drive (R16: um por linha, selecao unica, 22 para FAVORITE01): **pre-selecionar** o ritmo com mesmo `bankName` e `internalIndex` (fallback: `styleName`). Se nao existir, o usuario escolhe. Implementado em 2026-12-18.
3. **Confirmacao obrigatoria**:
```
Substituir "5: Ballada 2" pelo ritmo "Ballada 2" vindo do KORG (MeuSet.SET/STYLE/FAVORITE01.STY)?
Um backup datado da versao atual sera guardado.
[ Substituir ] [ Cancelar ]
```
4. **Backup datado** do item atual antes de qualquer escrita:
   - `imports/styles/_backups/user_<U>/slot_<S>/<arquivoAtual>.bak-YYYYMMDD-HHMMSS` + `<arquivoAtual>.STY.meta.json.bak-...`.
5. **Substituicao em posicao exata (regra de nome/ordenacao)**:
   - O browser exibe o **nome do arquivo** (`baseName + " [Verified]"`). Para a posicao 5 **nao mudar**, a substituicao padrao grava o novo conteudo **no mesmo arquivo-alvo** (mantem o nome `Ballada 2.STY`), e atualiza `.meta.json` com o novo `styleName/bankName/internalIndex/bpm` (o nome exibido continua o antigo, mas o ritmo carregado e o novo).
   - Se o usuario quiser **renomear para o nome novo** vindo do KORG (opcional), o arquivo e renomeado — a ordenacao por nome pode mudar a posicao; nesse caso, apos `refreshStyleBrowser`, localizar o novo arquivo, **re-selecionar** (`selectAbsSlot`) e informar a nova posicao na mensagem.
   - Nunca cria item extra no fim da lista nem muda de Slot.
6. Apos gravar: `refreshStyleBrowser(userIdx, slotIdx)` + restaurar selecao na posicao (ou no novo arquivo), re-carregando o estilo se ele estiver selecionado/ativo? (nao obrigatorio; apenas atualizar a lista).
7. Regras: receber-do-selecionado **sempre substitui**; para trazer sem substituir, usar o fluxo generico do MENU.
8. **Implementado (2026-12-18):** confirmacao = `Substituir a posicao N (arquivo) do Slot S pelo ritmo "X" do banco Y? O conteudo atual vai para backup datado antes da troca.` (Sim/Nao). Copia do banco inteiro do drive para o arquivo-alvo (mesmo nome), backup datado antes, `.meta.json` atualizado. Renomear para o nome novo do KORG **nao foi implementado** (opcional, descartado).

### 8.4 O que e novo no suporte a selecao (pre-requisito)
- `BrowserView` hoje **nao expoe** o item selecionado (`selectedAbsSlot_` e privado; sem getter/setter).
  Adicionar a `BrowserView`:
  - `int selectedAbsSlot() const noexcept;`
  - `void selectAbsSlot(int absSlot);` (ajusta pagina atual e marca visualmente; nao emite `itemSelected`);
  - manter `itemSelected(bankIndex, absoluteSlotIndex)` (usado ao clicar);
  - ao `setItems(...)`, se o absSlot selecionado ficar valido, preservar a selecao; senao `-1`.
- `refreshStyleBrowser(user, slot)` deve, apos `stb->setItems(names)`, reaplicar `selectAbsSlot(prevSelection)` (quando aplicavel).

---

## 9. Regras que NAO podem quebrar

1. **Estrutura intacta**: enviar sempre para `<drive>/<Nome>.SET/STYLE/<arquivo>.STY` (maiusculas em `.SET`/`STYLE`). **Nunca** `.STY` na raiz do drive, nem escrita direta em `User`/outras pastas.
2. **Nunca sobrescrever sem perguntar** — nem no KORG (drive) nem no sistema. Sempre `[ Sobrescrever ] [ Manter os dois ] [ Cancelar ]`.
3. **Manter os dois** -> `BASE (2).STY` (proximo numero livre) e informar o nome final.
4. **Backup datado antes de sobrescrever no sistema**: `imports/styles/_backups/user_<U>/slot_<S>/<arquivo>.bak-YYYYMMDD-HHMMSS` (+ meta).
5. **LIVE bloqueado**: `operationMode() == LiveShow` -> acoes desabilitadas com aviso (`Indisponivel em LIVE — mude para LAB`). O dialogo pode abrir.
6. **Tocando bloqueado**: `korgStylePlayer_->isPlaying()` OR `core_.sharedState().isPlaying` OR `midiFilePlayer_->isPlaying()` -> aviso `Dê STOP antes`. **Durante a copia**, se o play iniciar -> abortar e remover `.part`.
7. **Cabo caiu / erro no meio**: mensagem clara; `.part` removido; destino antigo intacto (replace atomico no fim); nunca arquivo pela metade.
8. **Espaco livre**: verificar `bytesAvailable()` do destino antes de copiar (tamanho + margem); se insuficiente -> erro antes.
9. **Sem SysEx/MIDI**: nenhuma chamada a `MidiOutputManager`/`KorgMidiRouter` nesse fluxo.
10. **Receber copia para dentro do projeto** (nunca le direto do drive); se desligar o cabo, os ritmos ja recebidos ficam.
11. **Nao mexer** em: Style Play, lista de ritmos (exceto refresh), RhythmStrip, motor MIDI, simulacao, importacao `.SET` por pasta/pendrive, Draft/Verified.
12. **Nomes validados, nunca sanitizados em silêncio (R6, 2026-12-18):** nome de SET inválido = erro com motivo, sem criar pasta. Proibidos: `..`, `/`, `\`, `:`, `* ? " < > |`, caracteres de controle, vazio ou só espaços, reservados (`CON PRN AUX NUL COM1..9 LPT1..9`), mais de 64 caracteres, terminar com ponto ou espaço. Único ajuste automático: acrescentar `.SET` se faltar (não troca caracteres). Arquivo `.STY` segue a mesma regra (`isValidBankFileName`).
13. **Case-insensitive** no drive (FAT): comparar `.SET`, `STYLE`, `.STY` sem diferenciar maiusculas/minusculas; nao criar `MeuSet.SET` duplicado se existir `MEUSET.SET`.
14. **Sem commit / sem push** sem autorizacao do usuario.

---

## 10. Arquitetura — Core `src/core/KorgUsbTransfer.{hpp,cpp}` (P-USB.1)

Sem UI, sem MIDI. Tudo testavel com diretorios temporarios (`projectRootPath` / `driveRoot` injetados).

### 10.1 API sugerida
```cpp
namespace prosound::core {

struct UsbTransferDrive {
    QString rootPath;      // "E:/" ou pasta fake nos testes
    QString label;         // "E:" ou "MeuSet.SET"
    qint64  bytesFree{0};
    bool    looksLikeKorg{false}; // tem *.SET (case-insensitive) ou STYLE/
};

struct UsbDriveBank {
    QString setFolderName; // "MeuSet.SET"
    QString styFileName;   // "FAVORITE01.STY"
    QString styFilePath;   // caminho absoluto no drive
    QString bankName;      // "FAVORITE01"
    int     styleCount{0}; // styleSummaries().size()
    bool    readable{false};
};

enum class CopyConflict { Ask, Overwrite, KeepBoth, Cancel }; // Ask = caller pergunta

struct TransferResult {
    bool ok{false};
    bool canceled{false};
    QString error;          // mensagem pt-BR para UI
    QString finalFileName;  // nome final gravado (ex. "FAVORITE01 (2).STY")
    qint64  bytesCopied{0};
};

// --- drive ---
QList<UsbTransferDrive> listUsbDrives();
// candidatos KORG: mesmo criterio; usado pelo dialog (override p/ testes)

// --- envio (sistema -> drive) ---
// sentinelas: driveRoot = raiz do drive (ou pasta fake); destSetName = "MeuSet.SET" (sem path);
// srcBankPath = arquivo .STY origem; destFileName = nome no drive (normalmente <bankName>.STY)
TransferResult sendBankToDrive(const QString& srcBankPath,
                               const QString& driveRoot,
                               const QString& destSetName,
                               const QString& destFileName,
                               CopyConflict conflict,
                               const std::function<bool(qint64 done, qint64 total)>& onProgress,
                               const std::function<bool()>& isCanceled,
                               const std::function<bool()>& shouldAbort);

// --- recebimento (drive -> sistema) ---
// lista bancos de todos os *.SET do drive
QList<UsbDriveBank> scanDriveBanks(const QString& driveRoot);

// Fase 1 (estilo-a-estilo): usa SetStyleImporter::importSelectedStyles com backup/KeepBoth
struct ReceiveOptions {
    int userIndex{0};     // 0..9
    int slotIndex{0};     // 0..15
    QString projectRoot;  // vazio = QDir::currentPath(); testes usam temp
    bool backupBeforeOverwrite{true};
    CopyConflict conflict{Ask};
    std::function<SlotConflictAction(int slotIndex, const QString& existingFile)> onConflict; // APROVADO 2026-12-18 (extensao): usado quando conflict==Ask
    std::function<bool(qint64, qint64)> onProgress;
    std::function<bool()> isCanceled;
    std::function<bool()> shouldAbort;
};
QList<ImportedStyleEntry> receiveBankFromDrive(const UsbDriveBank& bank,
                                               const QList<SetStyleEntry>& selected, // vazio = todos
                                               const ReceiveOptions& opt);
// Fase 1 "substituir posicao": substitui o arquivo-alvo mantendo nome + backups
TransferResult replaceStyleFromDrive(const QString& srcStyPath, int srcInternalIndex, const QString& srcStyleName,
                                     int userIndex, int slotIndex, const QString& targetFileName,
                                     const QString& projectRoot,
                                     std::function<bool(qint64,qint64)> onProgress,
                                     const std::function<bool()>& isCanceled);

// --- regras puras (faceis de testar) ---
bool canTransfer(midi::OperationMode mode, bool korgPlaying, bool corePlaying, bool midiFilePlaying);
bool isValidSetFolderName(const QString& name);   // validacao FAT32/Win (R6: rejeita, nao sanitiza)
bool isValidBankFileName(const QString& name);    // "*.STY"
QString setFolderNameWithSuffix(const QString& raw); // acrescenta ".SET" se faltar; NAO troca caracteres
QString setFolderNameError(const QString& name);     // vazio = valido; senao motivo (rejeita, nao sanitiza)
QString nextFreeName(const QString& dirPath, const QString& baseName, const QString& ext); // "BASE (2).STY"
}
```
- `canTransfer`: `mode == Laboratory && !korgPlaying && !corePlaying && !midiFilePlaying`. (Em LiveShow = false.)
- `sendBankToDrive` implementa E5 (`.part`, thread no dialog, replace atomico, check espaco). Devolve `finalFileName`.
- `scanDriveBanks` usa `SetStyleImporter::scanSetDirectory` por pasta `.SET` (procura `*.SET` na raiz do drive; se nao houver, considera a propria raiz se tiver `STYLE/`), e `KorgStyleBank::styleSummaries().size()` para a contagem (na thread do dialog, pode ser lento).
- `receiveBankFromDrive` (Fase 1) = `importSelectedStyles(...)` com extensao (10.2).
- `replaceStyleFromDrive` (secao 8) grava no arquivo-alvo mantendo o nome (ver 8.3/10.3).

### 10.2 Extensao de `SetStyleImporter` (compativel)
- `enum class SlotConflictAction { Overwrite, Skip, Cancel, KeepBoth };` (adicionar `KeepBoth`).
- `importSelectedStyles(..., const std::function<SlotConflictAction(int slotIndex, const QString& existingFile)>& onConflict, const QString& backupRootPath = QString())`:
  - se `Overwrite`: antes de substituir, se `backupRootPath` nao vazio, copia `destPath` e `destPath.meta.json` para
    `<backupRootPath>/user_<U>/slot_<S>/<arquivo>.bak-YYYYMMDD-HHMMSS` (cria dirs);
  - `KeepBoth`: gera `BASE (2).STY` (proximo livre) em vez de sobrescrever;
  - `Skip`/`Cancel`: comportamento atual.
  - Chamadores atuais (`SetStyleImportDialog`) sem `backupRootPath`/`KeepBoth` continuam identicos.
- Copia atomica: gravar `.part` e renomear (mesmo quando `importSelectedStyles` copia; evita arquivo parcial no slot).

### 10.3 Regras de `replaceStyleFromDrive`
- `targetFileName` = nome atual do arquivo na posicao (ex.: `Ballada 2.STY`). Copia `srcStyPath` para
  `<slotDir>/<targetFileName>.part` -> `MoveFileExW(REPLACE_EXISTING)` para `<slotDir>/<targetFileName>`;
  grava `.meta.json` com `styleName` (do KORG), `bankName` (do KORG), `internalIndex` (novo), `slotIndex`, `bpm`.
- Se `srcStyleName` != base do `targetFileName`: o nome exibido permanece o antigo (posicao preservada);
  a UI informa: `Conteudo substituido (exibicao mantida: Ballada 2)`.
- `replaceStyleFromDrive` faz backup antes (`_backups/user_<U>/slot_<S>/<targetFileName>.bak-...`).

### 10.4 Dependencias/arquivos a tocar
- Novos: `src/core/KorgUsbTransfer.{hpp,cpp}`, `tests/KorgUsbTransferTests.cpp` (registrar no CMakeLists + CTest).
- Alterados: `src/core/SetStyleImporter.{hpp,cpp}` (KeepBoth + backup + atomico), `src/ui/widgets/BrowserView` (selecao),
  `src/ui/lcd/MenuView.{hpp,cpp}` (botao + sinal), `src/ui/MainWindow.{hpp,cpp}` (abrir dialog, refactor browser, wiring §12),
  `src/ui/dialogs/KorgUsbTransferDialog.{hpp,cpp}` (novo), `assets/styles/prosound_dark.qss` (estilos do dialog), `CMakeLists.txt`.

## 11. Dialog `KorgUsbTransferDialog` (P-USB.3)

- `QDialog` modal + `QStackedWidget`: `Home` -> (`SendChoose` -> `WaitDrive` -> `Conflict` -> `Progress` -> `Done`) / (`RecvWait` -> `RecvChoose` -> `Conflict` -> `Progress` -> `Done`).
- **Construtor (APROVADO 2026-12-18; código é a referência):**
  ```cpp
  KorgUsbTransferDialog(const std::function<bool()>& canTransferNow,
                        const std::function<QString()>& blockReason,
                        const QString& projectRoot,
                        const QStringList& driveRootsOverride,
                        const Prefill& prefill,
                        QWidget* parent = nullptr);

  struct Prefill {            // Prefill::Mode { None, Send, Receive, Replace }
      Mode mode{Mode::None};
      int userIndex{-1};      // 0..9 (Receber)
      int slotIndex{-1};      // 0..15 (Receber)
      int absSlot{-1};        // posicao na lista (Receber substituir)
      QString styleFilePath;  // arquivo do slot (Enviar: banco inteiro)
      QString bankName;       // meta.bankName (ex.: FAVORITE01)
      QString styleName;      // meta.styleName
      int internalIndex{-1};
  };
  ```
  `canTransferNow` e `blockReason` são callbacks do `MainWindow` (`openKorgUsbDialog`). Sinais: `browserRefreshRequested(int userIndex, int slotIndex)` (Receber) e `itemReplaced(int userIndex, int slotIndex, int absSlot)` (Receber substituindo: o MainWindow atualiza o browser e reseleciona a mesma posicao). Modo `Replace`: user/slot travados, lista = ritmos (um por linha) do drive, pre-selecao por `bankName + internalIndex`, botao "Substituir".
- **Locks** (implementado): `canTransferNow()` avaliado ao abrir, a cada troca de tela e por QTimer 500ms na Home; quando `false`, mostra motivo (LIVE ou tocando) e desabilita acoes. Durante `Progress`, timer tambem checa `shouldAbort()` (play iniciou/drive sumiu) -> cancela.
- **Copia**: thread de trabalho (QThread) para `sendBankToDrive`/`receiveBankFromDrive`/`replaceStyleFromDrive`; UI so recebe sinais (progress, done, error). Botao Cancelar liga flag; durante o rename final (curto) desabilita Cancelar.
- **Estilos**: `objectName` + QSS no `prosound_dark.qss` (`panelCard`/`panelDialog` pattern dos outros dialogs); botoes grandes estilo menu (`#141d26`/`#4fc3f7`) para o Home; progress bar; textos em pt-BR do catalogo (11.1). Nao fixar "Pa700".
\1
  - **objectNames finais (R5 + P-USB.6 + UI P1/P2, 2026-12-18) — 36 nomes, todos distintos:**
    - Home: `usbHomeSendBtn`, `usbHomeRecvBtn`, `usbHomeStatusLabel`, `usbHomeCloseBtn`
    - Enviar: `usbModeSingle`, `usbModeMulti`, `usbModeAll`, `usbSendUserCombo`, `usbSendSlotCombo`, `usbSendOriginLabel`, `usbSendRhythmList`, `usbSendCountLabel`, `usbSendDestName`, `usbSendInfoLabel`, `usbSendDriveCombo`, `usbSendRefreshBtn`, `usbSendSetCombo`, `usbSendNewSetBtn`, `usbSendSoundNote`, `usbSendErrorLabel`, `usbSendBackBtn`, `usbSendStartBtn`
    - Receber: `usbRecvDriveCombo`, `usbRecvRefreshBtn`, `usbRecvBanksList`, `usbRecvUserCombo`, `usbRecvSlotCombo`, `usbRecvErrorLabel`, `usbRecvBackBtn`, `usbRecvStartBtn`
    - Progresso/Concluido: `usbProgressLabel`, `usbProgressBar`, `usbProgressCancelBtn`, `usbDoneLabel`, `usbDoneCloseBtn`
    - Dialog: `korgUsbDialog`
- **MenuView**: `korgUsbBtn_` (objectName `menuKorgUsbBtn`) entre Pack e Config; sinal `korgUsbRequested()`; MainWindow conecta e abre `KorgUsbTransferDialog` modal.
- **§12 (P-USB.3b)** (implementado, 2026-12-18): botoes `btnSendToKorg`/`btnRecvFromKorg` no Style Browser, visiveis sempre; habilitados so se o usuario escolheu um item (`BrowserView::hasUserSelection()`, auto-selecao interna NAO conta) e `canTransfer` (LAB parado); tooltip: "Selecione um ritmo no browser." / motivo de LIVE / "De STOP...". Enviar abre a dialog pre-preenchida (`Mode::Send`, arquivo do slot, `bankName` do `.meta.json`) e avisa que vai o banco inteiro. Receber abre `Mode::Replace` (posicao, `internalIndex`). Atualiza a seleção por timer de 500 ms e por `selectionChanged`.
- **Cancelar/Close**: clique no X ou Esc durante `Progress` pede confirmacao (`Cancelar transferencia? [Sim][Nao]`); apos cancelar, remove `.part` e fecha/volta a Home.
- **Enviar (R19)**: antes de copiar, `QMessageBox` "Confirmar envio" mostra `Drive`, `Pasta destino`, `Arquivo` e `Conteudo` (lista dos ritmos que vao, ex. `22 ritmo(s): Ballada 1, Pop 2, ...`); botoes `[Enviar][Nao]`; Nao cancela sem copiar. Nunca envia N ritmos sem mostrar e aprovar (4.4).
- **Enviar (P-USB.6, IMPLEMENTADO):** seletor de 3 modos (`usbModeSingle`/`usbModeMulti`/`usbModeAll`), origem User/Slot (`usbSendUserCombo`/`usbSendSlotCombo`), lista de ritmos com checkbox (`usbSendRhythmList`), contador dinamico (`usbSendCountLabel`), nome do banco destino (`usbSendDestName`, default `MEUSET.STY`). Confirmacao final mostra drive/pasta/banco/lista + aviso de sons.

### 11.1 Catalogo de mensagens de erro (pt-BR, resumido)
- `KORG nao encontrado como drive. Ligue o cabo e no teclado: Media > USB > Enable.`
- `Confirmar envio` / `Drive: <drive> / Pasta destino: <SET> / Arquivo: <arquivo> / Conteudo: <N ritmo(s): ...>` (R19).
- `Drive selecionado nao tem pasta .SET e nao aceita novo SET.`
- `Ja existe FAVORITE01.STY no destino.` (seguido das 3 opcoes)
- `Espaco insuficiente no drive (livre: X, necessario: Y).`
- `Falha ao copiar: drive desconectado ou erro de I/O. Arquivo parcial removido.`
- `Arquivo de origem nao encontrado ou ilegivel.`
- `Nome invalido para o KORG (use letras/numeros, sem \\ / : * ? " < > |).`
- `Banco ilegivel: FAVORITE01.STY.`
- `Indisponivel em LIVE - mude para LAB.` (texto do codigo)
- `De STOP antes de transferir (ritmo tocando).`
- `Transferencia cancelada.`
- `OK - N ritmo(s) recebido(s) para User U1 - Slot 7 - SERTANEJO` + "Nao recebidos (k): ..." quando houver falhas (texto do codigo).
- `OK - posicao 5 do Slot 7 substituida: Ballada 2.STY` + "Backup datado criado em imports/styles/_backups antes da troca." (texto do codigo, 2026-12-18).

## 12. Refactors pre-requisito (P-USB.2) — estado medido em 2026-12-18

1. **Browser do Style (`stb`):** consolidado. `setupStyleBrowser()` (`MainWindow.cpp:1826`) é a única função que conecta o browser; chamada 1x (L831). `refreshStyleBrowser(int userIdx, int slotIdx)` é método membro (L1775), com 0 `connect` interno. Handlers por sinal: 1 cada (6 no total). Clique em slot = 1 emit de `itemSelected` = 1 execução do handler.
2. **`BrowserView`:** `selectedAbsSlot()`/`selectAbsSlot(int)` existem. Pendente: uso pelos botões do §12-P-USB.3b.
3. **Gate P-USB.2:** CTest Release e Debug 24/24 na epoca (2026-12-18); hoje 26/26 com `KorgUsbUiTests`. **Smoke manual do browser ainda pendente** (selecionar, trocar U/slot, importar, deletar, renomear).
4. **Nota:** o browser exibe o nome como `<arquivo baseName> [Verified]` (texto fixo, não lê `trustStatus`). Manter.

## 13. Testes (P-USB.1/P-USB.2/P-USB.3)

### 13.1 Automatizados (`tests/KorgUsbTransferTests.cpp` + CTest)
Usar `%TEMP%/...` (QDir::temp) para drive simulado e projectRoot; nunca escrever em `imports/` do repo.
- **Drives/validacao**: `setFolderNameWithSuffix`, `setFolderNameError`, `isValidSetFolderName` (rejeita `..`, `/`, `\`, `:`, reservados, vazio; nada sanitizado); `isValidBankFileName` (`*.STY`).
- **Enviar (drive fake)**: `FAVORITE01.STY` (copiar de `sf2/OriginalJan2025.SET/STYLE/FAVORITE01.STY` se existir; senao sintetico) ->
  - cria `KorgDrive/MeuSet.SET/STYLE/FAVORITE01.STY`; sem `.STY` na raiz; sem `.part`; conteudo identico (hash/tamanho).
  - conflito `KeepBoth` -> `FAVORITE01 (2).STY`; `Overwrite` substitui; `Cancel` nao altera; `nextFreeName` com `(3)`.
  - destino `Novo SET`: `NovoSet.SET/STYLE/` criado.
  - caminho com `..`/barra no SET rejeitado.
  - espaco insuficiente (simular via driveRoot de teste? se dificil: testar helper de checagem) -> erro sem criar arquivo.
  - cancelamento no meio (`isCanceled` true apos N blocos) -> `.part` removido, destino antigo intacto.
  - falha no meio (remover origem no meio / destino read-only) -> erro claro, `.part` removido, destino antigo intacto.
- **Receber (drive fake)**: `scanDriveBanks` acha `MeuSet.SET/STYLE/FAVORITE01.STY` com `styleCount==22` (se fixture); banco ilegivel marcado.
  - `receiveBankFromDrive` (slot 0/0, projectRoot temp) cria `user_1/slot_1/Ballada 1.STY`... + `.meta.json` (styleName/bankName/internalIndex/slotIndex/bpm) e `categories` intocado; converte selecionados apenas.
  - conflito: pre-existente `Ballada 2.STY` -> Overwrite cria backup `_backups/user_1/slot_1/Ballada 2.STY.bak-<data>` (+meta) e substitui; KeepBoth -> `Ballada 2 (2).STY`; Cancel/Skip nada.
  - `replaceStyleFromDrive`: copia novo banco sobre `Ballada 2.STY` (mesmo nome) + backup + meta atualizado; ordem/posicao preservada.
  - erro no meio (origem removida/read-only) -> `.part` removido; anteriores concluidos ficam; retorno lista falhas.
- **Locks puros**: `canTransfer(LiveShow, false,false,false)==false`; `canTransfer(Lab,true,false,false)==false`; `canTransfer(Lab,false,true,false)==false`; `canTransfer(Lab,false,false,true)==false`; `canTransfer(Lab,false,false,false)==true`.
- **Sem MIDI**: teste garantindo que `KorgUsbTransfer.cpp` nao inclui/usar `MidiOutputManager`/`KorgMidiRouter` (checagem estatica/por grep no fonte ou por arquitetura — nao chamar).
- **Regressao**: CTest total 100%, incluindo `KorgStyleModelTests` (8 trilhas / tempoBpm==0), `P2_3E2ETests` (4j etc.), `RhythmStripElementTests`, `KorgMidiStylePlayerTests`, `KorgStartGateTests`, `P2_3IntegrationTests`.

### 13.2 E2E leve (P-USB.3) — sem hardware
- Abrir o dialog pelo MENU (botao com objectName) num teste que instancia `MainWindow` (como `P2_3E2ETests`), com `driveRootsOverride` apontando para pasta fake; simular:
  - Home: em LAB parado -> `usbBtnSend`/`usbBtnRecv` habilitados; em LIVE -> desabilitados + texto de aviso (via `operationMode`).
  - Enviar: escolher banco fake (ex. uma copia de `FAVORITE01.STY` ou um `.STY` sintetico), drive fake, SET `MeuSet`, confirmar conflito -> arquivo no fake drive; dialog Done.
  - Receber: `scanDriveBanks` mostra `(N ritmos)`; importar para user/slot -> arquivo aparece em temp projectRoot; `refreshStyleBrowser` executado.
  - Tocando (`korgStylePlayer_` playing): botoes do dialog desabilitados com aviso.
- §12 (P-USB.3b): selecionar item (via `selectAbsSlot(0)` ou clique) -> botoes habilitados; Enviar pre-preenche `FAVORITE01.STY`; Receber substituir pre-seleciona `bankName+internalIndex`, confirma, backup, mesma posicao. **Provado por `tests/KorgUsbUiTests.cpp` (116 checagens, §20).**

### 13.3 Manual no hardware (P-USB.4)
- Cabo USB -> Pa700 `Media > USB > Enable` -> drive aparece no dialog (com dropdown se multiplos).
- Enviar `FAVORITE01.STY` -> `Media > USB > Disable` -> `Media > Load > MeuSet.SET > STYLE > FAVORITE01.STY` -> ritmos tocam.
- Editar ritmo no Pa -> `Media > Save` -> `Enable` -> Receber -> aparece no Slot escolhido -> toca no sistema.
- Editar Ballada 2 no Pa, salvar -> Receber (substituir) a partir do selecionado -> posicao 5 continua com conteudo novo; backup criado.
- Tentar em LIVE -> bloqueia. Tentar tocando -> bloqueia pedindo STOP. Desligar cabo no meio -> erro claro, sem arquivo quebrado.

## 14. Fases e gates

| Fase | Entrega | Gate |
|---|---|---|
| **P-USB.0** | Mock/spec corrigido (`docs/MOCK_KORG_USB_TRANSFER.md`) + esta revisao do plano | **DONE** (usuario aprovou e pediu para seguir). |
| **P-USB.1** | Core `KorgUsbTransfer` + extensão `SetStyleImporter` + `tests/KorgUsbTransferTests.cpp` | **CONCLUÍDO (2026-12-18).** Matriz §18: 36/36 PASS. CTest Debug 26/26 e Release 26/26; `KorgUsbTransferTests` ALL PASSED nos dois. | CTest 100% Debug+Release e matriz §18 36/36 PASS — atendido |
| **P-USB.2** | Consolidar browser; `refreshStyleBrowser` membro; seleção no `BrowserView` | **Código feito** (medido em §12). **Gate manual pendente.** | Smoke manual do browser sem mudança visual |
| **P-USB.3** | `KorgUsbTransferDialog` + botao no `MenuView` + wiring `MainWindow` + objectNames + QSS | **CONCLUIDO (2026-12-18)**: `KorgUsbUiTests` 168/168; confirmacao de Enviar (R19); drive so removivel (R18). CTest Release 26/26 e Debug 26/26 (R12 fechado). | Gate CTest 100% — atendido |
| **P-USB.3b** | Botoes `btnSendToKorg`/`btnRecvFromKorg` ligados ao dialog, a selecao e ao estado LIVE/tocando | **CONCLUIDO (2026-12-18)**: habilitacao (sem selecao, LIVE, tocando, STOP), Enviar pre-preenchido, Receber substituindo (pre-selecao, confirmacao, backup, mesma posicao, selecao mantida, sem item extra, Slot travado). CTest Release 26/26 e Debug 26/26. | Gate CTest 100% — atendido |
| **P-USB.4** | Validacao manual no KORG Pa700 | **ABERTA - NAO TESTADO no hardware.** Roteiro em §23. | Checklist §13.3 no Pa700 |
| **P-USB.6** | Enviar: montar banco novo `.STY` so com os ritmos marcados (3 modos) | **CONCLUIDO (2026-12-18)**: `KorgStyleBankBuilder` + UI dos 3 modos; `KorgStyleBankBuilderTests` PASS; `KorgUsbUiTests` 168/168; CTest Debug/Release 26/26. | mock + testes aprovados — atendido |
| **P-USB.5** (Fase 2) | ~~1 arquivo-banco `.STY` por slot + browser expandindo 22 ritmos~~ | **CANCELADO (2026-12-18)**: conceito errado para o uso real. Slot = colecao do usuario; importacao e ritmo a ritmo. Nao e fase futura. | — |

## 15. Criterios de aceite finais
- [x] Enviar pelo cabo cria `Nome.SET/STYLE/*.STY` no drive, nunca `.STY` na raiz; estrutura `*.SET/STYLE` em maiuscula.
- [x] Enviar a partir do item selecionado envia `<meta.bankName>.STY` e avisa a **lista de ritmos** na confirmacao (R19) antes de copiar (granularidade do payload a definir em 4.4).
- [x] Receber importa para User/Slot escolhido, atualiza browser; `categories.json` preservado.
- [x] Conflito sempre pergunta (Overwrite/Manter os dois/Cancelar); `(2)` gera nome livre; backup datado no sistema antes de sobrescrever.
- [x] Receber (substituir posicao) mantem a posicao; backup datado; selecao restaurada.
- [x] LIVE bloqueia; tocando bloqueia pedindo STOP (provado por teste); aborto em runtime durante a copia so via predicado `transferMustAbort` (nao reproduzivel deterministicamente no Windows).
- [x] Erro/cabo caiu no meio: `.part` removido, destino antigo intacto, mensagem clara (cancelar, drive sumido antes e entre blocos, origem ausente — provados por teste).
- [x] Sem MIDI/SysEx no fluxo; nada mexe em motor/RhythmStrip/Draft-Verified.
- [x] CTest 100% em todas as fases (Debug e Release): Release 26/26; Debug 26/26; stress E2E sem crash (R12).
- [x] Sem commit/push sem autorizacao.
- [x] Enviar monta banco novo so com os ritmos marcados (nunca banco inteiro escondido); reabrir mostra so os escolhidos, na ordem (4.7).

## 16. Fora do escopo / futuro
- Editor/save de `.STY` no sistema (para “criei/editei no sistema e envio” — D1).
- “Enviar so 1 ritmo” (writer de banco `.STY` para montar banco com 1 ritmo).
- Sincronizacao automatica / watcher continuo / transferencia com app fechado.
- SysEx/MIDI no fluxo USB.
- Renomear/Excluir bancos no drive; multiplos bancos em paralelo; fila de transferencias.
- Integracao com SongBook/PADs (fora deste escopo).

## 17. Ordem para o agente
Comecar pela **P-USB.1** (somente apos o usuario confirmar que este plano revisado esta ok).
Parar em cada gate; sem commit/push sem autorizacao; rodar CTest em Debug e Release a cada fase.

## 18. Matriz de verificação P-USB.1 (§10.1) — 36/36 PASS (2026-12-18)

Legenda: PASS = asserção existe e passa. Linhas são do arquivo após as edições desta rodada.
Execução: `KorgUsbTransferTests` Release e Debug → ALL PASSED, exit 0. Asserts ativos: flags `-DNDEBUG ... -UNDEBUG` (o `-UNDEBUG` posterior desfaz o NDEBUG). Intencional, não remover (R8).

| # | Item §10.1 | Evidência (tests/KorgUsbTransferTests.cpp ou código) | Resultado |
|---|---|---|---|
| 1 | setFolderNameWithSuffix acrescenta `.SET` (mantém caixa) | :116-117 | PASS |
| 2 | isValidSetFolderName rejeita `..` | :102 | PASS |
| 3 | isValidSetFolderName rejeita `/` | :104 | PASS |
| 4 | isValidSetFolderName rejeita `\` | :105 | PASS |
| 5 | isValidSetFolderName rejeita `:` (e erro com motivo) | :106, :118 | PASS |
| 6 | isValidSetFolderName rejeita reservados (`CON`) | :103, :120 | PASS |
| 7 | isValidSetFolderName rejeita vazio (e `.SET` puro) | :107-109 | PASS |
| 8 | isValidBankFileName aceita `*.STY`, rejeita o resto | :110-114 | PASS |
| 9 | nextFreeName gera `(2)` e `(3)` | :124-134 | PASS |
| 10 | Enviar cria `MeuSet.SET/STYLE/FAVORITE01.STY`, conteúdo idêntico | :157-161 | PASS |
| 11 | Enviar não cria `.STY` na raiz | :165 | PASS |
| 12 | Enviar não deixa `.part` | :164 | PASS |
| 13 | Enviar KeepBoth → `FAVORITE01 (2).STY`, original intacto | :190-192 | PASS |
| 14 | Enviar Overwrite substitui atomicamente | :197-198 | PASS |
| 15 | Enviar Cancel não altera o destino (conteúdo, sem `.part`, sem `(2)`) | :179-182 | PASS |
| 16 | Enviar para SET novo cria `Nome.SET/STYLE/` | :256 | PASS |
| 17 | SET com `..`, `\`, `:` ou vazio: rejeitado com erro, nada criado | :239-250 | PASS |
| 18 | Espaço insuficiente → erro, sem arquivo nem `.part` nem pasta | :417-435 (bloco 6) | PASS |
| 19 | Cancelamento no meio → `.part` removido, sem arquivo novo | :210-212 | PASS |
| 20 | Origem inexistente sobre destino existente → erro, destino antigo intacto, sem `.part` | :219-227 | PASS |
| 21 | scanDriveBanks acha `FAVORITE01` com 22 ritmos | :307, :319 | PASS |
| 22 | Banco ilegível marcado `readable=false` | :309 | PASS |
| 23 | Receber cria `user_1/slot_1/*.STY` + `.meta.json` | :331-341 | PASS |
| 24 | Receber converte só os selecionados | :331 | PASS |
| 25 | Receber não altera `categories.json` | :479 | PASS |
| 26 | Receber Overwrite faz backup datado e substitui | :348-353 | PASS |
| 27 | Receber KeepBoth cria `(2)` | :358-359 | PASS |
| 28 | Receber Cancel não altera nada | :366-367 | PASS |
| 29 | Receber Skip não altera o existente, não cria cópia, não lista falha | :493-497 | PASS |
| 30 | replaceStyleFromDrive: mesmo nome, backup, meta, posição | :382-393 | PASS |
| 31 | Erro no meio do lote do Receber: concluídos ficam, falhado listado, lote continua | :509-514 | PASS |
| 32 | canTransfer: LiveShow, korgPlaying, corePlaying, midiFilePlaying bloqueiam; Lab parado libera | :93-97 | PASS |
| 33 | Sem MIDI/SysEx no core (grep: só `midi::OperationMode`) | grep em KorgUsbTransfer.cpp; fora do teste | PASS |
| 34 | CTest Debug 100% | `ctest --test-dir build/debug`: 26/26 | PASS |
| 35 | CTest Release 100% | `ctest --test-dir build/release`: 26/26; stress E2E 15/15 apos R12 | PASS |
| 36 | KorgUsbTransferTests Debug e Release | ALL PASSED nos dois, exit 0 | PASS |

**Resumo:** 36 PASS, 0 PARCIAL, 0 NOT COVERED, 0 FAIL.
Histórico: antes desta rodada, 26 PASS, 4 PARCIAL (15, 17, 20, 31), 6 NOT COVERED (4, 5, 7, 18, 25, 29).

## 19. Registro de decisões (2026-12-18)

| ID | Tema | Decisão | Estado |
|---|---|---|---|
| R1 | Duplicados do browser | 1 `setupStyleBrowser`, 1 handler de `itemSelected` no `stb`, 1 emit por clique. Código = plano. | Resolvido |
| R2 | Dialog | `Prefill` + `canTransferNow` + `blockReason`. | Aprovado |
| R3 | `ReceiveOptions.onConflict` | Extensão aprovada. | Aprovado |
| R4 | Botões do Style Play | `btnSendToKorg` / `btnRecvFromKorg`. Não ligados ao dialog. | Aprovado; P-USB.3b parcial |
| R5 | objectNames do dialog | 36 nomes distintos (§11). 14 nomes duplicados removidos. | **Resolvido** |
| R6 | Nome de SET inválido | `..`, `/`, `\`, `:`, `*?"<>|`, vazio, reservados → **erro**, não sanitiza. Único ajuste: acrescentar `.SET`. `sanitizeSetFolderName` removida. Dialog e core usam `setFolderNameError`. | **Resolvido** |
| R7 | P-USB.1 | Concluído: matriz §18 36/36 PASS; CTest Debug e Release 26/26 (apos builder). | **Concluído** |
| R8 | Asserts em Release | `-UNDEBUG` intencional. Não remover. | Registrado |
| R9 | Extensões de API (aprovadas com R5/R6) | `setFolderNameWithSuffix`, `setFolderNameError` (novas); `sanitizeSetFolderName` (removida); `sendBankToDrive(..., freeBytes)` = último parâmetro, seam de teste para espaço livre (vazio = `QStorageInfo`); `ReceiveOptions.failedNames` e `importSelectedStyles(..., failedNames)` = saída com styleName dos itens que falharam (origem ausente ou cópia com erro). | Registrado |
| R10 | Checagem de espaço | Movida para antes de criar qualquer pasta (depois do `root.exists()`). Passou a considerar `0` bytes livres (antes `> 0`, o que deixava passar drive cheio). | Registrado |
| R11 | Fim de linha | Repo com `core.autocrlf=true`; arquivos de trabalho em CRLF não geram diff de EOL. | Registrado |

| R12 | Race do log de simulacao | **RESOLVIDO**: mutex `simulationLogMutex_` em `simulationLog()` / `clearSimulationLog()` / `appendSimulationLog()`. Stress `P2_3E2ETests` 25/25 sem crash (antes 3/25). Aprovado pelo usuario. | **Resolvido** |
| R13 | Seams de teste | `MainWindow::setKorgUsbDriveRootsOverride(QStringList)` (publico, so para teste: sem override usa drives reais); `sendBankToDrive(..., freeBytes)` (ultimo parametro). | Registrado |
| R14 | objectNames novos | `usbSendInfoLabel` (label de instrucao da Enviar). QSS revisado: teste garante que todo `Tipo#nome` do QSS aponta para objectName existente. | Registrado |
| R15 | Textos | Catalogo §11.1 alinhado ao codigo (`Indisponivel em LIVE - mude para LAB.`, mensagens de OK e de substituicao). | Registrado |
| R16 | Granularidade da substituicao | Modo Receber substituindo lista RITMOS (um por linha, 22 para FAVORITE01), nao bancos; a pre-selecao e por `bankName + internalIndex`. | Registrado |
| R17 | Asserts em teste | `-UNDEBUG` aplicado aos alvos de teste em `CMakeLists.txt` (bloco `PROSOUND_TEST_TARGETS`), inclusive `KorgUsbUiTests`. Nao remover. | Registrado |
| R20 | Enviar = montar banco novo (3 modos) | So o selecionado / Escolher varios / Todos do Slot; monta `.STY` novo so com os marcados; ordem do Slot; nunca banco inteiro escondido. **Resolvido/implementado.** | **Resolvido** |
| R18 | Deteccao de drive | So `DRIVE_REMOVABLE` entra na lista. Disco fixo (C:, D:...) nunca, mesmo com pasta `.SET` na raiz (D: virava `[KORG]`). `bytesTotal` no struct e exibido. `[KORG]` so com marcador real. Sem drive removivel: "KORG nao encontrado". | **Resolvido** |
| R19 | Confirmacao de Enviar | Antes de copiar: QMessageBox com Drive, Pasta destino, Arquivo e a lista de ritmos que vao; [Enviar][Cancelar]. Nunca envia N ritmos sem mostrar e aprovar (conceito 4.4). | **Resolvido** |
| R24 | UI Enviar P1/P2 | Origem travada no modo 1; Enviar so com drive+SET; erro junto do drive; placeholders; acentos; rotulos; nota de sons; modal 470px. | Implementado |
| R25 | UI Enviar P3 | Lista/dica de altura fixa; nome do banco pelo Slot + validacao inline; ajuda sem SET no combo; resumo no modo 1; modal 540px. | **Implementado** |
| R26 | Correcao visual pos-print | Disabled cinza (regra id:disabled), resizeToContent sem stretch, check ✓ via PNG, prints em usb_ui_proof/ + asserts por pixel. Regra: tela so muda apos aprovacao visual. | **Implementado** |

## 20. Evidencia de verificacao (2026-12-18)

| Suite | Checagens | Resultado | Como rodar |
|---|---|---|---|
| `KorgUsbTransferTests` (core, drive simulado) | 11 blocos `[ok]` + "ALL PASSED" | PASS Debug e Release | `build/release/KorgUsbTransferTests.exe` |
| `KorgUsbUiTests` (dialog + MainWindow real, drive simulado) | **168** `[PASS]`, 0 FAIL | PASS Release (exit 0) | `build/release/KorgUsbUiTests.exe` |
| `KorgStyleBankBuilderTests` (core, monta banco novo) | 4 blocos `[ok]` + ALL PASSED | PASS Debug e Release | `build/release/KorgStyleBankBuilderTests.exe` |
| Matriz §18 (core) | 36/36 PASS | PASS | ver §18 |
| CTest Debug | 26/26 | PASS | `ctest --test-dir build/debug` |
| CTest Release | **26/26 em 2+ execucoes completas** (apos R12 + builder); stress E2E 15/15 sem crash | PASS | `ctest --test-dir build/release` |

Criterios provados por teste (KorgUsbUiTests, nomes dos grupos):
- LIVE e tocando: bloqueiam Enviar/Receber na home e mostram motivo; tocando pede STOP (`testHomeLockLive`, `testHomeLockPlaying`, `testLiveBlocksReceiveAndReplace`, `testStyleBrowserButtons`).
- Enviar: banco/arquivo com nome `FAVORITE01.STY`, conteudo identico, nada na raiz, sem `.part`, pagina Pronto com `Media > Load`, pagina de progresso visivel durante a copia; **confirmacao (R19) antes de copiar mostrando Drive/Pasta/Arquivo/ritmos** (`testSendConfirmationShowsDetailsAndCancel`); **disco fixo nunca aparece** (`testDriveDetectionExcludesFixedDrives`, R18) visivel durante a copia (`testSendFromSelectionFullBank`).
- Conflito: Cancelar (nao altera, sem copia, sem `.part`), Manter os dois (`FAVORITE01 (2).STY`) (`testSendConflictKeepBothAndCancel`).
- Novo SET: `NovoSet.SET` valido; `../x`, `Meu\x`, `Meu:x`, vazio rejeitados com erro claro e nada criado (`testSendNewSetAndRejectInvalidNames`).
- Receber: 22 ritmos em `user_1/slot_1`, refresh do browser, sem `.part` (`testReceiveAllBanksFromDrive`); Sobrescrever com backup datado (`testReceiveConflictOverwriteMakesBackup`); drive sumido antes: erro claro, nada criado (`testReceiveAbortsWhenDriveMissing`).
- Receber substituindo: User/Slot travados, ritmo pre-selecionado por bankName+internalIndex, Nao nao altera, Sim troca o conteudo, backup datado, meta.internalIndex, sem item extra, mesma posicao, `itemReplaced`; drive sumido: posicao anterior intacta (`testReplaceSlotItemKeepsPositionAndBackup`, `testReplaceAbortsWhenDriveMissing`).
- Cancelar no meio da copia: volta para Enviar, nenhum arquivo final, nenhum `.part` (`testCancelMidCopy`).
- Menu: item KORG USB existe, abre a dialog na home (`testMenuItemOpensDialog`).
- Botoes do Style Play: desabilitados sem selecao, em LIVE e tocando (com tooltip); habilitados com selecao em LAB parado; `Enviar` abre pre-preenchido; `Receber` substitui a posicao 0 pelo ritmo de indice 5 (`testStyleBrowserButtons`).
- QSS: todo seletor `Tipo#nome` aponta para objectName existente (`testQssSelectorsMatchObjectNames`).
- Core: `transferMustAbort` (LIVE/tocando/drive), drive perdido entre blocos da copia: aborta, sem `.part`, sem arquivo final, e **`listUsbDrives` exclui discos fixos** (R18; na maquina atual havia fixo com `.SET` na raiz, excluido) (`KorgUsbTransferTests` blocos 8-10). blocos 8 e 9).

Prova de sensibilidade: com dois bugs da revisao reintroduzidos (auto-selecao contada como escolha; QSS com nome antigo), `KorgUsbUiTests` falhou em 3 checagens; restaurado, voltou a 116/0.

## 21. Revisao final: bugs achados e corrigidos

| # | Bug | Como foi achado | Correcao | Prova |
|---|---|---|---|---|
| 1 | QSS ainda selecionava objectNames antigos (`usbBigBtn`, `usbPrimaryBtn`, `usbErrorLabel`, `usbStatusLabel`) apos o R5: estilos perdidos | leitura do dialog | seletores trocados pelos nomes finais | `testQssSelectorsMatchObjectNames`; mutacao reintroduzindo `usbBigBtn` falha |
| 2 | `BrowserView::setItems` auto-selecionava o item 0 e isso habilitava Enviar/Receber sem escolha do usuario | leitura de `setItems` | flag `userSelected_` / `hasUserSelection()`; auto-selecao visual nao conta | `testStyleBrowserButtons` ("auto-selecao interna nao conta"); mutacao falha |
| 3 | Receber com drive removido dava erro generico ("falha ao copiar") | teste de drive sumido | checagem de existencia da pasta antes de iniciar (3 ops) com mensagem "KORG nao encontrado" | `testReceiveAbortsWhenDriveMissing`, `testReplaceAbortsWhenDriveMissing` |
| 4 | Drive removido entre blocos da copia nao era detectado no worker | leitura do worker | `shouldAbort` do worker verifica a pasta do drive a cada bloco | core bloco 9 (predicado) |
| 5 | Motivo de interrupcao nao aparecia quando o aborto vinha do worker | leitura do done | `recordInterruptReason()` antes de montar a mensagem | revisao de codigo; ver §22.4 |
| 6 | Receber nao mostrava quais ritmos falharam | leitura de `onWorkerDoneReceive` | `failedNames` do core exibido no done e no erro | core `testes 7c`; UI so por revisao (ver §22.5) |
| 7 | Dialog so mostrava bancos, sem como substituir uma posicao | requisito P-USB.3b | modo `Replace` + `itemReplaced` + MainWindow `openKorgUsbFromSelection` | `testReplaceSlotItemKeepsPositionAndBackup`, `testStyleBrowserButtons` |
| 8 | (de teste, nao do produto) backup contava o `.meta.json` junto e o teste de drive-sumido exigia uma confirmacao que nunca aparece | falha do proprio teste | contagem ignora `.meta.json`; removida a confirmacao ausente | suite verde por motivo correto |
| 9 | (de processo) um teste escreveu o arquivo no repo `arranjador-pro` por caminho relativo; um teste com `removeRecursively` no cwd poderia apagar o build | revisao antes de rodar | arquivo removido (era meu, nao rastreado); teste so remove `imports/` | `git status` do arranjador-pro limpo |
| 10 | Disco fixo do PC virava `[KORG]` no dialog: D: (327 GB) com `KPM_PackPa700Br.SET` na raiz era listado como KORG | print do usuario | `listUsbDrives` so aceita `DRIVE_REMOVABLE`; `[KORG]` so com marcador real; sem removivel -> "KORG nao encontrado"; label mostra `total:` | `testDriveDetectionExcludesFixedDrives` + core bloco 10 |
| 11 | (da implementacao do R19) a confirmacao de Enviar rodava depois de `showPage(kProgress)`: ao cancelar, a UI ficava presa em Progresso | teste que acusou "permanece em Enviar" | confirmacao movida para antes do `busy_`/`showPage(kProgress)` | `testSendConfirmationShowsDetailsAndCancel` |
| 12 | Importador copiava o banco inteiro para o Slot (a causa de "enviar Acustico 2 mandava 22") | investigacao do codigo (`SetStyleImporter`) | Enviar passa a montar banco novo so com os marcados (builder 4.6) | `testSendMode1Single` (banco novo tem 1 ritmo) |
| 13 | Bancos reais tem TOC v0 e v1 (FAVORITE01 v0; USER01/FAVORITE03 v1); rejeitar v1 bloquearia uso real | dissecando os fixtures | builder le qualquer versao e emite v0 | `testSendMode2Multi` (mescla v0+v1) |
| 14 | Combo de SET aparecia vazio (currentIndex -1) apos repopular: `addItem` apos `clear()` nao autosselecionou; "Enviar" ficava desabilitado e os testes falharam em cascata | teste com diagnostico | apos repopular, selecionar explicitamente o item anterior ou o 0 | `testSendMode1Single` (Enviar habilitado; banco no drive) | Drive removivel ausente nao vira [KORG] (R18).
| 15 | Radio buttons e campo de texto com paleta padrao (texto escuro em fundo escuro / campo branco): "Escolher varios"/"Todos do Slot" ilegiveis; rotulo do Slot ainda "1 - Slot 1" | print do usuario | QSS do dialog cobre QRadioButton/QLineEdit/QListWidget::indicator; Slot "Slot 1 — nome" | `KorgUsbUiTests` 168/168; inspecao visual |

Nao achado / confirmado sem bug: caminho com `..`, nome reservado Windows, arquivo ilegivel (`BAD.STY`), espaco insuficiente (bloqueia antes de criar pasta), seleção perdida no refresh (preservada no replace), handler duplicado (1 handler por sinal, medido), botao habilitado indevidamente (testes LIVE/tocando/sem selecao), `.part` (verificado em sucesso, erro, cancelamento e drive sumido).

## 22. Bloqueios e pendencias (NAO PRONTO)

1. **R12 RESOLVIDO**: mutex no log de simulacao aplicado (`simulationLogMutex_`) e aprovado. Stress E2E 25/25 sem crash; CTest Release 26/26 e Debug 26/26. Gate CTest 100% fechado.
2. **P-USB.4 (hardware Pa700)** nao foi testado; so o roteiro de §23.
3. **P-USB.5 cancelado** (conceito errado: Slot = banco). Nao e pendencia. Importacao e ritmo-a-ritmo; Slot = colecao do usuario.
4. **Nao provado em runtime:** (a) remocao fisica do drive durante a escrita (no Windows o arquivo aberto impede a remocao; o drive-sumido entre blocos esta provado no core por predicado); (b) LIVE ou play iniciado no meio da copia (o predicado `transferMustAbort` esta provado; o disparo do watchdog de 500 ms nao tem teste deterministico).
5. **Receber com falha em item no meio do lote:** provado no core (`failedNames`); no dialog nao ha injecao de falha, so revisao de codigo.
6. **Ambiente:** os testes de UI usam a tela real do Windows (plataforma `offscreen` indisponivel neste MinGW) e a pasta `imports/` do build dir.
7. **P-USB.6 CONCLUIDO** (montar banco novo no Enviar, 3 modos). Resta a verificacao no hardware (dentro de P-USB.4).

## 23. Roteiro manual no Pa700 (P-USB.4) — fluxo atual

1. Cabo USB. No Pa700: `Media > USB > Enable`. No Sonus: `Menu KORG USB` -> Enviar. O drive deve aparecer removivel (total/livre). Com so disco fixo do PC: "Nenhum KORG encontrado".
2. Modo "Só o selecionado" (padrao): escolher `Acustico 2` no Slot; "Enviar agora" azul. Conferir a confirmacao: Drive / Pasta destino / Banco novo (ex.: `SERTANEJO.STY`) / Ritmos (1): Acustico 2 / aviso de sons. Confirmar.
3. No drive: `<SET>/STYLE/<banco>.STY` existe, nada de `.STY` na raiz, nenhum `.part`. Reabrir o banco no Sonus: 1 ritmo (Acustico 2).
4. No Pa700: `Media > USB > Disable` -> `Media > Load` -> SET -> STYLE -> `<banco>.STY`. Tocar: o ritmo aparece e toca (com STS/knob sets). So veio o ritmo marcado.
5. Modo "Escolher vários": marcar 3 ritmos de bancos diferentes no Slot; Enviar; reabrir: exatamente 3, na ordem do Slot.
6. Modo "Todos do Slot": contador/arquivo batem com a lista do Slot.
7. Editar um ritmo no Pa, `Media > Save`, `Enable`; no Sonus: Receber, escolher User/Slot; conferir no browser.
8. Browser: selecionar ritmo -> `Receber do KORG` -> `Substituir`; conferir mesma posicao + backup em `imports/styles/_backups`.
9. LIVE e tocando: botoes do browser e "Enviar agora" desabilitados (cinza) com aviso.
10. Desligar o cabo no meio de copia de banco grande: erro claro, sem `.part` e sem arquivo quebrado.
11. Pontos que so o Pa700 prova: aceitacao do `.STY` montado com TOC v0 (a origem v1 perde pt1/pt5/pt6; `bank` = o do primeiro banco em mistura) e som (sons precisam ja estar no SET destino).

## 24. Proximo passo (2026-12-18)

1. **Aprovacao visual do usuario** dos prints em `build/release/usb_ui_proof/` (`sem_drive.png`, `com_drive.png`, `com_drive_marcados.png`). Sem aprovacao, nao mexer em tela.
2. **P-USB.4 — teste no hardware Pa700** (roteiro §23). Unicos pontos abertos de codigo: aceitacao do `.STY` montado (TOC v0 / campos v1 descartados) e som no SET destino.
3. **Design system (opcional, depois)**: mover regras base `QRadioButton/QLineEdit/QCheckBox/QListWidget::indicator` para `prosound_dark.qss` com tokens; dialogs sem cores hardcoded; teste de cobertura de classes no QSS.
4. **P-USB.5 cancelado** — nao e pendencia.
