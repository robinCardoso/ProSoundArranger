# Plano — Motor Korg Fase 2 (Elementos/CVs VAR2..4, INTRO, FILL, BREAK, ENDING)

> **Contexto:** a Fase 0/1 já entrega: decoder KORF (container+TOC+XRef+OC31) e o **mapeamento do CV0 do Elemento VAR1 → 8 trilhas nomeadas** (Drum/Perc/Bass/Acc1..5) com **MSB/LSB/PC** (`TrackConfig`); o player envia **Bank/PC antes das notas**, **ACCOMP OFF=só Drums**, STOP→panic, e **Modo Simulação** (log sem enviar). O **BPM** agora é meta `0x51` do stream, **0 quando ausente** (Ballada 1 = 0; o BPM real Korg está no **STS**, futuro).
> **Objetivo deste plano:** suportar **todos os 15 Elementos e as CVs** (variar VAR1..4, INTRO1..3, FILL1..4, BREAK, ENDING1..3) para trocar seção ao vivo, mantendo **sem transposição no app** (Opção A) e **sem áudio no PC**.
> **Regra de ouro:** este trabalho **não pode** quebrar o que existe. O `KorgStyleModelTests` (8 trilhas + `tempoBpm==0`) é o **guarda de regressão**.

---

## 0. Estado atual (baseline travado)
- `KorgStyleModel.cpp`: `loadFromFile` (container/TOC/XRef) → `dataOffsets_`; `parseStyleByIndex` decompõe OC31, decodifica streams, e monta **apenas o VAR1/CV0** (`sound` inicial). `KorgStyleTrackData{name,msb,lsb,program,events}`.
- `KorgMidiStylePlayer`: `setDocument`, `setAccompEnabled`, Bank/PC no start, loop por tick, panic.
- Testes: `KorgStyleModelTests` (8 trilhas, tempo==0), `KorgMidiStylePlayerTests` (Bank/PC Drum 120/64/96, ACCOMP OFF⇒bass 0, panic), `KorgStartGateTests` (sim/Lab/Live).

---

## 1. Modelo: representar 15 Elementos + CVs (novo)
Hoje `KorgStyleDocument.tracks` é **plano** (um CV). Precisa virar **por Elemento/CV**.

### 1.1 Estruturas (em `KorgStyleModel.hpp`)
```cpp
enum class KorgStyleElementId : int { Var1=0,Var2,Var3,Var4,Intro1,Intro2,Fill1,Fill2,
                                      Ending1,Ending2,Break,Intro3,Ending3,Fill3,Fill4 };
struct KorgCvTrackMapping { int trackType; int trackId; }; // trackId 0..7 (Drum..Acc5)
struct KorgChordVariation {
    bool available{false};
    QList<KorgCvTrackMapping> mapping;   // ~8 entradas
    QList<KorgStyleTrackData> tracks;    // 8 trilhas materializadas
    int lengthTicks{0};
};
struct KorgStyleElement {
    KorgStyleElementId id{...};
    bool hasData{false};
    int cvWithDataMask{0};               // bits de CVs presentes
    int numerator{4}, denominator{4};
    QVector<KorgChordVariation> cvs;     // ate 6 (Var) / 2 (demais)
};
struct KorgStyleDocument {
    ... // campos atuais
    QVector<KorgStyleElement> elements;  // 15
};
```
> **Compatibilidade:** manter `tracks` (VAR1/CV0) preenchido como **atalho** para não quebrar o código atual (player/tela), e **adicionar** `elements`. O teste existente continua passando.

---

## 2. Parse: varrer TODOS os Elementos/CVs
Em `parseStyleByIndex`, hoje paramos no **primeiro** `StyleElementData` (`haveCv0`). Mudar para **iterar todos** os `StyleElementData` na ordem dos **bits** (como o irmão `arranjador-pro`):
- `remainingElemFlags` = máscara de elementos presentes (dos chunks na ordem).
- Cada `StyleElementData` gera `KorgStyleElement` no próximo bit.
- Dentro do elemento:
  - `type==1` → **StyleElementInfo**: `cvWithDataMask`, `encTs` (num/den), `nChordEnt` (ChordTable), `cueMode`.
  - `type==2` → **TrackConfig** (8×6: expression,MSB,LSB,PC,KeyLo,KeyHi) — **base para Bank/PC de cada CV**.
  - `type==3` → **CV**: `masterLen`, `masterEvents`, `nMap`, **`trackMapping` (trackType,trackId)**; decodifica **cada trilha** do CV via `MIDITrackMap` (`trackBaseIndex + m → rawIdx`).
- Materializar `KorgChordVariation.tracks` (8) usando o **mesmo** mapeamento `trackId→canal`/`TrackConfig` já usado hoje.

**Aceite:** Ballada 1 → `elements` com Var1..(o que existir), cada um com CVs; `elements[Var1].cvs[0].tracks == 8` (idêntico ao `tracks` atual).

---

## 3. Player: trocar de seção ao vivo (sem transpor)
Adicionar ao `KorgMidiStylePlayer`:
- `void setActiveElement(KorgStyleElementId)` e `void setActiveCv(int)` (com **queue na virada de compasso** — não no meio).
- `runLoop` passa a ler as trilhas **do CV ativo** (não o `tracks` plano). Ao trocar elemento/CV: **agendar** para o próximo compasso, **Bank/PC do novo CV antes das notas**.
- **FILL dinâmico**: FILL da variação ativa (AA..DD), como o irmão.
- **INTRO/ENDING/BREAK**: tocar o elemento até o fim e retornar a VAR (ENDING → STOP).
- **Regras de disponibilidade**: desabilitar botão de seção sem dados (`element.hasData`/`cvWithDataMask`).
- **ACCOMP OFF**: já pronto (só canal 9). **ACCOMP ON**: todas as 8 trilhas.
- **Sem NTT**: não transpor no app (o teclado faz). (Se o `TrackConfig` trouxer NTT, **ignorar**.)

**Aceite:** START em VAR1; tocar FILL não trava; trocar VAR1→VAR2 no próximo compasso; ENDING1 para no fim; INTRO1 toca e volta.

---

## 4. UI (RhythmStrip) — seções reais
- `INTRO 1..3`, `MAIN A..D`, `FILL 1..4`/dinâmico, `BREAK`, `ENDING 1..3` → emitem `elementSelected(id)`.
- Botões **desabilitados** se o elemento não existe; **FILL** habilitado conforme a variação ativa.
- Já pronto: ACCOMP, disable geral sem ritmo (`setStyleLoaded`).

---

## 5. BPM real (STS) — opcional nesta fase
- Ler o **`StylePerformances`/STS** do objeto (submódulo `0x04000108`, BPM no payload) — como o irmão — para preencher `tempoBpm` quando **não** houver meta `0x51`.
- Regra mantida: **0 quando desconhecido** (nunca 120 default).

---

## 6. Testes (contrato)
1. `KorgStyleModelTests` (atualizar, mantendo o guarda):
   - Ballada 1 → `tracks==8`, **`tempoBpm==0`**, e **agora** `elements` não vazio; `elements[Var1].cvs[0].tracks==8` com **Drum 120/64/96**, **Bass 121/64/112**.
   - Um estilo com FILL/ENDING (ex.: outro fixture) → `element(Fill1).hasData==true`.
2. `KorgMidiStylePlayerTests`:
   - Bank/PC Drum 120/64/96 (já); ACCOMP OFF⇒bass 0 (já).
   - **Novo:** trocar VAR1→FILL em execução **não trava** e dispara notas do FILL; sem transposição.
3. `KorgStartGateTests`: inalterado (sim/Lab/Live).
> Rodar: `ctest --test-dir build/debug --output-on-failure` (esperado 21+/21).

---

## 7. Ordem de execução (passo a passo)
1. **P2.0** — Adicionar estruturas (`elements/cvs/mapping`) **sem mudar** `tracks` (compat) + build.
2. **P2.1** — Parse de **todos** os `StyleElementData`/CVs → preencher `elements`; manter `tracks`=Var1/CV0. Teste: `elements[Var1].cvs[0].tracks==8`.
3. **P2.2** — Player: `setActiveElement/setActiveCv` + queue na virada do compasso + Bank/PC do CV. Teste: troca VAR→FILL sem travar.
4. **P2.3** — UI: botões de seção reais + habilitar/desabilitar por dados.
5. **P2.4** — INTRO/ENDING/BREAK (fluxo completo e retorno/stop).
6. **P2.5** — (opcional) BPM do STS.
7. **P2.6** — Atualizar **SKILL** + `docs` e rodar CTest.

---

## 8. Riscos e cuidados
- **Sobrescrita de `KorgStyleModel.cpp` por processo externo** (já ocorreu): **não** rodar outro writer nesse arquivo; o teste (8 trilhas/tempo==0) é o guarda. Se voltar a “0 trilhas”, foi sobrescrito.
- **Sem transposição/NTT**: Opção A travada (teclado faz).
- **Sem áudio/SysEx** no app.
- **Projeto de referência:** `arranjador-pro/src/core/KorgStyleModel.cpp` (`buildStyleTracksForCv`, `parseStyleByIndex`) para o mapeamento Elemento/CV; **portar só o necessário** (sem CASM/ChordTable/NTT).
- **Fixtures:** `sf2/OriginalJan2025.SET/STYLE/*.STY` (Ballada 1 = FAVORITE01, estilo 0). Outros estilos podem ter FILL/ENDING.

---

## 9. Critérios de aceite (Fase 2)
- [ ] `elements` com 15 slots; somente os presentes `hasData`.
- [ ] Cada CV materializa **8 trilhas nomeadas** com MSB/LSB/PC.
- [ ] Trocas de seção (VAR/FILL/INTRO/BREAK/ENDING) ocorrem **na virada do compasso**, sem travar e **sem transpor**.
- [ ] Bank/PC do CV enviado **antes** das notas.
- [ ] ACCOMP OFF = **só Drums**.
- [ ] Sem ritmo selecionado → controles desabilitados.
- [ ] **CTest 100%** e **sem sobrescrita** do `KorgStyleModel.cpp`.
