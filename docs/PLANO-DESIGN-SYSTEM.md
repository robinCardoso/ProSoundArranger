# Plano de Design System e Tema Global — ProSound Arranger

**Status:** Fases DS.0 a DS.4 **Concluídas** (2026-12-18)  
**Data:** 2026-12-18  
**Regras invioláveis:**
1. Tema padrão (`prosound_dark`) **100% idêntico ao atual** — nenhuma mudança visual não aprovada, e a tela **KORG USB (Enviar/Receber)** aprovada não muda 1 pixel.
2. **Nenhuma cor solta nova no código** — toda cor/raio/fonte vem de token.
3. **Mudança visual somente após print aprovado** (antes/depois).
4. **Cada fase entrega:** testes automatizados + prints antes/depois + prova por pixel dos estados críticos (`disabled`, `checked`, `selected`, etc.).
5. **Sem commit e sem push** automáticos.

---

## 1. Diagnóstico Atual (O que já existe)

- Já existe um embrião de tema global em `assets/styles/prosound_dark.qss` (933 linhas), com **66 variáveis `@token`** declaradas no topo (linhas 7–79) e regras globais/por `objectName` (linhas 81–928).
- Já existe `ThemeLoader` (`src/ui/ThemeLoader.hpp` / `ThemeLoader.cpp`), chamado em `MainWindow.cpp` na inicialização (linha 72) e no atalho `F5` de recarga em tempo real (linha 294).
- Duas telas já seguem o padrão limpo (`objectName` + QSS externo, **0** `setStyleSheet` inline): `AudioView.cpp` e `PresetPickerDialog.cpp`.
- **Problema atual:** o restante dos dialogs, views do LCD e widgets customizados ainda usam **118 chamadas `setStyleSheet` inline** e **20 arquivos C++ com cores soltas (`#hex` ou `QColor`)**, além de regras duplicadas entre dialogs e ausência de regras base globais para `QRadioButton`, `QCheckBox`, `QListWidget`, `QLineEdit`, `QComboBox`, `QScrollBar` e `QPushButton:disabled`.

---

## 2. Inventário Completo (DS.0)

### 2.1 Chamadas `setStyleSheet(...)` inline em `src/ui/`

| Arquivo | Qtd `setStyleSheet` | O que estiliza inline |
|---|---:|---|
| `src/ui/lcd/MenuView.cpp` | 25 | Botões do menu principal, frames (`importBox`, `simBox`), combos, lista de bibliotecas, progress bar, botões de ação, botão `simSwitchBtn_` dinâmico |
| `src/ui/lcd/MidiPlayerView.cpp` | 22 | Frames (`transportBox`, `leftBox`, `rightBox`), botões transport/ação, slider de progresso, tabs, listas, `lyricsView_`, pills |
| `src/ui/lcd/KbdSetView.cpp` | 15 | Caixas de estilo/voz, botões e labels do LCD |
| `src/ui/lcd/BrowserView.cpp` | 13 | Botões de categoria/banco/página/slot, `centerFrame`, botões de ação (`importSetButton_`, `sendToKorgBtn_`, `receiveFromKorgBtn_`, `backBtn`) |
| `src/ui/lcd/PadView.cpp` | 9 | Botões de banco/pad/stop, `centerPadsFrame`, botões de ação |
| `src/ui/lcd/LcdPanel.cpp` | 8 | Elementos do painel LCD |
| `src/ui/dialogs/KorgUsbTransferDialog.cpp` | 8 | **QSS raiz completo do dialog** (linhas 90–110: `QDialog#korgUsbDialog`, `QLabel`, `QPushButton`, `:hover`, `:disabled`, `#usbHomeSendBtn`, `#usbHomeRecvBtn`, `#usbSendStartBtn`, `#usbRecvStartBtn`, `QComboBox`, `QListWidget`, `QLineEdit`, `QRadioButton`, `QListWidget::indicator` com `usb_check.png`, labels de erro/status) + títulos/notas + borda de validação (linha 1078) |
| `src/ui/dialogs/SetStyleImportDialog.cpp` | 7 | QSS raiz (`QDialog`, `QListWidget`, `QPushButton`, `:hover`), labels coloridos (`#ffd54f`, `#b0bec5`, `#90a4ae`), `QCheckBox` inline |
| `src/ui/dialogs/DeviceVerificationDialog.cpp` | 7 | QSS raiz (`QDialog`, `QLabel`, `QPushButton`, `:hover`, `:disabled`) + 5 variações de `stateLabel_` por estado de conexão |
| `src/ui/lcd/SplitView.cpp` | 4 | Botões de parte/split/voltar |
| `src/ui/dialogs/OperationModeDialog.cpp` | 3 | QSS raiz (`QDialog`, `QRadioButton`, `QPushButton`, `:hover`) + descrições `liveDesc` / `labDesc` |
| `src/ui/MainWindow.cpp` | 1 | `QMessageBox` inline na linha 1949 |
| `src/ui/ThemeLoader.cpp` | 1 | Aplicação global `qApp->setStyleSheet(qss)` (linha 85 — **infraestrutura**) |

### 2.2 Cores soltas (`#hex` / `QColor`) em código C++

Total de **20 arquivos** em `src/ui/` com literais de cor:
- **Views LCD:** `MenuView.cpp` (31), `BrowserView.cpp` (19), `MidiPlayerView.cpp` (19), `KbdSetView.cpp` (15), `PadView.cpp` (10), `LcdPanel.cpp` (10), `SplitView.cpp` (9).
- **Dialogs:** `KorgUsbTransferDialog.cpp` (26), `DeviceVerificationDialog.cpp` (10), `SetStyleImportDialog.cpp` (10), `OperationModeDialog.cpp` (6).
- **Widgets & Painéis:** `PadsAuxPanel.cpp` (12), `RhythmStrip.cpp` (12), `HwStripButton.cpp` (9), `RegistrationBar.cpp` (7), `RoundKnob.cpp` (7 — `QColor(...)` no `paintEvent`), `ChannelStrip.hpp` (4), `MixerPanel.cpp` (3).
- **Janela Principal / Helpers:** `MainWindow.cpp` (8 — inclui cores passadas para `menuView->setImportStatus(...)` e `QMessageBox`), `SplitWidgets.hpp` (8).

> **Observação sobre `HwStripButton`, `ChannelStrip`, `RegistrationBar`, `PadsAuxPanel`, `RhythmStrip`:** esses widgets já mapeiam a cor para propriedades dinâmicas (`ledRole`, `stripRole`), porém ainda recebem strings `#hex` como chave de lookup (ex.: `"#29b6f6"` → `"blue"`). Na migração, devem receber o **nome semântico do role** diretamente.
>
> **Observação sobre `RoundKnob.cpp`:** desenha via `QPainter` com `QColor(...)` fixos (trilha `#3a4552`, arco ativo `#29b6f6`, corpo `#5c6b7a` / `#d7dfe6`, ponteiro `#1b1e23`). Precisará ler tokens via `ThemeLoader` (ou `Q_PROPERTY` / helper de tema) para responder à troca de tema em runtime.

### 2.3 Regras duplicadas entre Dialogs

1. **Base `QDialog` + `QPushButton` repetida em 4 pontos:**
   - `DeviceVerificationDialog.cpp` (linhas 17–23)
   - `OperationModeDialog.cpp` (linhas 16–21)
   - `SetStyleImportDialog.cpp` (linhas 23–28)
   - `MainWindow.cpp` `QMessageBox` (linhas 1949–1952)
   - Todos repetem: fundo `#1c2026`, texto `#e6e8ec`, botão `#2e333d`, borda `#3e4552`, hover `#3a404d`, raio `4px`.
2. **Botão primário azul (`#1976d2` / borda `#42a5f5` / texto `#ffffff`):**
   - Repetido em `prosound_dark.qss` (`QPushButton:checked`, `#audioBackBtn`), `KorgUsbTransferDialog` (`#usbSendStartBtn`, `#usbRecvStartBtn`), `MenuView`, `BrowserView`, `MidiPlayerView`, `SplitView`.
3. **Botão de navegação/card escuro (`#141d26` / borda `#2e3f52` / texto `#4fc3f7`):**
   - Repetido em `prosound_dark.qss` (`#regBankSlotBtn`), `KorgUsbTransferDialog` (`#usbHomeSendBtn`, `#usbHomeRecvBtn`), `MenuView` (`packBtn`, `#menuKorgUsbBtn`, `#menuConfigBtn`), `PadView`, `SplitView`.
4. **Cor de desabilitado:**
   - Divergência atual entre `DeviceVerificationDialog` (`#607d8b` / `#181b20`), `KorgUsbTransferDialog` (`#69737f` / `#1a1e24` / borda `#2a2f38`), `MenuView` (`#607d8b` / `#1c2026`) e `prosound_dark.qss` (`#audioToggleBtn:disabled` usa `#546e7a`). O `QPushButton:disabled` global hoje **não existe** em `prosound_dark.qss`.
5. **Cores soltas ainda presentes até dentro de `prosound_dark.qss`:**
   - Linhas 175, 184, 213, 463–505, 562–572, 652, 724, 814–815 contêm `#hex` ou `rgba(...)` diretos sem `@token`.

---

## 3. Inventário de Componentes UI

Contagem de classes Qt usadas em `src/ui/` e componentes customizados:

| Componente | Ocorrências | Uso no sistema |
|---|---:|---|
| `QPushButton` | 490 | Botões padrão, primários, perigo, navegação, hardware strip (`HwStripButton`), pads, tabs |
| `QLabel` | 169 | Títulos, rótulos de campo, status/telemetria, valores LCD |
| `QFrame` | 64 | Cards (`centerArea`, `bottomStrip`, `panelCard`, `audioCard`), `lcdPanel`, `hwLed`, `clipLed` |
| `QComboBox` | 57 | Seleção de banco/destino/áudio/presets |
| `QListWidget` | 37 | Listas de ritmos, bancos, músicas, setlists, bibliotecas, SysEx |
| `QMessageBox` | 32 | Confirmações e alertas |
| `QDialog` | 26 | 5 dialogs dedicados (`KorgUsbTransferDialog`, `SetStyleImportDialog`, `DeviceVerificationDialog`, `OperationModeDialog`, `PresetPickerDialog`) + `regBankDialog` |
| `QRadioButton` | 22 | Seleção de modo (`OperationModeDialog`, `KorgUsbTransferDialog`) |
| `QSlider` | 16 | Faders de canal (`channelFader`), `balanceSlider`, `progressSlider_` |
| `QProgressBar` | 12 | `channelMeter`, barras de progresso (`MenuView`, `KorgUsbTransferDialog`) |
| `QLineEdit` | 11 | Campos de texto/busca/nome de destino |
| `QCheckBox` | 6 | Seleção em lote (`SetStyleImportDialog`, etc.) |
| `QTreeWidget` | 6 | Árvore de presets (`PresetPickerDialog`) |
| `QTabWidget` | 5 | Abas de listas (`MidiPlayerView`) |
| `QTextEdit` / `QPlainTextEdit` | 9 | Letras (`lyricsView_`), log MIDI (`midiMonitorLog`) |
| `QSpinBox` | 4 | BPM no LCD (`lcdBpmSpin`) |
| `QMenu` | 3 | Menus de combo/contexto (`audioComboMenu`) |
| `QScrollBar` | — | Usado implicitamente em listas/árvores/textos (hoje sem regra no QSS global) |
| **Customizados** | — | `RoundKnob` (QPainter), `HwStripButton` + `QFrame#hwLed`, `ChannelStrip` + `QFrame#clipLed`, `LcdPanel` |

---

## 4. Proposta de Tokens

Nomenclatura semântica hierárquica (`categoria.papel.estado`), mapeada 1:1 para os valores exatos do tema `prosound_dark` atual (garantindo zero diferença visual na migração):

### 4.1 Superfícies (`cor.fundo.*`)

| Token proposto | Valor atual (`prosound_dark`) | Onde é usado |
|---|---|---|
| `cor.fundo.janela` | `#16181d` | `QMainWindow`, `QWidget#centralWidget`, `QGraphicsView#mainGraphicsView` |
| `cor.fundo.workspace` | `#1b1e24` | `QFrame#centerArea` |
| `cor.fundo.card` | `#20232a` | `QFrame#bottomStrip`, `QFrame#panelCard`, `QHeaderView::section` |
| `cor.fundo.dialog` | `#1c2026` | `QDialog` base (`DeviceVerification`, `OperationMode`, `SetStyleImport`, `QMessageBox`) |
| `cor.fundo.dialog.usb` *(temporário — exceção removida na DS.2)* | `#1c222b` | `QDialog#korgUsbDialog` (preservar pixel exato durante DS.1; unificar com `cor.fundo.dialog` na DS.2) |
| `cor.fundo.strip` | `#14181f` | `channelStripCard`, `audioCard`, `BrowserView/MenuView/MidiPlayerView` boxes |
| `cor.fundo.lcd` | `#0b1118` | `QFrame#lcdPanel`, `QDialog#regBankDialog`, logs MIDI/SysEx |
| `cor.fundo.input` | `#10151c` | `QLineEdit`, `QComboBox`, `QListWidget` (dialogs USB / base) |
| `cor.fundo.lista` | `#11141b` | `QTreeWidget#presetPickerTree`, `libraryList_`, `lyricsView_` |
| `cor.fundo.lista.alt` | `#151922` | `alternate-background-color` em listas/árvores |
| `cor.fundo.controle` | `#2b303a` | `QPushButton` global, `QSpinBox`, `soloBtn`, `muteBtn`, `balCenterBtn` |
| `cor.fundo.controle.alt` | `#23262d` | Botões secundários em dialogs e views |
| `cor.fundo.controle.hover` | `#353b47` | Hover padrão de controles |
| `cor.fundo.controle.desabilitado` | `#1a1e24` | Estado `:disabled` de botões/inputs |
| `cor.fundo.tab` | `#1c222b` | Abas LCD, `audioSubTabBtn`, `padPartBtn`, `pickerFilterBtn` |
| `cor.fundo.medidor` | `#111318` | `channelMeter`, `balanceSlider` groove, `progressBar_` |
| `cor.fundo.banco` | `#141d26` | `regBankSlotBtn`, botões de card do Menu e Home USB |
| `cor.fundo.led.desligado` | `#3a3f4a` | `QFrame#hwLed` desligado |

### 4.2 Bordas (`cor.borda.*`)

| Token proposto | Valor atual (`prosound_dark`) | Onde é usado |
|---|---|---|
| `cor.borda.workspace` | `#282c34` | `centerArea` |
| `cor.borda.card` | `#2e333d` | `bottomStrip`, `panelCard` |
| `cor.borda.strip` | `#262e3d` | `channelStripCard`, `audioCard`, frames internos |
| `cor.borda.lcd` | `#263244` | `lcdPanel`, logs |
| `cor.borda.controle` | `#3e4552` | Botões, combos, inputs, spinbox |
| `cor.borda.controle.desabilitado` | `#2a2f38` | Controles `:disabled` |
| `cor.borda.banco` | `#2e3f52` | Botões de card (`#141d26`), inputs USB (`#10151c`) |
| `cor.borda.indicador` | `#6b7a8c` | Bordas de `QRadioButton::indicator`, `QCheckBox::indicator`, `QListWidget::indicator` |
| `cor.borda.hw` / `cor.borda.hw.base` | `#0b0c0f` / `#050608` | Botões físicos `hwStripBtn`, `hwRegBtn`, `hwCompactBtn` |

### 4.3 Texto (`cor.texto.*`)

| Token proposto | Valor atual (`prosound_dark`) | Onde é usado |
|---|---|---|
| `cor.texto.primario` | `#e6e8ec` | Texto padrão de janelas, dialogs, botões, listas |
| `cor.texto.contraste` | `#ffffff` | Texto sobre botões primários/ativos e barra LCD |
| `cor.texto.secundario` | `#b0bec5` | Subtítulos, descrições, abas inativas |
| `cor.texto.apagado` | `#90a4ae` | Hints, notas (`sendSingleHint_`, `variationsLabel_`), status idle |
| `cor.texto.desabilitado` | `#69737f` | Texto de widgets `:disabled` |
| `cor.texto.telemetria` | `#78909c` | Status e telemetria no LCD |
| `cor.texto.hw` | `#c5cbd6` | Rótulos dos botões de hardware |

### 4.4 Ações, Estados e Semântica (`cor.botao.*`, `cor.estado.*`, `cor.led.*`, `cor.role.*`)

| Token proposto | Valor atual (`prosound_dark`) | Onde é usado |
|---|---|---|
| `cor.botao.primario` | `#1976d2` | Botão primário (`Enviar`, `Receber`, `Voltar`, `:checked`) |
| `cor.botao.primario.borda` | `#42a5f5` | Borda de botão primário |
| `cor.botao.acento` | `#ef6c00` | Botão aplicar (`audioApplyBtn`), captura, `menuKorgImportBtn` |
| `cor.botao.acento.escuro` | `#d85a00` | Barra superior LCD, aba ativa LCD |
| `cor.botao.acento.borda` | `#ffb74d` | Borda de acento laranja, títulos de seção |
| `cor.botao.sucesso` / `.borda` | `#2e7d32` / `#66bb6a` | `Play`, `Conectar`, `Confirmar`, `+ Adicionar .sf2` |
| `cor.botao.perigo` / `.borda` | `#3a1f1f` / `#8e3a3a` | `Stop Pads`, `audioDangerBtn` (`#ffcdd2` texto) |
| `cor.estado.foco` | `#4fc3f7` | Borda `:focus`, indicador marcado (`radio`/`checkbox`), texto card USB |
| `cor.estado.aviso` | `#ffd54f` | Status de atenção, notas de laboratório/draft |
| `cor.estado.erro` | `#ff8a80` (ou `#ef5350`) | Labels de erro (`usbSendErrorLabel`, falha de importação) |
| `cor.estado.ok` | `#69f0ae` (ou `#81c784`) | Status verificado / sucesso |
| `cor.knob.*` | `#3a4552`, `#29b6f6`, `#5c6b7a`, `#d7dfe6`, `#20262e`, `#1b1e23`, `#556272` | `RoundKnob::paintEvent` |
| `cor.led.*` | `cyan #80deea`, `blue #29b6f6`, `amber #ffa726`, `red #ef5350`, `green #66bb6a`, `yellow #ffee58`, `teal #80cbc4` | `QFrame#hwLed[ledOn="true"]` |
| `cor.role.*` | `mixer24 #90caf9`, `midi16 #4fc3f7`, `voice #69f0ae`, `pads #ffcc80` | `ChannelStrip` e títulos de seção |

### 4.5 Tipografia, Raios e Espaçamentos

| Token proposto | Valor atual (`prosound_dark`) | Onde é usado |
|---|---|---|
| `fonte.familia.principal` | `"Segoe UI", sans-serif` | Aplicação global |
| `fonte.familia.mono` | `Consolas, monospace` | Logs MIDI e SysEx |
| `fonte.tamanho.xs` / `sm` / `md` / `lg` | `10px` / `11px` / `12px` / `14px` | Escala tipográfica |
| `raio.pequeno` | `3px` | Tabs, LEDs, botões compactos |
| `raio.botao` | `4px` | Botões de dialog, inputs, combos |
| `raio.card` | `6px` | Cards médios, botões principais |
| `raio.painel` | `8px` | `centerArea`, `bottomStrip`, `panelCard` |
| `raio.lcd` | `10px` | `lcdPanel` |
| `espaco.xs` / `sm` / `md` / `lg` | `4px` / `6px` / `10px` / `16px` | Margins e gaps padrão |

---

## 5. Estrutura de Pastas de Tema e `ThemeLoader` em Runtime

### 5.1 Estrutura proposta em `assets/themes/`

```text
assets/
  themes/
    prosound_dark/
      theme.json      ← metadados (id, nome, autor) + mapa de tokens (cores, fontes, raios, espaçamentos)
      theme.qss       ← regras globais + regras específicas usando {{token}} (ou @token)
      icons/          ← (opcional) ícones específicos do tema, com fallback para assets/icons/
    prosound_light/
      theme.json
      theme.qss
    palco_alto_contraste/
      theme.json
      theme.qss
```

> **Compatibilidade durante a transição:** `assets/styles/prosound_dark.qss` pode ser mantido como fallback ou removido apenas quando `DS.1`/`DS.2` estiverem validados e aprovados.

### 5.2 Formato do `theme.json`

```json
{
  "id": "prosound_dark",
  "name": "ProSound Dark (Padrão)",
  "version": 1,
  "tokens": {
    "cor.fundo.janela": "#16181d",
    "cor.fundo.dialog": "#1c2026",
    "cor.botao.primario": "#1976d2",
    "cor.texto.primario": "#e6e8ec",
    "cor.texto.apagado": "#90a4ae",
    "raio.botao": "4px"
  }
}
```

### 5.3 Como o `ThemeLoader` carrega e troca em runtime

1. **Descoberta de temas (`availableThemes()`):** varre `assets/themes/*/theme.json` e retorna lista `{ id, name, dirPath }`.
2. **Carregamento (`applyTheme(themeId)`):**
   - Lê `theme.json` → preenche mapa `QHash<QString, QString> tokens_`.
   - Lê `theme.qss` (do próprio tema, ou se o tema herdar `baseTheme`, faz fallback para o `theme.qss` base — assim criar um tema novo exige **só `theme.json`** se a geometria for a mesma!).
   - Resolve tokens de URL de ícones relativos (ex.: `{{asset.usb_check}}` → caminho absoluto normalizado de `assets/themes/<id>/icons/usb_check.png` com fallback para `assets/icons/usb_check.png`).
   - Substitui todos os tokens (ordenados do maior nome para o menor para evitar colisão de prefixo) e aplica `qApp->setStyleSheet(expandedQss)`.
3. **Widgets `QPainter` (`RoundKnob`) e propriedades dinâmicas:**
   - `ThemeLoader::color(tokenName)` retorna `QColor` do tema ativo.
   - `ThemeLoader` emite sinal (ou notifica via `QApplication::paletteChanged` / `StyleChange` / callback) para `RoundKnob` e demais widgets customizados fazerem `update()`.
4. **Sem recompilar, sem reiniciar:** ao escolher o tema no `MENU` (DS.3) ou apertar `F5`, `ThemeLoader::applyTheme(id)` reaplica o QSS instantaneamente em toda a aplicação (`MainWindow`, LCD e dialogs abertos/futuros).

---

## 6. Plano Passo a Passo (Fases DS.1 a DS.4)

### Fase DS.0 — Auditoria e Plano ✅ CONCLUÍDA
- **Entregável:** este documento (`docs/PLANO-DESIGN-SYSTEM.md`).

### Fase DS.1 — Infraestrutura de Tokens + Tema `prosound_dark` equivalente ✅ CONCLUÍDA
- **Entregue:**
  - `assets/themes/prosound_dark/theme.json` e `assets/themes/prosound_dark/theme.qss` (zero `#hex`/`rgba()` soltos).
  - `ThemeLoader` (`src/ui/ThemeLoader.hpp/.cpp`) com `applyTheme()`, `applyDarkTheme()`, `color()`, `token()`, `F5` live reload e fallback seguro para `assets/styles/prosound_dark.qss`.
  - Suíte `tests/ThemeLoaderTests.cpp` registrada no `CMakeLists.txt` e `CTest`.

### Fase DS.2 — Regras Base Globais + Limpeza Dialog a Dialog ✅ CONCLUÍDA
- **Entregue:**
  - Regras base globais no `theme.qss` para `QDialog`, `QMessageBox`, `QPushButton:disabled`, `QRadioButton`, `QCheckBox`, `QListWidget`, `QLineEdit`, `QComboBox` e `QScrollBar`.
  - Propriedades semânticas de papel: `QPushButton[variant="primario|secundario|perigo|sucesso|card"]` e `QLabel[tone="title|subtitle|muted|secondary|warn|error|ok"]`, além de `validationError` e `verifyState`.
  - Token temporário `cor.fundo.dialog.usb` removido.
  - Todos os 5 dialogs (`OperationModeDialog`, `DeviceVerificationDialog`, `SetStyleImportDialog`, `KorgUsbTransferDialog`, `PresetPickerDialog`) + `QMessageBox` (`MainWindow.cpp`) + `RoundKnob` (`ThemeLoader::color`) migrados sem `setStyleSheet` inline duplicado.
  - Provas por pixel em `KorgUsbUiTests` (168+ checks) e `ThemeLoaderTests` (botão primário, desabilitado, radio, checkbox, lista selecionada).
  - *Nota opcional (futura):* views internas do LCD (`MenuView`, `BrowserView`, `MidiPlayerView`, `KbdSetView`, `PadView`, `SplitView`, `LcdPanel`) ainda preservam seus `setStyleSheet` originais e podem ser migradas incrementalmente quando desejado.

### Fase DS.3 — Segundo Tema de Prova (`palco_alto_contraste`) no MENU ✅ CONCLUÍDA
- **Entregue:**
  - `assets/themes/palco_alto_contraste/theme.json` (alto contraste para palco, reutilizando `prosound_dark/theme.qss`).
  - `ThemeLoader::availableThemes()` descobrindo temas em `assets/themes/*/theme.json`.
  - Seletor `QComboBox#menuThemeCombo` em `MenuView` (`MENU > Configurações`) trocando o tema em runtime sem recompilar.
  - Prova por pixel em `ThemeLoaderTests` validando a mudança real de fundo, botão primário e desabilitado ao trocar no combo.

### Fase DS.4 — Persistência do Tema nas Configurações ✅ CONCLUÍDA
- **Entregue:**
  - `ThemeLoader::saveThemePreference()`, `loadSavedThemeId()` e `applySavedTheme()` persistindo `themeId` em `AppDataLocation/ui_settings.json`, com fallback seguro para `prosound_dark` quando ausente/inválido/corrompido.
  - `MainWindow.cpp` inicializa via `ThemeLoader::applySavedTheme()` e `F5` recarrega `ThemeLoader::currentThemeId()`; `MenuView.cpp` salva automaticamente ao trocar o tema.
  - `ctest` Debug (`27/27`) e Release (`27/27`) 100% verdes.
