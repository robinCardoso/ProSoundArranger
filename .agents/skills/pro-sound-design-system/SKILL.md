---
name: pro-sound-design-system
description: Especialista no Design System, tokens e temas globais do ProSound Arranger. Consulte SEMPRE antes de criar ou editar dialogs, widgets, QSS, cores, fontes ou temas em src/ui/ e assets/themes/.
---

# Design System e Temas — ProSound Arranger

Este documento define as regras obrigatórias para estilização, tokens, troca de temas em runtime e preservação visual no **ProSound Arranger**. Plano completo em `docs/PLANO-DESIGN-SYSTEM.md`.

## 1. Arquitetura de Temas

```text
assets/themes/
  prosound_dark/           ← tema padrão (fallback oficial)
    theme.json             ← tokens semânticos (cores, fontes, raios)
    theme.qss              ← regras globais e por propriedade/objectName usando {{token}}
  palco_alto_contraste/    ← segundo tema (reutiliza prosound_dark/theme.qss automaticamente)
    theme.json
assets/styles/
  prosound_dark.qss        ← legado mantido apenas como fallback de emergência
```

- **Motor:** `prosound::ui::ThemeLoader` (`src/ui/ThemeLoader.hpp/.cpp`)
  - `availableThemes()` descobre todas as pastas válidas em `assets/themes/*/theme.json`.
  - `applyTheme(id)` carrega `theme.json` + `theme.qss` (com fallback para `prosound_dark/theme.qss` se o tema não tiver QSS próprio), resolve `{{token}}` e `{{asset.usb_check}}`, e aplica em `qApp->setStyleSheet(...)`.
  - `applySavedTheme()` é chamado no startup de `MainWindow.cpp` lendo `AppDataLocation/ui_settings.json`, com fallback seguro para `prosound_dark`.
  - `saveThemePreference(id)` persiste a escolha ao trocar em `MenuView` (`MENU > Configurações > Tema Visual`, `#menuThemeCombo`).
  - `F5` na janela principal recarrega o tema ativo (`ThemeLoader::currentThemeId()`) em tempo real sem recompilar.
  - `ThemeLoader::color(tokenName, fallback)` retorna `QColor` do tema ativo para widgets que desenham com `QPainter` (ex.: `RoundKnob`).

## 2. Regras de Ouro (Invioláveis)

1. **Zero cor solta no código C++:** nunca usar `#hex`, `rgb(...)` ou `QColor(r,g,b)` literal novo em `src/ui/` (exceto fallback defensivo em `ThemeLoader::color("token", fallback)`).
2. **Zero `setStyleSheet(...)` inline em dialogs novos ou migrados:** toda regra de estilo fica em `assets/themes/prosound_dark/theme.qss` usando `{{token}}`.
3. **Use papéis semânticos por propriedade, não QSS por `objectName` de cada botão:**
   - Botões: `btn->setProperty("variant", "primario" | "secundario" | "perigo" | "sucesso" | "card")`.
   - Labels: `lbl->setProperty("tone", "title" | "subtitle" | "muted" | "secondary" | "warn" | "error" | "ok")`.
   - Estados dinâmicos (ex.: validação `validationError`, verificação `verifyState`): atualizar via `setProperty(...)` + `w->style()->unpolish(w); w->style()->polish(w);`.
4. **Tema padrão (`prosound_dark`) imutável sem aprovação:** qualquer alteração visual exige print antes/depois aprovado pelo usuário. A tela **KORG USB (`KorgUsbTransferDialog`)** não pode mudar 1 pixel sem autorização explícita.
5. **Token é papel reutilizável:** nunca criar token de exceção por tela (ex.: `cor.fundo.dialog.usb`). Se um dialog precisa de papel específico, usar ou propor token semântico reutilizável.

## 3. Como Criar um Novo Tema (sem recompilar)

1. Crie `assets/themes/<novo_tema_id>/theme.json` copiando a estrutura de `assets/themes/prosound_dark/theme.json` (mantendo todas as chaves de `tokens` para não deixar `{{token}}` sem resolução).
2. Ajuste `"id"`, `"name"` e os valores em `"tokens"`.
3. Não precisa criar `theme.qss` se a geometria for a mesma — o `ThemeLoader` reutiliza `prosound_dark/theme.qss` automaticamente.
4. O novo tema aparecerá sozinho em `MENU > Configurações > Tema Visual` na próxima execução.

## 4. Checklist Obrigatório ao Mexer em UI / Temas

- [ ] Nenhum `#hex` ou `setStyleSheet` inline adicionado em C++.
- [ ] Todos os estados críticos cobertos: `:disabled`, `:checked`, `:hover`, `:focus`, `::item:selected`.
- [ ] Se alterou `theme.qss` ou algum dialog: rodar `ThemeLoaderTests` e `KorgUsbUiTests` (provas por pixel) e `ctest` completo em **Debug e Release** (`C:\msys64\mingw64\bin` no `PATH`).
- [ ] Se houver mudança visual: apresentar prints antes/depois antes de considerar pronto.
