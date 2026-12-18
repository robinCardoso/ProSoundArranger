# Plano — KORG USB: Enviar / Receber Ritmo via Cabo (revisado 2026-12-18)

> Pasta: `C:\Users\Robson\source\Prosound-wk`.
> **Contexto:** o usuario quer enviar um banco `.STY` do sistema para o KORG (Pa700/Pa4X) pelo cabo USB (sem pendrive) e o inverso: editar no KORG, salvar, e trazer para o sistema pelo cabo.
> **Fato tecnico:** em `Media > USB > Enable` o KORG vira **drive USB de massa** no PC. E **copia de arquivo** (sem MIDI/SysEx). O `Media > Load` no teclado continua manual.
> **Regra de ouro:** nao quebrar o que existe. Motor MIDI (`KorgMidiStylePlayer`/`KorgMidiRouter`), RhythmStrip, Style Play, simulacao, Draft/Verified (so SysEx) e importacao `.SET` atual ficam intactos.
> **Implementacao:** nenhuma antes de aprovacao do mock (P-USB.0). Parar em cada gate.

---

## 0. Resumo das correcoes/ampliacoes desta revisao (vs. versao anterior)

1. **Glossario preciso do modelo real** (U1..U10 x Slot 1..16, `categories.json`, item = arquivo `.STY` dentro de `slot_N`, "posicao N" = indice em `QDir::Name`).
2. **Refactor obrigatorio antes do dialog**: `MainWindow.cpp` tem **7 (sete) blocos duplicados** de setup do Style Browser (`auto* stb = lcdPanel_->styleBrowser()` / `refreshStyleBrowser = [this, stb]` / conexoes `itemSelected` etc., primeira copia ~L826; as 7 conectam o mesmo `stb`). Consolidar em **1 unico** para evitar 7x handlers e permitir refresh por metodo membro.
3. **`BrowserView` nao expoe a selecao atual**: adicionar `selectedAbsSlot()` + `selectAbsSlot(int)` (navega para a pagina e marca o item) + sinal `selectionChanged` (ou usar `itemSelected`), necessarios para os botoes contextuais do Style Play (secao 12) e para "refresh mantendo a selecao".
4. **"Enviar a partir do item selecionado"**: o arquivo do slot e uma copia do **banco `.STY` inteiro** com `.meta.json` (`styleName`, `bankName`, `internalIndex`, `slotIndex`, `bpm`). O nome no drive deve ser **`<meta.bankName>.STY`** (ex.: `FAVORITE01.STY`), nao `<styleName>.STY` (ex.: `Ballada 2.STY`).
5. **"Receber substituindo posicao"**: o browser exibe o **nome do arquivo** (`baseName + " [Verified]"`). Para manter a posicao, substituir o **conteudo** do arquivo-alvo mantendo o mesmo nome (atualizando `.meta.json`); se o nome mudar, a ordenacao muda — entao re-selecionar e informar a nova posicao. Nova regra explicita.
6. **`SetStyleImporter` precisa de extensao para o nosso fluxo**: hoje `SlotConflictAction = { Overwrite, Skip, Cancel }` e o overwrite apaga antes de copiar (**sem backup**) e nao existe `KeepBoth` ("Manter os dois"). Adicionar `KeepBoth` + `backup` opcional, mantendo o comportamento dos chamadores atuais (`SetStyleImportDialog`).
7. **`canTransfer()` completo**: `!LiveShow && !korgStylePlayer_->isPlaying() && !core_.sharedState().isPlaying && !midiFilePlayer_->isPlaying()`; e **abortar durante a copia** se o play comecar (ou o drive sumir).
8. **Detalhes de copia atomica**: `.part` no mesmo diretorio, `Flush`, verificacao de tamanho, rename/replace atomico (`MoveFileExW(..., MOVEFILE_REPLACE_EXISTING)`), espaco livre com margem, limpeza de `.part` em cancelar/erro, bloqueio de caminhos com `..`/separadores, nomes FAT32, `.SET`/`STYLE` em maiuscula, busca case-insensitive.
9. **Deteccao de drive**: `QStorageInfo::mountedVolumes()` + filtro (nao-sistema, valido, ready, nao vazio) + heuristica `*.SET` (case-insensitive) ou `STYLE/`; `GetDriveTypeW` (WinAPI) para `DRIVE_REMOVABLE`; se varios candidatos -> dropdown; botao `Atualizar`; timer para ao fechar; se o drive sumir com o dialog aberto -> volta para "aguardando".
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

### 4.3 D3 — Granularidade do Receber (2 fases)
- **Fase 1 (este plano):** import estilo-a-estilo com o importador atual (`SetStyleImporter::importSelectedStyles`), gravando em `imports/styles/user_<U>/slot_<S>/<styleName>.STY` + `.meta.json` + `categories.json`. Um banco de 22 ritmos selecionado inteiro gera **22 arquivos `.STY`** dentro do **mesmo** `slot_<S>/` (um item por ritmo no browser). Nao quebra o browser.
- **Fase 2 (P-USB.5, separada):** guardar **1 arquivo-banco `.STY` por slot** (`FAVORITE01.STY` + meta com lista/count) e o browser **expandir** os N ritmos via `styleSummaries()`. Nao misturar com a transferencia USB.

### 4.4 D4 — Banco inteiro, nunca "ritmo solto"
- 1 ritmo vive dentro de um banco `.STY`. Enviar/receber sempre o **arquivo `.STY` inteiro** dentro de `Nome.SET/STYLE/`.
- "Enviar so este ritmo" (montar um banco novo com 1 ritmo) **nao existe** (exige writer `.STY`, fase futura). O dialog deve avisar: "Sera enviado o banco inteiro FAVORITE01.STY, que contem Ballada 2 (22 ritmos)".

### 4.5 D5 — Enviar a partir do ritmo selecionado (secao 12)
- Usa o `.meta.json` do item selecionado: `bankName` -> nome do arquivo no drive (`<bankName>.STY`), `styleName`, `internalIndex`. O conteudo enviado e o proprio arquivo do slot (copia do banco inteiro). Se o arquivo do slot nao tiver meta, cair para `completeBaseName()` do arquivo.
- Receber **(substituir)** grava na **posicao exata** (mesmo `user_U/slot_S` e mesmo arquivo-alvo; ver 8.x para nome/ordenacao).

---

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
- Listar pastas `*.SET` do drive selecionado (case-insensitive), ex. `MeuSet.SET`; + item `+ Novo SET…` que pede o nome (sanitizado, ver 10.5) e cria `Nome.SET/STYLE/` (maiusculas).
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
   - Aviso: `Sera enviado o banco inteiro FAVORITE01.STY, que contem Ballada 2 (22 ritmos). Nao existe envio de 1 ritmo isolado (exige editor/gravador de banco).`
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
2. Aguardar drive (R1). Listar bancos do drive (R2, em modo selecao unica): **pre-selecionar** o banco cujo `bankName == meta.bankName` e, dentro dele, o ritmo com mesmo `internalIndex`/`styleName` (se existir). Se nao existir, usuario escolhe o banco/ritmo manualmente.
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
12. **Nomes sanitizados** (FAT32/Windows): sem `< > : " / \\ | ? *`, sem pontos/espaços no fim, sem nomes reservados (`CON`, `PRN`, `AUX`, `NUL`, `COM1..9`, `LPT1..9`), sem `..`/separadores de caminho, comprimento seguro; extensao `.STY` maiuscula; `.SET` maiusculo. Falha de validacao -> mensagem, sem criar pastas.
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
bool isValidSetFolderName(const QString& name);   // sanitizacao FAT32/Win
bool isValidBankFileName(const QString& name);    // "*.STY"
QString sanitizeSetFolderName(const QString& raw); // adiciona ".SET" se faltar, maiuscula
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
- Recebe no construtor:
  ```cpp
  KorgUsbTransferDialog(const core::KorgStyleBank* /*ou caminhos*/, 
                        const std::function<bool()>& canTransferNow,
                        const QString& projectRoot,            // p/ testes
                        const QStringList& driveRootsOverride = {}, // p/ testes
                        Mode prefilledMode = Mode::None,       // §12
                        int userIdx = -1, int slotIdx = -1, int absSlot = -1,
                        QWidget* parent = nullptr);
  ```
- **Locks**: `canTransferNow()` avaliado ao abrir, a cada troca de tela e por QTimer 500ms na Home; quando `false`, mostra motivo (LIVE ou tocando) e desabilita acoes. Durante `Progress`, timer tambem checa `shouldAbort()` (play iniciou/drive sumiu) -> cancela.
- **Copia**: thread de trabalho (QThread) para `sendBankToDrive`/`receiveBankFromDrive`/`replaceStyleFromDrive`; UI so recebe sinais (progress, done, error). Botao Cancelar liga flag; durante o rename final (curto) desabilita Cancelar.
- **Estilos**: `objectName` + QSS no `prosound_dark.qss` (`panelCard`/`panelDialog` pattern dos outros dialogs); botoes grandes estilo menu (`#141d26`/`#4fc3f7`) para o Home; progress bar; textos em pt-BR do catalogo (11.1). Nao fixar "Pa700".
- **objectNames para testes**: `usbDlgHome`, `usbBtnSend`, `usbBtnRecv`, `usbSendBankCombo`, `usbDriveCombo`, `usbDestSetCombo`, `usbBtnNewSet`, `usbBtnSendNow`, `usbBtnCancel`, `usbProgressBar`, `usbStatusLabel`, `usbRecvBanksList`, `usbUserCombo`, `usbSlotCombo`, `usbBtnReceive`, `usbBtnOverwrite`, `usbBtnKeepBoth`, `usbBtnCancelAll`, `usbBtnClose`, `usbErrorLabel`.
- **MenuView**: `korgUsbBtn_` (objectName `menuKorgUsbBtn`) entre Pack e Config; sinal `korgUsbRequested()`; MainWindow conecta e abre `KorgUsbTransferDialog` modal.
- **§12 (P-USB.3b)**: botoes `btnSendToKorg`/`btnRecvFromKorg` no Style Browser; habilitacao via `BrowserView::selectedAbsSlot() >= 0` && canTransfer (LAB/parado); tooltips conforme motivo; abrem o mesmo dialog com `prefilledMode` e `userIdx/slotIdx/absSlot`.
- **Cancelar/Close**: clique no X ou Esc durante `Progress` pede confirmacao (`Cancelar transferencia? [Sim][Nao]`); apos cancelar, remove `.part` e fecha/volta a Home.

### 11.1 Catalogo de mensagens de erro (pt-BR, resumido)
- `KORG nao encontrado como drive. Ligue o cabo e no teclado: Media > USB > Enable.`
- `Drive selecionado nao tem pasta .SET e nao aceita novo SET.`
- `Ja existe FAVORITE01.STY no destino.` (seguido das 3 opcoes)
- `Espaco insuficiente no drive (livre: X, necessario: Y).`
- `Falha ao copiar: drive desconectado ou erro de I/O. Arquivo parcial removido.`
- `Arquivo de origem nao encontrado ou ilegivel.`
- `Nome invalido para o KORG (use letras/numeros, sem \\ / : * ? " < > |).`
- `Banco ilegivel: FAVORITE01.STY.`
- `Indisponivel em LIVE — mude para LAB.`
- `De STOP antes de transferir (ritmo tocando).`
- `Transferencia cancelada.`
- `Recebido: N ritmos para User U1 · Slot 7 — SERTANEJO.`
- `Substituido: slot 7 / posicao 5 (conteudo novo). Backup: Ballada 2.STY.bak-20261218-020000.`

## 12. Refactors pre-requisito (P-USB.2)

1. **`MainWindow.cpp` — 7 blocos duplicados do Style Browser** (confirmado: 7 ocorrencias de `auto* stb = lcdPanel_->styleBrowser()`, `refreshStyleBrowser = [this, stb]`, `setBankNames(...)` e `BrowserView::itemSelected` — todos sobre o MESMO `stb`).
   - Consolidar em UM setup (lambda/membro):

     - `refreshStyleBrowser(int userIdx, int slotIdx)` como **metodo membro** (`MainWindow::refreshStyleBrowser`) — inclui `setBankNames`, listagem de `slot_<S>/*.STY`, `setItems`, habilitacao de slots/abas (`setBankEnabled`/`setCategoryEnabled`) e (novo) re-aplicar selecao.
     - Um unico conjunto de conexoes `categorySelected`, `bankSelected`, `itemSelected`, `renameRequested`, `deleteRequested`, `importSetRequested`, `createRequested`, `editRequested`, `saveRequested`, etc.
   - Verificar que todo comportamento atual permaneça (incluindo: apos `deleteRequested`, rename, import etc. chamar `refreshStyleBrowser`).
   - Gate: CTest 23/23 + smoke manual (selecionar estilo, trocar U/slot, importar SET, deletar, renomear).
2. **`BrowserView`** — adicionar `selectedAbsSlot()`, `selectAbsSlot(int)` (mostra a pagina certa + destaca; nao emite sinal), preservar selecao em `setItems()` se ainda valido, e emitir `itemSelectionChanged` opcional (hoje `itemSelected` ja avisa clique).
3. **Nota**: o browser exibe o nome como `<arquivo baseName> [Verified]` (texto fixo "Verified", nao le `trustStatus` do meta) — manter como esta (nao alterar exibicao neste plano).

## 13. Testes (P-USB.1/P-USB.2/P-USB.3)

### 13.1 Automatizados (`tests/KorgUsbTransferTests.cpp` + CTest)
Usar `%TEMP%/...` (QDir::temp) para drive simulado e projectRoot; nunca escrever em `imports/` do repo.
- **Drives/sanitizacao**: `sanitizeSetFolderName`, `isValidSetFolderName` (rejeita `..`, `/`, `\`, `:`, reservados, vazio; adiciona/forca `.SET` maiusculo); `isValidBankFileName` (`*.STY`).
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
- §12 (P-USB.3b): selecionar item (via `selectAbsSlot(4)` ou clique simulado no botao do item) -> botoes habilitados; Enviar pre-preenche `FAVORITE01.STY`; Receber pre-seleciona `bankName+internalIndex`; substituir -> arquivo alvo com mesmo nome, conteudo novo, backup, selecao restaurada.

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
| **P-USB.1** | Core `KorgUsbTransfer` + extensao `SetStyleImporter` (KeepBoth/backup/atomico) + `tests/KorgUsbTransferTests` (drive fake em temp) | CTest 23/23 + novo teste 100%; nenhum uso de MIDI |
| **P-USB.2** | Refactor: `refreshStyleBrowser` membro + consolidar **7 blocos duplicados**; `BrowserView::selectedAbsSlot()/selectAbsSlot()` | CTest 100% + smoke manual do browser (selecao/troca U/slot/import/deletar/renomear) sem mudanca visual |
| **P-USB.3** | `KorgUsbTransferDialog` + botao `korgUsbRequested` no `MenuView` + wiring no `MainWindow` + QSS/objectNames | E2E leve com drive fake; mock aprovado; CTest 100% |
| **P-USB.3b** | Botoes contextuais no Style Play (`Enviar p/ KORG`, `Receber do KORG` substituindo) + pre-selecao `bankName+internalIndex` + refresh mantendo selecao | Mock da barra aprovado; E2E §12; CTest 100% |
| **P-USB.4** | Validacao manual no KORG Pa700 | checklist 13.3 passou no hardware |
| **P-USB.5** (Fase 2) | 1 arquivo-banco `.STY` por slot + browser expandindo 22 ritmos via `styleSummaries()` | So depois de P-USB.4; CTest 100% |

## 15. Criterios de aceite finais
- [ ] Enviar pelo cabo cria `Nome.SET/STYLE/*.STY` no drive, nunca `.STY` na raiz; estrutura `*.SET/STYLE` em maiuscula.
- [ ] Enviar a partir do item selecionado envia `<meta.bankName>.STY` (banco inteiro) e avisa.
- [ ] Receber importa para User/Slot escolhido, atualiza browser; `categories.json` preservado.
- [ ] Conflito sempre pergunta (Overwrite/Manter os dois/Cancelar); `(2)` gera nome livre; backup datado no sistema antes de sobrescrever.
- [ ] Receber (substituir posicao) mantem a posicao; backup datado; selecao restaurada.
- [ ] LIVE bloqueia; tocando bloqueia pedindo STOP; play iniciado durante copia aborta.
- [ ] Erro/cabo caiu no meio: `.part` removido, destino antigo intacto, mensagem clara.
- [ ] Sem MIDI/SysEx no fluxo; nada mexe em motor/RhythmStrip/Draft-Verified.
- [ ] CTest 100% em todas as fases (Debug e Release).
- [ ] Sem commit/push sem autorizacao.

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
