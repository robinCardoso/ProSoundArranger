# Plano de Completude — Motor de Ritmos KORG (`.STY` / KORF)

**Data:** 2026-12-18  
**Referências:**
- Estado atual: `.agents/skills/korg-style-engine-roadmap/SKILL.md`
- Arquitetura Live/Módulo: `docs/PLANO_KORG_LIVE_CONTROL.md`
- Setup hardware: `docs/PA700_SETUP.md`
- Código-fonte: `src/core/KorgStyleModel.{hpp,cpp}`, `src/core/KorgMidiStylePlayer.{hpp,cpp}`, `src/core/ChordRecognizer.{hpp,cpp}`, `src/ui/MainWindow.cpp`

---

## 1. Diagnóstico Resumido (Onde estamos)

O motor atual já **carrega e executa ritmos `.STY` KORG** (parser KORF/OC31/OC32/OC20, 15 elementos, 1..6 CVs, 8 trilhas, `ChordTable`, Bank/PC, Mixer MIDI 16, `BASS INV`, `MAN BASS`, `SYNC START/STOP`, `AUTO FILL`, `FADE`, `TAP/RESET`, `STS 1..4`, `SNAPSHOT` e `RegistrationBar`).

Porém, **ainda não garante fidelidade em 100% de qualquer `.STY` KORG** nem foi validado em hardware físico pelas seguintes lacunas:
1. Detector de acordes lê **todas** as notas do MIDI IN (sem zona de split/lower).
2. BPM do bloco `StylePerformances` não é lido (ritmos sem meta `0x51` caem em 120 interno).
3. NTT assume `sourceRoot = C` e não cobre NTT tipos 2–7 nem **RTR (Retrigger Rule)**.
4. **Guitar Mode (KORG Pa Guitar Mode 2)** e **RX Noises** não são interpretados.
5. `korgControlChannel_` não tem tela de configuração (e falta seleção opcional de estilo no hardware).
6. Falta validação auditiva/MIDI no **Pa700 / Pa4X físico** (e, opcionalmente, áudio interno SF2 no PC sem Korg).

---

## 2. Fases de Implementação

### Fase KM.1 — Zona de Acordes (Split / Lower) no `korgChordRecognizer_`
- **Objetivo:** impedir que notas da mão direita (melodia/solo) alterem o acorde do acompanhamento.
- **Arquivos:** `src/ui/MainWindow.{hpp,cpp}`, `src/core/ChordRecognizer.{hpp,cpp}`.
- **Escopo:**
  - Filtrar `noteOnReceived` / `noteOffReceived` para o `korgChordRecognizer_` respeitando o ponto de split (`note <= splitPoint` quando o modo split estiver ativo).
  - Suportar seleção de modo de reconhecimento (`Split Lower` vs `Full Keyboard`), mantendo `Split Lower` como padrão em show.
  - Garantir que `noteOff` na zona de acorde continue alimentando `kbdNotesHeld_` para `SYNC STOP`.
- **Critério de aceite e testes:**
  - `MidiChordTests` + `P2_3E2ETests`: tocar nota acima do split não altera o acorde exibido no LCD nem a CV/NTT do `KorgMidiStylePlayer`; notas abaixo do split trocam o acorde normalmente.

### Fase KM.2 — BPM Real de `StylePerformances`
- **Objetivo:** ler o BPM nativo do estilo mesmo quando não há meta-evento MIDI `0x51` no stream.
- **Arquivos:** `src/core/KorgStyleModel.{hpp,cpp}`, `src/ui/MainWindow.cpp`.
- **Escopo:**
  - Mapear e decodificar o chunk `StylePerformances` (STS 1..4 / Performance inicial) no container KORF para extrair o BPM gravado do estilo.
  - **Regra de regressão:** preservar `tempoBpm == 0` no campo legado exigido pelo `KorgStyleModelTests` (ou expor `performanceBpm` separado e usar `effectiveBpm = tempoBpm > 0 ? tempoBpm : performanceBpm` no `MainWindow`/`Player`).
  - Opcional na mesma etapa: capturar programas/volumes iniciais dos STS 1..4 se presentes no chunk.
- **Critério de aceite e testes:**
  - `KorgStyleModelTests` continua 100% verde (8 trilhas + `tempoBpm == 0` preservado onde aplicável) e novo teste valida leitura de BPM real em fixture `.STY`.

### Fase KM.3 — `sourceRoot` Real, NTT Completo e RTR (Retrigger Rule)
- **Objetivo:** garantir transposição musical fiel em ritmos gravados em qualquer tonalidade e com qualquer tabela NTT do KORG Pa.
- **Arquivos:** `src/core/KorgStyleModel.{hpp,cpp}`, `src/core/KorgMidiStylePlayer.{hpp,cpp}`.
- **Escopo:**
  - **KM.3a (`sourceRoot`):** extrair `sourceRoot` e `sourceChordType` reais de cada CV / `StyleElementInfo` no `KorgStyleModel` (em vez de assumir `0 = C`).
  - **KM.3b (NTT completo):** implementar os modos NTT padrão KORG Pa (além de `Fixed` e adaptação simples): `Parallel`, `Melody`, `Bass` e tabelas de adaptação intervalar por `ChordQuality`.
  - **KM.3c (RTR — Retrigger Rule):** ao trocar de acorde enquanto uma nota da trilha está sustentada (`activeOut`), aplicar a regra da trilha:
    - *Stop* (envia Note-Off e aguarda próximo evento);
    - *Retrigger* (envia Note-Off da nota antiga e Note-On da nova nota transposta);
    - *Pitch / Legato* (quando aplicável).
- **Critério de aceite e testes:**
  - `KorgStyleModelTests` e `KorgMidiStylePlayerTests`: validar ritmos com `sourceRoot != C` (ex.: F, G, Am) e validar Note-Off/Note-On esperados na troca de acorde com nota sustentada.

### Fase KM.4 — Suporte a Guitar Mode (KORG Pa Guitar Mode 2) e RX Noises
- **Objetivo:** reproduzir corretamente trilhas de violão/guitarra programadas no padrão Guitar Mode da Korg.
- **Arquivos:** `src/core/KorgStyleModel.{hpp,cpp}`, `src/core/KorgMidiStylePlayer.{hpp,cpp}`.
- **Escopo:**
  - Identificar no `TrackConfig` / `MIDITrackMap` quando uma trilha (`Acc1..5`) está configurada como **Guitar Mode** (e parâmetros de capo/voicing).
  - Separar notas de **controle/strum/RX noise** (que não devem ser transpostas pelo NTT comum) das notas harmônicas de acorde, mapeando o voicing do acorde atual (`root`, `quality`, `bass`) para as cordas/trastes corretos antes de enviar MIDI Out.
- **Critério de aceite e testes:**
  - Fixture `.STY` com trilha Guitar Mode validada em `KorgMidiStylePlayerTests` (verificando que RX noises permanecem fixos e strums seguem o voicing do acorde).

### Fase KM.5 — UI de Configuração MIDI KORG + Seleção de Estilo no Hardware
- **Objetivo:** eliminar constantes fixas de canal e permitir integração bidirecional completa quando o usuário desejar.
- **Arquivos:** `src/ui/lcd/MenuView.{hpp,cpp}`, `src/ui/MainWindow.{hpp,cpp}`, `src/midi/KorgMidiRouter.{hpp,cpp}`.
- **Escopo:**
  - Adicionar em `MENU > Configurações` a seleção do **Control Channel** (`korgControlChannel_`, 1..16, impedindo colisão com canais 9..16 do estilo) e persistência em `ui_settings.json`.
  - Permitir visualização/remapeamento dos canais do estilo (`Bass`, `Drum`, `Perc`, `Acc1..5`) caso o teclado esteja configurado diferente do padrão Pa700 (`8, 9, 10, 11..15`).
  - *(Opcional)* Tabela de bancos por modelo (Pa700 / Pa4X / Pa1000) para enviar seleção de estilo via CC00/CC32+PC no Control Channel.
- **Critério de aceite e testes:**
  - `P2_3E2ETests` validando troca de canal Control na UI, bloqueio de canal ocupado e envio de `STS` no canal configurado.

### Fase KM.6 — Validação em Hardware Real (Pa700/Pa4X) e Áudio Interno Opcional
- **KM.6a — Validação no Teclado Físico (`docs/PA700_SETUP.md`):**
  1. Configurar no Pa700/Pa4X os canais MIDI IN (`Bass=8`, `Drum=9`, `Perc=10`, `Acc1..5=11..15`) e `Control = 1` (`Local Control = Off` ou modo módulo).
  2. Testar bateria de ritmos reais (Sertanejo, Ballada, Pop, Forró, estilos com Guitar Mode, estilos com `tempoBpm == 0` e compassos 3/4, 6/8, 4/4).
  3. Validar `START/STOP`, `FILL`, `INTRO`, `ENDING`, `SYNC START/STOP`, `STS 1..4`, `BASS INV`, `MAN BASS`, `Registration Memory` e medir latência/estabilidade contínua.
- **KM.6b — Áudio Interno no PC sem Korg (Opcional):**
  - Se desejado rodar ritmos KORG sem teclado conectado, adicionar uma ponte opcional do `KorgMidiStylePlayer` para `AudioEngine` / `SoundFontSource` (mapeando canais 8..15 para o SoundFont GM/GS carregado, com aviso de que os kits exclusivos KORG dependem do hardware).

---

## 3. Ordem Recomendada de Execução

1. **KM.1** (Zona de Acordes/Split) + **KM.2** (BPM `StylePerformances`) — impacto imediato na tocabilidade ao vivo e custo baixo.
2. **KM.6a** (Primeiro teste no Pa700 físico) — validar o que já existe no hardware real antes de ajustar algoritmos finos.
3. **KM.3** (`sourceRoot` + NTT + RTR) — resolve a maioria das diferenças harmônicas entre `.STY` variados.
4. **KM.4** (Guitar Mode + RX) — fecha a fidelidade em ritmos modernos com violão/guitarra KORG.
5. **KM.5** (UI de canais) e **KM.6b** (áudio interno opcional).
