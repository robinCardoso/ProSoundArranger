# MOCK / SPEC — P-USB.0 — Enviar e Receber Ritmo via Cabo USB (KORG como drive)

> P-USB.0 = somente **mock/spec corrigido**. Nada de `KorgUsbTransfer`/dialog implementado ainda.
> Alvo: Prosound-wk. Relacionado: `KorgStyleModel` (parse/conteudo `.STY`), `SetStyleImporter` (import `.SET`),
> `MenuView` (MENU DO SISTEMA), `OperationMode` (LIVE/LAB), `KorgMidiStylePlayer` (esta tocando?).

## 1. Ideia em 1 frase
Editei/escolhi um **banco `.STY` no sistema** → mando para o Pa700 pelo **cabo USB** (o Pa vira drive de massa),
sem pendrive. Editei um ritmo no Pa700 → salvo lá → **trago para o sistema** pelo cabo, sem pendrive.

## 2. O que isso NÃO é
- **Não** é envio de ritmo por MIDI ao vivo (isso é o motor atual — intacto).
- **Não** é controle da tela do teclado: `Media > USB > Enable` e `Media > Load` continuam **manuais** no Pa.
- **Não** é sincronização automática: só transfere quando o usuário clica.
- **Não** usa SysEx nem MIDI: é **cópia de arquivo** (`QFile`/`QDir`/`QStorageInfo`).

## 3. As 3 decisões aplicadas (correções sobre o mock original)

| # | Mock original | Decisão corrigida |
|---|---|---|
| D1 | “Criei ou editei um ritmo no **sistema**, mando para o Pa700” | O `Prosound-wk` **não tem editor/save de `.STY`** hoje. No **ENVIAR**, a origem é um **banco `.STY` existente no projeto** (ex.: `sf2/OriginalJan2025.SET/STYLE/FAVORITE01.STY`, 22 ritmos). “Criar/editar no sistema e salvar `.STY`” fica para uma fase de editor (fora deste escopo). |
| D2 | ENVIAR mostrava “Slot: [Slot 1 - SERTANEJO ▼]” | O conceito de **Slot (U1..U10 × Slot 1..16, com nome de categoria ex.: SERTANEJO)** é do **RECEBER** (destino no sistema). No **ENVIAR**, o que se escolhe é a **pasta `.SET` de destino no drive do Korg** (ex.: `MeuSet.SET`) ou `+ Novo SET…` — sempre `Nome.SET/STYLE/NOME.STY`, **nunca `.STY` na raiz**. |
| D3 | RECEBER dizia “22 ritmos recebidos para Slot 1 - SERTANEJO” sem definir arquivo | **1 arquivo-banco `.STY` por slot**: o `FAVORITE01.STY` (22 ritmos) é copiado inteiro para `imports/styles/user_<U>/slot_<S>/FAVORITE01.STY` + meta (com a lista/count dos 22). O Style Browser passa a **expandir os 22 ritmos** lendo o bank (`KorgStyleBank::styleSummaries`). O importador atual estilo-a-estilo (`SetStyleImporter`) **não muda**. |

---

## 4. Onde fica na tela
MENU DO SISTEMA (já existe `MenuView`):
```
MENU DO SISTEMA
┌──────────────────────────────────────────────┐
│ Pack Instalação (Importar / Exportar)        │
├──────────────────────────────────────────────┤
│ KORG USB — ENVIAR / RECEBER RITMO   ◄ NOVO   │
├──────────────────────────────────────────────┤
│ Configurações                                │
└──────────────────────────────────────────────┘
```
Clicando abre o diálogo **`KorgUsbTransferDialog`** (QDialog + QStackedWidget), com:

```
KORG USB — ENVIAR / RECEBER RITMO
   [ ↑ Enviar para o Korg ]
   [ ↓ Receber do Korg    ]
   [ Fechar ]
```
- **Bloqueios**: em **LiveShow** → abre com aviso “Disponível apenas em LAB” e ações desabilitadas.
  Se o ritmo (ou Player) estiver **tocando** → “Dê STOP antes de transferir” e ações desabilitadas.
- Texto genérico **KORG** (não fixar “Pa700”); nada de “【entity-…】”.

---

## 5. Fluxo ENVIAR — sistema → teclado (corrigido)

### Tela E1 — Escolher o banco de origem (sistema)
```
ENVIAR PARA O KORG

Banco de origem (do projeto):
[ FAVORITE01.STY — 22 ritmos        ▼ ]
   (lista = varredura dos .SET do projeto, ex. sf2/OriginalJan2025.SET/STYLE/*.STY)

Destino no drive do KORG:
[ MeuSet.SET ▼ ]  [ + Novo SET… ]   (aparece quando o drive é detectado)

[ Continuar ]   [ Cancelar ]
```
- Banco origem: `KorgStyleBank::loadFromFile` + `styleSummaries()` → nome, **N ritmos**, tamanho.
- Destino: lista as pastas `*.SET` encontradas no drive (case-insensitive). `+ Novo SET…` pede o nome e cria `NOME.SET/STYLE/`.
- Se o banco de origem não existir mais no projeto → erro claro.

### Tela E2 — Esperar o drive KORG
```
ENVIAR PARA O KORG

1. Ligue o cabo USB no Pa700 (porta USB Device)
2. No teclado: Media > USB > Enable

Status: aguardando o KORG aparecer como drive...
[ Cancelar ]
```
- Detecção: `QStorageInfo::mountedVolumes()` a cada ~1s (QTimer): drives não-sistema, prontos, com pasta `*.SET`
  ou `STYLE/`. Várias unidades candidatas → `Drive: [E:\ (MeuSet.SET) ▼]` + botão `Atualizar`.
- Quando aparece: `Status: OK — KORG detectado (drive E:\)` → habilita **Enviar agora**.

### Tela E3 — Conflito (se já existe arquivo com o mesmo nome no destino)
```
ATENÇÃO — já existe FAVORITE01.STY em E:\MeuSet.SET\STYLE

[ Sobrescrever ]   [ Manter os dois ]   [ Cancelar ]
```
- `Manter os dois` → grava `FAVORITE01 (2).STY` (se também existir, próximo número livre).
- **Nunca sobrescreve sem confirmar**; cancelar não altera nada.

### Tela E4 — Copiando (atômico)
```
Copiando para o KORG...
MeuSet.SET/STYLE/FAVORITE01.STY   ████████░░ 80%   (12,3 / 15,4 MB)
[ Cancelar ]
```
- Copia para **`FAVORITE01.STY.part`** no mesmo diretório e só no fim renomeia
  (`MoveFileEx(REPLACE_EXISTING)` / remove+rename). Cópia em bloco com `processEvents` (não congela a UI).
- Se faltar espaço (`QStorageInfo::bytesAvailable`) → erro antes de copiar.
- Se o drive sumir/erro no meio → remove `.part`, destino antigo intacto, mensagem de erro clara.

### Tela E5 — Pronto (falta carregar no teclado)
```
OK — FAVORITE01.STY copiado para o KORG

Agora no teclado:
1. Media > USB > Disable
2. Media > Load > MeuSet.SET > STYLE > FAVORITE01.STY
```
- Se foi “Manter os dois”, mostra o nome final (`FAVORITE01 (2).STY`).

---

## 6. Fluxo RECEBER — teclado → sistema (corrigido)

### Tela R1 — Esperar o drive KORG
```
RECEBER DO KORG

1. No teclado, salve antes: Media > Save > Save All / Style
2. Depois: Media > USB > Enable
3. Aguardando o KORG aparecer como drive...

Status: aguardando...        [ Cancelar ]
```

### Tela R2 — Escolher o que trazer e o destino no sistema
```
RECEBER DO KORG — drive E:\

☑ MeuSet.SET/STYLE/FAVORITE01.STY   (22 ritmos)
☐ MeuSet.SET/STYLE/FAVORITE02.STY   (18 ritmos)

Destino: User [ U1 ▼ ]   Slot [ 7 — SERTANEJO ▼ ]   (Slot 1..16; nome = categoria)

[ Receber ]   [ Cancelar ]
```
- Bancos = `SetStyleImporter::scanSetDirectory(<drive>/<*.SET>)` + `KorgStyleBank::styleSummaries()`.
- Destino = `user_<U+1>` / `slot_<S+1>` (nomes do `categories.json`).
- Se já existir arquivo igual no slot destino → **pergunta** com **Backup**:
  `[ Sobrescrever (faz backup) ]  [ Manter os dois ]  [ Cancelar ]`.
  Backup = `imports/styles/_backups/user_<U>/slot_<S>/FAVORITE01.STY.bak-YYYYMMDD-HHMMSS` (cópia antes de substituir).

### Tela R3 — Copiando (atômico, cópia para dentro do projeto)
```
Recebendo do KORG...
FAVORITE01.STY   ██████░░░░ 60%      [ Cancelar ]
```
- Copia do drive para `imports/styles/user_<U>/slot_<S>/FAVORITE01.STY.part` → renomeia no fim; grava `.meta.json`
  (`bankName`, `styleName(s)`, `styleCount`, `internalIndex` list/count, `bpm`) e apaga `.part` em erro.
- **Nunca usa direto do drive**: sempre copia para o projeto (se desligar o cabo, o ritmo continua no sistema).

### Tela R4 — Pronto
```
OK — 22 ritmos recebidos para User U1 · Slot 7 — SERTANEJO
Ballada 1, Ballada 2, Pop 1, Pop 2, Bolero... (22)

[ Concluir ]
```
- Chamar `refreshStyleBrowser(user, slot)` (refatorar a lambda hoje duplicada para um método membro) e o browser
  passa a listar/expor os 22 ritmos do banco `/FAVORITE01.STY`.

---

## 7. Regras que NÃO podem quebrar (atualizadas)
1. **Estrutura intacta**: sempre `<Nome>.SET/STYLE/<NOME>.STY` no drive do Korg; **nunca** `.STY` na raiz.
2. **Nunca sobrescrever sem perguntar** (nem no teclado nem no sistema). Conflito → 3 botões.
3. **Backup antes de sobrescrever no sistema** (`_backups/.../arquivo.bak-YYYYMMDD-HHMMSS`).
4. **Em LIVE = bloqueado** (só em LAB). Em **LIVE** as ações ficam desabilitadas com aviso.
5. **Com ritmo tocando = bloqueado** (`korgStylePlayer_->isPlaying()` / `core_.sharedState().isPlaying` / Player):
   exige STOP antes; se o START for pressionado durante a cópia → interrompe e apaga `.part`.
6. **Cabo caiu no meio**: erro claro; copia para `.part` e só renomeia no fim (`MoveFileEx(REPLACE_EXISTING)`);
   destino anterior nunca fica pela metade.
7. **Sem SysEx/Sem MIDI** nessa tela: nenhuma chamada a `MidiOutputManager`/`korgRouter_`.
8. **Receber copia para dentro do projeto** (mesma lógica da importação `.SET` atual), não usa direto do drive.
9. **Banco = 1 `.STY`** (contém N ritmos internos). Enviar = copia o arquivo `.STY` do banco inteiro.
   Receber = copia o arquivo `.STY` inteiro para 1 slot (D3) — o browser expande os N ritmos por `styleSummaries`.

## 8. O que muda × o que NÃO muda
**Muda:**
- Novo item no MENU + `KorgUsbTransferDialog` (fluxos E1–E5, R1–R4).
- Novo módulo `core/KorgUsbTransfer` (detecção de drive, scan de bancos, cópia atômica `.part`→rename, conflitos
  “sobrescrever / (2) / cancelar”, backup datado).
- Browser de estilos: expandir ritmos de um banco `.STY` por `styleSummaries` (por causa da D3, quando o item do slot
  é um arquivo-banco).
- Refatorar `refreshStyleBrowser` (lambda duplicada no MainWindow) para método membro.
**NÃO muda:**
- Style Play, lista de ritmos, RhythmStrip, motor MIDI (`KorgMidiStylePlayer`/`KorgStyleRouter`), simulação.
- Importar `.SET` por pendrive/pasta (`SetStyleImporter`, `SetStyleImportDialog`) — continua igual.
- Draft/Verified (continua só para SysEx/comandos críticos); arquivos copiados são NaCl/Raw como hoje.
- Sem editor de `.STY` no sistema (fora do escopo; D1).

## 9. Teste que prova (automatizado com “drive simulado” + manual no Pa700)
Automatizado (pasta temporária `%TEMP%/KorgDrive/MeuSet.SET/STYLE/`):
1. Enviar `FAVORITE01` → `KorgDrive/MeuSet.SET/STYLE/FAVORITE01.STY` criado, sem `.STY` na raiz, sem `.part` sobrando.
2. Conflito: `Sobrescrever` substitui; `Manter os dois` gera `FAVORITE01 (2).STY`; `Cancelar` não toca.
3. Receber do “drive”: lista `FAVORITE01.STY (22 ritmos)`; importa para `user_1/slot_7` criando arquivo + meta;
   se já existia → backup `.bak-<data>` criado.
4. Falha no meio (destino read-only / fonte removida): `.part` removido, destino anterior intacto, erro exibido.
5. Locks: `LiveShow` ⇒ transferência bloqueada; `isPlaying()` ⇒ bloqueado pedindo STOP.
6. Sem MIDI: nenhuma chamada ao `MidiOutputManager` durante enviar/receber.
Manual no Pa700:
- USB Enable ⇒ drive aparece no PC ⇒ Enviar ⇒ USB Disable ⇒ Media > Load > MeuSet.SET > STYLE > FAVORITE01.STY ⇒ toca.
- Editar ritmo no Pa, Save, USB Enable ⇒ Receber ⇒ aparece no Slot escolhido ⇒ toca no sistema.

## 10. Fora do escopo (depois)
- Editor/save de `.STY` no sistema (para “criei/editei no sistema e mando” — D1).
- Sincronização automática / watcher contínuo / transferência em background com o app fechado.
- SysEx/MIDI na tela (continua só cópia de arquivo).
- Renomear/Excluir bancos no dialogo, múltiplos bancos simultâneos (pode entrar depois), deleção em massa.
