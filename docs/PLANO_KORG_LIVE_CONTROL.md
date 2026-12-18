# PLANO — KORG como MÓDULO SONORO do Prosound-wk (App = o arranjador completo)

> Repositório: **Prosound-wk** (`C:\Users\Robson\source\Prosound-wk`)
> Referência de motor/estrutura: `C:\Users\Robson\source\arranjador-pro` (somente como referência — **não** copiar código cego ou misturar repositórios).
> Revisão: 2026-12-17 — **corrige a versão anterior** (que modelava errado um “app remoto do Korg”).

---

## 1. Arquitetura decidida (o que ficou claro)

```
 ┌─────────────┐  MIDI OUT (notas, CC, PC, All Notes Off)   ┌─────────────────────┐
 │  Prosound-  │ ─────────────────────────────────────────► │  KORG (Pa300/700/   │
 │  wk         │   canais do ESTILO:                        │   900/1000/4X …)    │
 │  (ARRANGER) │   8=BASS · 9=DRUM · 10=PERC · 11..15=ACC1-5│  = módulo sonoro    │
 │             │                                            │  (kits/instrumentos │
 │  parser STY │  = cria o "Performance" completo:          │   do estilo, mix)   │
 │  NTT/CV/moror│  notas, dinâmica, volumes                  └─────────┬───────────┘
 └─────┬───────┘ ┌─────────────── MIDI IN (opcional) ◄───────────────────┘
       │         │  Chord Channel do Korg (texto do acorde) — exibição
       │         │  Notas do teclado → detector de acorde → NTT/transport
       ▼
  [ UI: teclado-like panel: INTRO/VAR/FILL/ENDING/START/STOP/… ]
```

1. **O app É o arranjador** (o motor já existente: parser STY → CV/NTT → `KorgMidiStylePlayer`).
2. **O Korg é o módulo de som**: toca as notas que o app manda, usando os timbres do PRÓPRIO Korg. Prosound-wk **não** abre o próprio synth (FluidSynth/etc. só para LAB/simulação de áudio, se aplicável) para o ritmo Korg — a intenção é soar como o teclado conectado.
3. **Toda a "UI de botões" do Korg existe no app** (que é o “painel de controle”): todos os comandos reais de ritmo estão/foram implementados no motor e nos botões.
4. O **Korg não manda** os comandos dos botões dele por MIDI (ver §7). A interação é sempre: música toca no teclado Korg → app lê acordes (MIDI IN) → app toca o arranjo → app envia para o Korg.
5. **Modo duplo** continua possível (LIVE/LAB / **Arranger interno vs Arranger remoto**), mas o **objetivo principal é o modo interno**; o remoto vira opcional, só se fizer sentido depois.

O que o usuário toca no teclado Korg **não é transposto para o app** — o app envia o acompanhamento já transposto/processado; o teclado Korg soa direto (saída física do próprio instrumento).

---

## 2. Mapeamento real do `.STY` (medição sobre o FAVORITE01.STY / Ballada 1)

```
Drum  ch=9  BK=120/64 88 PC=96
Perc  ch=10 BK=121/65 121 PC=121
Bass  ch=8  BK=121/64 112 PC=112
Acc1  ch=11 BK=121/64 118
Acc2  ch=12 BK=121/64 118
Acc3  ch=13 BK=121/64 119
Acc4  ch=14 BK=121/6  89
Acc5  ch=15 BK=121/64 113
BPM = 0 (usa 120 interno) · 15 elementos · 2–6 CVs por elemento
```

Esses canais **são o que o Korg deve escutar** na sua MIDI IN (Global → MIDI → MIDI IN Channels): Bass=8, Drum=9, Percussion=10, Acc1..5=11..15 — ou remapeados no app se o Korg configurar diferente.

---

## 3. Estado atual (mermaid rápido)

| Bloco | Status hoje |
|---|---|
| Parser `.STY` (KORF/OC31, TOC, XRef, ChordTable, NTT, CV) | ✅ feito (P2.1+) |
| Motor de tick 384ppqn, FX/troca de seção, ACCOMP OFF=só ch9 | ✅ feito (P2.2–P2.4) |
| INTRO/FILL/BREAK/ENDING (armar com player parado, retorno ao MAIN) | ✅ feito |
| CV por acorde (ChordTable) + transposição NTT | ✅ feito |
| Detecção de acorde a partir do teclado (MIDI IN) | ✅ feito (chord recognizer + SYNC START) |
| Telemetria no LCD (`Bar/Beat/Var`) | ✅ feito |
| Comandos **reais** Korg: Start/Stop, SYNC START, INTRO, FILL, BREAK, ENDING, VARIAÇÕES, AUTO FILL, ACCOMP | ✅ feito (engine + botões) |
| Comandos Korg **faltando** (ver §5) | ❌ elenco abaixo |
| Enviar para Korg: PC de estilo, seleção de **STS/KBD SET**, **Fade/Memory**, bank completo | ❌ não existe |
| **Reproduzir os sons do próprio Korg** (MIDI IN→OUT passthrough é irrelevante aqui) | ✅ o canal já é enviado no `MidiOutputManager` (sendProgramChange já existe no projeto) — o app hoje envia para o dispositivo selecionado |
| Sync de **fade-in/out** com volume no Korg (CC7/CC11) | ✅ não existe |
| **Mapeamento de canais configurável** (Pa8/10/9 x nosso 8/10/9) | ❌ não existe (hardcoded do arquivo) |
| **STS (Single Touch Settings)**: selecionar no Korg os sons do estilo via MIDI | ❌ não existe (Korg tem STS 1-4 por estilo; ver MIDI: Bank+PC 64-67) |
| **Seleção de estilo no Korg** via MIDI (Bank MSB/LSB + PC) | ❌ não existe (opcional; depende de como está salvo o estilo no Korg) |
| **Mixer** (volume/pan do estilo via CC7/CC10 por trilha) | ❌ não existe |
| **FADE IN / FADE OUT** (começar/terminar com fade de volume) | ❌ não existe |
| **TAP TEMPO / RESET (voltar ao compasso 1)** | ❌ não existe |
| **SYNC STOP** (PARAR ao soltar todas as teclas) | ❌ não existe (só SYNC START) |
| **MANUAL BASS** (acorde parado ⇒ baixo = fundamental; sem inversões?) / **BASS INVERSION** | ❌ não existe |
| **TEMPO LOCK** | ❌ não existe (trivial se o app só muda tempo por tap/spin/STS; "Lock" bloqueia mudanças implícitas de estilo) |
| **MEMORY** (guardar/recuperar config do arranjo) | ❌ não existe |
| **Style Change toggle** (alternar entre 2 estilos) | ❌ não existe (requer 2 estilos carregados no app ou no Korg) |
| **Notas simultâneas > sustained off (stuck notes)** em troca de seção rápida | ⚠️ existe risco (já há flush de ativas) — validar no hardware |
| **Korg Panel como controle do app** | ❌ não possível (ver §7) |

---

## 4. O que significa “KORG como módulo sonoro” na prática

Configuração do teclado (exemplo Pa700; ajuste por modelo):

1. `GLOBAL → MIDI → MIDI IN Channels`:
   `Bass → ch 8` · `Drum → ch 9` · `Percussion → ch 10` · `Acc1..5 → ch 11..15`
   *(opcional: ch 16 → Control, para comandos remotos — ver §6)*
2. **Parts "Bass/Drum/.../Acc1-5" do ARRANGER interno devem ficar mudas** (não deixe o arranger interno tocar): usar `Global → Style → Style Play Mode = OFF` ou `Local Control = OFF` nas partes de estilo — senão o teclado toca os sons junto com o app (duplicado). Opção: usar o **MUTE** das partes de estilo / chutar `Local Control = OFF`.
   → **ATENÇÃO:** no Pa isso se faz via `Global → Mode Preferences → Style → Local Control = Off` (afeta todas as partes de estilo) ou mutando cada parte; confirmar no manual do modelo.
3. Conectar: USB (MIDI over USB-B) do Pa ao PC, ou interface MIDI 5 pinos.
4. O app: selecionar porta de MIDI OUT = Pa; carregar o `.STY`, apertar START. O Korg toca os acompanhamentos.
5. Opcional: `GLOBAL → MIDI → UTILITY`: `MIDI IN = Pa` para **chord recognition no app via canal de acordes** (se enviarmos nada, o app usa seu próprio detectór — já implementado).

**Por que o Pa aceita isso?** Porque as partes de estilo são multitimbrais normais; recebem note-on/off e program change. O motor interno de arranjo não entra em ação se não recebe acordes (não é um "seqüenciador disparado" por MIDI externo por padrão).

> Verdade técnica importante: o Pa, ao receber `Program Change` num canal atribuído a uma part, **troca o som dessa part** na hora. É assim que nosso envio de PC por acorde/CV troca os timbres como se fosse um músico tocando diferentes vozes.

---

## 5. O que o programa precisa ter (lista de “comandos reais do KORG”)

### A. Já temos (não refazer)
- Transport: **START/STOP** (START começa/para; clique duplo não existe)
- **INTRO 1/2/3** · **VAR 1-4** · **FILL 1/2/3/4** · **BREAK** · **ENDING 1/2/3**
- **AUTO FILL** (com mapa VAR→FILL correspondente) · **SYNC START** (tecla/acorde inicia)
- **ACCOMP ON/OFF** (OFF = só drums, ch9)
- Comportamento **arma parado → toca no START**, retorno aos IVARs corretos, corte no compasso, FILL one-shot, ENDING para.
- Telemetria Bar/Beat/Var no LCD; BPM editável; BPM=0 → 120 interno.

### B. Falta implementar (ordenado por valor/risco)
| # | Recurso | O que fazer no app | Estimativa |
|---|---|---|---|
| B1 | **Volume por trilha / mixer de estilo** | `TrackConfig.expression` já é lido do STY (`KorgTrackConfig.expression`). Enviar CC7 (ou CC11) em cada mudança de trilha/elemento. UI: painel Mixer (ou mute/fade por trilha). | médio |
| B2 | **FADE IN / FADE OUT** | Ramp de CC7 em todos os canais do estilo + total (fade global). UI: botão Fade In (começa a tocar com volume subindo) e Fade Out (stop com queda). | médio |
| B3 | **PROGRAM CHANGE por CV/acorde** | Já existe (PC por CV) — garantir envio de **CC00/CC32** sempre antes, e reexibir no LCD. | baixo |
| B4 | **TAP TEMPO** | Botão; 4 batidas (ou numerador) → define BPM (min 32, max 300). | baixo |
| B5 | **RESET / "volta ao Compasso 1"** | Panic + `loopTick=0` + re-sincroniza LED. | baixo |
| B6 | **SYNC STOP** (soltar todas as teclas para) | Observador de note-off: contar notas ativas; quando só a "base" acaba e nenhum acorde sobrou → `stop()`. UI: toggle "SYNC STOP". | baixo/médio |
| B7 | **MANUAL BASS** | Forçar nota do baixo = fundamental do acorde detectado (NTT Bass = Root) mesmo quando não há acorde completo. | médio (NTT hook) |
| B8 | **BASS INVERSION** | Baixo sempre na posição mais baixa (ou aceita inversões conforme o acorde) — opção no menu de estilo. | baixo |
| B9 | **STS 1..4 via MIDI** | Enviar Bank+PC (PC 64–67) no canal Control (§6) para trocar o **som do Korg** (Single Touch Settings) — opcional e dependente do Korg ter STS configurados. | baixo |
| B10 | **MEMORY / STYLE CHANGE** | Salvar preset completo do estado (estilo, var, faders) num slot e trocar com um clique. Não é MIDI — é nosso preset próprio. | médio |
| B11 | **Tempo Lock** | Trava do tempo ao trocar estilo (não reseta o BPM ao carregar outro estilo). | baixo |
| B12 | **All Notes Off real (CC123) por canal de estilo** no STOP/seção switch | Hoje mandamos panic via `korgRouter_->panicActiveChannels()`; confirmar que CC123 é enviado por canal no Korg (não só notas). | baixo |
| B13 | **SYNC START com Intro armado → Var** | Já suportado pelo motor; testar no *hardware* real. | teste |
| B14 | **Meter/Compasso por elemento** (3/4 waltz etc.) | `KorgStyleElement.numerator` já usado? confirmar uso para a "virada" (propostas 6/8, 3/4) em elementos diferentes. | médio |
| B15 | **Cancelamento de ENDING** (voltar ao VAR antes do fim do END) | Já existe lógica de troca na virada; validar no hardware. | teste |

### C. Seleção de estilo no Korg (opcional / futuro)
- Enviar `CC00/CC32/PC` no canal Control para trocar o estilo carregado no Korg (tabela de bancos depende do modelo/pasta; ver Apêndice do manual Pa700/Pa4X).
- Porém: **o app já tem o estilo decodificado**, então tocar direto como módulo não precisa trocar o estilo do Korg — a via B1–B15 é suficiente.
  *Só faz sentido* se quisermos que o **Korg exiba/controle** o estilo internamente (ex.: usar a voz do Korg, mas com o arranger dele) — isso é o "modo A" (remoto), documentado como opção, não o caminho principal.

---

## 6. Conexão física e MIDI (passo-a-passo)

1. Encaixe USB no Pa (to end computer) ou cabo MIDI 5-pin (5-pin do Pa → interface MIDI USB no PC).
2. No app: **Settings → MIDI Output** → seleciona a porta do Pa.
3. **Global → MIDI → MIDI IN Channels** no Korg: atribuir `Bass=8, Drum=9, Percussion=10, Acc1=11… Acc5=15` (ou remapear no app).
4. `Global → MIDI → MIDI IN Channels`: opcional — `Chord=5` (se quiser que o Korg mande o texto do acorde), `Control=16` (se quiser escutar comandos remotos / enviar futuros comandos).
5. Se o Korg **não for tocar junto** com o seu arranjo: `Global → Mode Preferences → Style → Local Control = Off` (evita duplicação/double).
6. (Opcional, USB-MIDI Kyorg Korg) `Global > MIDI > USB Device → Enable` e, no PC, driver KORG USB-MIDI.

**Teste de verificação rápida:** abrir o app, carregar Ballada 1, apertar START. Sem tocar em nada no teclado, o Pa deve tocar o ritmo. Se só se ouvir o "click"/metrônomo ou nada → canal errado ou partes com "Off".

---

## 7. Limitações e fatos duros

1. **O Pa NÃO transmite os botões de estilo** (INTRO/FILL/START etc.) via MIDI. O app é o painel; o Korg é o módulo. Não existe "ler os botões do Pa para o app".
2. **Não existe "relógio"/"compasso atual" pelo MIDI** a partir do Korg. Se o Korg estiver no modo "módulo" (modo B), não há como saber "onde está o compasso" pelo Korg; a telemetria Bar/Beat no LCD vem do nosso motor (já implementado).
3. **SYNC de referência**: não há como o app "pedir que o Korg comece no compasso N" — o Korg sempre começa no início do estilo quando recebe MIDI.
4. **Banks de voz diferem por modelo/Pa** (Pa300 ≠ Pa700 ≠ Pa900/Pa4X). Um `.STY` do Pa4X em um Pa700 pode soar diferente (ou sem som); a solução definitiva é o banco inteiro do Korg (ROM) ser suficientemente compatível ou o app manter um mapeamento de "voz ideal" por estilo. Isso é assunto para a fase seguinte (tabelas de correção / oracle de voz).
   - **Interim:** no modo atual, o usuário ajusta "cada trilha no Korg" manualmente se quiser sons diferentes (Pa salva no estilo).
5. **SysEx** apenas para seleção de estilo/SongBook/SetUp (não necessário p/ o arranjo).
6. **Panic/Reset** ao trocar de modo (Live→Lab) e ao fechar o app: enviar `CC123` em todos os canais 8–15 (e notas 0–127 OFF) — já há `panicActiveChannels`.

---

## 8. Fases de implementação

**Fase 1 — Solo Korg, sem tocar no motor (hoje)**
- Confirmar canais reais (Drum 9 / Perc 10 / Bass 8 / Acc 11-15) com o FAVORITE01 real (já feito).
- Teste em hardware: MIDI IN assignments no Korg + tocar o app → Korg. (Papel/checklist §6.)
- Documentar no `docs/PLANO_KORG_LIVE_CONTROL.md` (este) e no README (seção "Usar com Korg").

**Fase 2 — Mixer de estilo (B1)**
- Ler `expression` por track → enviar `CC7` na mudança de trilha (e na troca de CV).
- Opcional: CC11 (Expression) se disponível em vez de CC7; decidir por testes.
- UI mínima: "Mixer do Estilo" (mute + volume por trilha, só no modo Korg Live).

**Fase 3 — Fade in/out + Reset + Tap Tempo (B2,B4,B5)**
- Fade: ramp de CC7 em todos os canais via `QTimer` (UI thread) + agendamento no player (enviar "comando" de fade com destino no início da seção).
- Reset = stop+panic+barreira de 1 compasso (arm). Tap = calcular BPM a partir das batidas.

**Fase 4 — SYNC STOP + MANUAL BASS/BASS INVERSION (B6–B8)**
- SYNC STOP: observador de notas do teclado (já existe `noteOnReceived/noteOffReceived`); quando todas as notas do acorde são soltas **e** player está tocando → `stop()`. Toggle na barra.
- Manual Bass na NTT: nosso `transposeKorgNote` já tem ramo de baixo; adicionar modo "forçar fundamental" (usa root do acorde) e "bass inversion" (segue a inversão do acorde: baixo = nota mais grave).
- UI: botões toggláveis (como ACCOMP).

**Fase 5 — STS/Bank select (B9/B10/B11)** (opcional, se o Korg aceitar e se o usuário quiser)
- Seleção de **STS 1–4** via `CC00/CC32 + PC 64..67` (muda timbres do Korg num toque).
- **Style Change** (trocar estilo via PC), **Tempo Lock** (não aplicar `setBpm` quando o arquivo carregado tem BPM diferente do atual), **Memory** (salvar/restaurar snapshot do arranjo do app — não envolve MIDI).
- **Style selection** do Korg: somente com tabela de banco editável (`docs` vira configuração do usuário).

**Fase 6 — Padronização visual (UI) dos controles Korg (layout)** — DONE (2026-12-18)
> Diagnóstico: os controles novos (SYNC STOP, BASS INV, MAN BASS, STS 1..4, TEMPO LOCK, MEMORY, STYLE CHG) foram
> criados como `QPushButton` "crus" dentro do card GENERAL (VALUE/OCT-TR/BALANCE/MASTER) e ficaram **fora do padrão**
> do sistema — que é o botão da barra inferior (`RhythmStrip::makeStripButton`): label acima (`hwStripLabel`) +
> botão escuro (`hwStripBtn`) com **LED** (`hwLed`, `ledRole`, `ledOn`). Além disso espremeram o card GENERAL.

1. **Extrair um componente reutilizável** `ui/widgets/HwStripButton.{hpp,cpp}` a partir da fábrica do `RhythmStrip`:
   - label (`hwStripLabel`) + `QPushButton` (`hwStripBtn`) + `QFrame` LED (`hwLed`, `ledRole`, `ledOn`);
   - modos: **Toggle** (LED aceso quando checked) e **Momentary** (LED aceso enquanto pressionado);
   - estado `setAvailable(bool)` (desabilita + LED cinza), equivalente ao `refreshSectionVisuals` do strip;
   - **mesmos objectNames/props** do strip → herda o QSS existente (`assets/styles/prosound_dark.qss`: `hwStripLabel`, `hwStripBtn`, `hwLed[ledOn][ledRole]`);
   - o objectName de teste fica no `QPushButton` interno (`auxSyncStopBtn`, `auxBassInvBtn`, `auxManualBassBtn`, `auxSts1..4Btn`, `auxTempoLockBtn`, `auxMemoryBtn`, `auxStyleChangeBtn`) → E2E 4e/4f continuam passando.
2. **PadsAuxPanel**: recriar os controles Korg com esse componente num **card dedicado "KORG CONTROLS"** (`QFrame#panelCard` + `QLabel#auxTitle`), em 3 linhas (mesma altura/led do strip; versão compacta ~28-34px):
   - linha 1 (toggles, cor amber/verde): **SYNC STOP · BASS INV · MAN BASS**
   - linha 2 (momentary, cor sky): **STS 1 · STS 2 · STS 3 · STS 4**
   - linha 3: **TEMPO LOCK (toggle) · MEMORY (toggle) · STYLE CHG (momentary)**
   - devolver espaço ao card GENERAL (VALUE/OCT-TR/BALANCE/MASTER) — no print ele ficou sem título e espremido.
3. **Opcional (performance)**: mover **SYNC STOP** para a barra inferior, ao lado do **SYNC START** (toggle de performance; o resto continua no card).
4. **Critérios de aceite**: paridade visual com a barra inferior (mesmo label/LED/altura), nenhum `QPushButton` sem LED nos controles novos, card GENERAL restaurado, screenshot 1366x768 sem sobreposição, E2E 4e/4f + CTest 23/23 verdes (Release e Debug).

**Fase 8 — Registration Memory / unificar os dois `MEMORY`** — DONE (2026-12-18)
- Situacao: existem **dois botoes `MEMORY`** na tela:
  1. `RegistrationBar` (barra sob o LCD: `BANK | MEMORY | 1..10 | FREEZE`): **UI-only, sem backend** (o botao MEMORY e descartado em `RegistrationBar.cpp`); e uma Registration Memory (bancos/slots) que nunca foi implementada.
  2. `KORG CONTROLS` (card do PadsAuxPanel): toggle **MEMORY** implementado na Fase 5 — snapshot local (`KorgMemorySnapshot` no `MainWindow`: ligar guarda BPM, volumes/mute/solo do MIDI 16, BASS INV, MAN BASS, SYNC STOP, TEMPO LOCK, AUTO FILL e variacao; desligar restaura).
- Proposta: implementar de verdade a **Registration Memory** na `RegistrationBar` (bancos 1..10 -> JSON em config; `MEMORY` arma o modo de gravacao; clicar slot 1..10 grava se armado else restaura; `FREEZE` trava os campos) usando `KorgMemorySnapshot` como payload; e **renomear** o toggle do card para **SNAPSHOT** (ou remove-lo, se for redundante). Ate decidir: o `MEMORY` do card e o unico funcional.

Implementado em 2026-12-18:
- Toggle do card KORG CONTROLS renomeado para **SNAPSHOT** (`PadsAuxPanel::snapshotToggled` / `snapshotButton()`).
- `RegistrationBar` ganhou sinais/accessors (`memoryToggled`, `freezeToggled`, `slotTriggered(0..9)`, `bankChanged(0..9)`, `saveRequested`, `memoryButton()`, `freezeButton()`, `slotButton(i)`, `setMemoryArmed/setFreeze/selectSlot`); dialogo BANK seleciona banco (10) e `Salvar` persiste (`Renomear/Excluir` desabilitados).
- Backend no `MainWindow`: `regMemory_[10 bancos][10 slots]` (`KorgMemorySnapshot`); **MEMORY** armado → clicar slot grava e desarma; desarmado → slot restaura; **FREEZE** ON → recall nao altera BPM nem mixer (volumes/mute/solo); persistencia `registrations.json` em `QStandardPaths::AppDataLocation` (`loadRegistrations`/`saveRegistrations`).
- Testes: E2E 4f (SNAPSHOT) e novo 4g (MEMORY arma → slot 1 grava/desarma → recall restaura BPM → FREEZE mantem BPM). CTest 23/23 Release e Debug.

**Fase 9 — Registration Memory com RITMO + VOZES e FREEZE como no YAMAHA** — DONE (2026-12-18)
- O slot agora guarda tambem o **ritmo** (`stylePath`/`styleIndex`) e as **vozes UP1/UP2/UP3/LOWER** (`kind`: 1=hardware KORG Bank+PC, 2=library SF2; msb/lsb/program, name, volume, mute, solo, octave), persistidos em `registrations.json`.
- **FREEZE OFF** → recall completo: recarrega o `.STY` do slot (se existir e diferente), BPM, mixer (volumes/mute/solo), toggles, variacao e **as 4 vozes**.
- **FREEZE ON** → recall aplica **somente o grupo VOICE** (as 4 camadas: som + volume/mute/solo/octave); ritmo, BPM, mixer, toggles e variacao ficam intactos (equivale ao Yamaha com "tudo congelado, exceto Voice").
- Captura de voz: `voiceIdentity_[4]` atualizado nos dois caminhos de selecao (PresetPickerDialog e SoundBrowser); getters de voz no `KorgMidiRouter` (`voiceVolume/Muted/Soloed/Octave`); `MixerPanel` ganhou `setVoiceVolume/Mute/Solo`.
- Testes: E2E 4h (slot grava voz+ritmo; FREEZE ON -> so voz; FREEZE OFF -> voz+BPM; `registrations.json` contem o `stylePath`). CTest 23/23 Release e Debug.
- Hook de automacao: `MainWindow::automationSetVoice(layer, msb, lsb, program, name)` / `automationVoiceName(layer)`.

**Fase 10 — Knobs redondos BALANCE / MASTER (RoundKnob) + backend (KORG Pa)** — DONE (2026-12-18)
- Semantica KORG (manual Pa700/Pa4X): **MASTER VOLUME** = volume geral do instrumento; **BALANCE** = balanco entre Acompanhamento (**Style**) e Teclado (**Keyboard Set**), centro = igual (pode ser reprogramado em Global > Controllers > Hand para "Accompaniment Volume only").
- UI: novo widget `ui/widgets/RoundKnob` (QDial com pintura propria: trilho escuro + arco ativo + ticks + ponteiro) usado nos 3: VALUE (30..300), BALANCE (-64..64, centro 0, botao C), MASTER (0..127, label em %). Substituem o QSlider `balanceSlider` e o `ChannelStrip("MASTER")` (que eram UI-only). Accessors `valueDial()/balanceDial()/masterDial()`; sinais `balanceChanged(int)`, `masterVolumeChanged(int)`.
- Backend: `KorgMidiStylePlayer::setMasterGainPermille` / `setStyleBalanceGainPermille` (multiplicam `scaledTrackVolume`: base x fade x master x style; reenviam CC7 das trilhas ativas). `KorgMidiRouter::setMasterGainPermille` / `setKeyboardBalanceGainPermille` (multiplicam `effectiveVoiceVolume`; `applyLayerVolumes`). `balanceChanged`: >0 (KBD) -> styleGain = (64-val)/64; <0 (STYLE) -> kbdGain = (64+val)/64; 0 = 1000/1000. `masterVolumeChanged`: permille = round(val*1000/127).
- Testes: `KorgMidiStylePlayerTests` bloco 13 (master 50% -> CC7 50; style 20% -> 20; master 0 -> 0) e E2E 4i (master 0 -> CC7 0; master 127 -> CC7 > 0; balance +64 -> STYLE atenuado CC7 0). CTest 23/23 Release e Debug.
- **Layout escolhido: Opcao A (linha unica)** (mockups em `docs/ui_mockups/`): `VALUE(52) + label BPM` · `OCT/TR 2x3` · `BALANCE(52) + botao C no titulo` · `MASTER(52) + label %`, tudo numa linha; card GENERAL sem `addStretch` interno (hug content) e `auxCol` com stretch antes do KORG CONTROLS. `RoundKnob` ajustado (knob maior ~0.62 do arco, anel 4px, ticks discretos); QSS: `QLabel#bpmValueLabel` (cyan) e `QLabel#masterLabel` (cor primaria).
- Fora do escopo: BALANCE/MASTER nao entram no slot de Registration Memory; modo alternativo "Accompaniment Volume only" do BALANCE nao implementado.

**Fase 11 — VALUE contextual (estilo KORG) + alvo no MIXER** — DONE (2026-12-18)
- KORG: VALUE e um **encoder de contexto** ("selecione o campo, depois gire"); TEMPO so muda quando o campo Tempo e o focado (botoes TEMPO dedicados sao outro controle).
- `PadsAuxPanel::ValueTarget { None, Bpm, Balance, Master, Octave, Transpose, MixerChannel }` (`valueTarget()`, `setValueTarget()`, `valueDialValue`, `valueTargetName()`, sinais `valueTargetChanged`, `mixerValueChanged`).
- Default **None** -> `valueDial_` **desabilitado** (nao mexe em BPM sem selecionar). Clique no label (`BPM 120`, `CENTER (0)`, `100%`, `OCT: 0`, `TR: 0`) ou no dial `balanceDial_/masterDial_` seleciona o alvo (highlight `valueFocus=true` via QSS). Giro do VALUE aplica no alvo (faixa/passo de cada um), sincroniza o controle do alvo nos dois sentidos (VALUE <-> balanceDial_/masterDial_/labels) e emite o mesmo sinal de cada parametro (`bpmChanged/balanceChanged/masterVolumeChanged/octaveChanged/transposeChanged`).
- MIXER: `ChannelStrip::focusRequested` (sliderPressed do fader) -> `MixerPanel::midiChannelFocused(ch)`; `MixerPanel::nudgeMidiChannelVolume(ch, v)` (set fader + emite `midiChannelVolumeChanged` como o usuario) e `midiChannelFader(ch)`. MainWindow: foco no fader -> VALUE target `MixerChannel` (0..127) com valor atual; giro -> `nudgeMidiChannelVolume`; fader movido -> VALUE acompanha.
- **Escopo corrigido (KORG):** `ValueTarget = { None, Bpm, MixerChannel }` apenas — VALUE edita so campos da TELA (Tempo no LCD + **fader virtual do MIXER**, equivalente ao slider virtual da pagina de Mixer do Pa) e rolagem de listas (futuro). **BALANCE / MASTER / OCT / TR sao controles fisicos independentes**: sem clique/como alvo, sem highlight, sem sincronizacao com o VALUE; o `balanceDial_`/`masterDial_`/botoes OCT/TR funcionam so por si. E2E 4j valida a independencia (clicar/girar BALANCE/MASTER nao altera alvo nem o VALUE).
- **Sem label sob o VALUE (2026-12-18):** o dial VALUE nao tem nome/valor fixo (como no KORG); o campo **BPM fica no LCD** (`lcdBpmSpin`): clicar nele emite `LcdPanel::bpmFieldClicked` -> `ValueTarget::Bpm` e destaca o campo (`setBpmFieldFocused`, QSS `QSpinBox#lcdBpmSpin[valueFocus=true]`). Removido o antigo `bpmLabel_` ("BPM 120") de baixo do dial.
- Testes: E2E 4j (alvo None + dial desabilitado; clique no BPM do LCD -> VALUE 150 muda BPM; clique BALANCE -> VALUE 40 move balanceDial/label; clique OCT -> VALUE 2; clique no fader CH 9 -> VALUE 64 muda volume do canal). CTest 23/23 Release e Debug.

**Fase 7 — Polimento**
- Testes E2E (tempo real com loopback MIDI virtual — loop MIDI); validação no hardware; atualizar skill `korg-style-engine-roadmap` e o README.

---

## 9. Perguntas em aberto (precisamos do usuário)

1. **Modelo/firmware exato do Korg** (Pa700? Pa4X? Outro)? (Define tabela de bank select de STS/estilo e nomes de menus.)
2. **Quer misturar teclado + app simultaneamente?** (usuário fechando acorde no teclado, acomp no app, ambos ouvindo pelo Korg) — se sim, confirmar "Local Control = Off" nas partes do Korg; se não, extornar com "Local Control = On".
3. **O usuário quer o LCD mostrar o acorde detectado** (via nosso reconhecimento ou via Chord channel do Korg)?
4. **Quanto tempo / quais fases** (Fases 1–3 primeiro?)

---

## 10. Progresso (sessao 2026-12-17)

### Fase 1 (documentacao/hardware) — DONE
- `docs/PA700_SETUP.md` criado: ligacao USB/MIDI, MIDI IN Channels do Pa700 (Bass=8, Drum=9, Perc=10, Acc1..5=11..15), Local/arranger OFF, teste de 5 minutos.
- Nada no Pa700 e automatico; o usuario faz as atribuicoes uma unica vez.

### Fase 2 (Mixer) — PARCIAL (core pronto)
- `KorgStyleModel`: `KorgStyleTrackData.expression` lido do TrackConfig do arquivo.
- `KorgMidiStylePlayer`: envia **CC7** por trilha ao (re)montar a secao (junto com Bank/PC), API publica:
  - `setTrackMute(trackId 0..7, bool muted)` — envia CC7=0/RESTORE imediatamente,
  - `setTrackVolume(trackId, 0..127 | -1 auto)` — override persistente.
- UI: **reaproveita o MIXER MIDI 16** (MixerPanel) em vez de um bloco novo: CH 9..16 (canais 8..15) controlam as trilhas Korg via `setTrackVolumeByChannel` / `setTrackMuteByChannel` (fader, M, S com logica de solo, nomes Drums/Perc/Bass/Acc1..5 ao carregar o .STY). O bloco STYLE MIX do PadsAuxPanel foi REMOVIDO.
- Testado: `KorgMidiStylePlayerTests` (novo bloco 10) — CC7 por trilha do arquivo, mute->0, restore, override e retorno ao estilo.
- Falta da Fase 2: faders de volume (so mute por enquanto); opcao CC11 (Expression) no lugar de CC7.

### Fase 6 (UI/Layout) — DONE (2026-12-18)
- Criado o componente reutilizavel `ui/widgets/HwStripButton` (label `hwStripLabel` + `hwStripBtn` + LED `hwLed`; modos Toggle/Momentary; `setAvailable`; `setChecked` sem sinais) — o mesmo padrao da barra inferior. O `RhythmStrip::makeStripButton` agora usa esse componente.
- **SYNC STOP** movido para a barra inferior, ao lado do **SYNC START** (`RhythmStrip::syncStopToggled` / `syncStopButton()`); removido do PadsAuxPanel.
- PadsAuxPanel: os `QPushButton` crus do card GENERAL foram removidos; novo card **"KORG CONTROLS"** (`panelCard` + `auxTitle`) com 2 linhas em `HwStripButton`: (1) BASS INV · MAN BASS · TEMPO LOCK · MEMORY (toggles); (2) STS 1..4 · STYLE CHG (momentary).
- Testes E2E 4e/4f usam os accessors (`strip->syncStopButton()`, `pads->bassInvButton()`, `stsButton()`, etc.). CTest 23/23 Release e Debug.

### (diagnostico original da Fase 6, mantido para referencia)
- Diagnostico: SYNC STOP / BASS INV / MAN BASS / STS 1..4 / TEMPO LOCK / MEMORY / STYLE CHG estao em QPushButton crus no card GENERAL (fora do padrao `hwStripBtn`/`hwLed` da barra inferior) e espremeram o card.
- Proposta: extrair `HwStripButton` (label + `hwStripBtn` + LED; toggle/momentary), recriar os controles num card "KORG CONTROLS" em 3 linhas com o padrao do strip; opcional mover SYNC STOP para junto do SYNC START; criterios: paridade visual + card GENERAL restaurado + E2E 4e/4f + CTest 23/23.

### Fase 3 (FADE IN/OUT, TAP TEMPO/RESET) — DONE
- Player: `armFadeIn(ms)` / `startFadeOut(ms)` / `cancelFade()` (rampa de CC7 via `fadeGainPermille_`), `resetToBarStart()` (volta ao compasso 1), `scaledTrackVolume()` (volume x gain do fade).
- RhythmStrip: novos botoes **FADE** e **TAP/RESET** (sinais `fadeRequested` / `tapResetRequested`).
- MainWindow: FADE = Fade-Out tocando (para ao terminar) / Fade-In parado (inicia subindo o volume); TAP/RESET = reset ao compasso 1 tocando, ou TAP TEMPO parado (2+ batidas => BPM 32..300 no LCD/player); START/STOP desmarca sozinho quando o player para sozinho (ENDING/FADE OUT).
- Faders CH 9..16 do MIXER MIDI 16 sincronizados com os volumes do estilo (`TrackConfig.expression`) ao carregar o .STY.
- Testes: `KorgMidiStylePlayerTests` bloco 11 (fade-in 0->100, fade-out para+panic, reset barra 2->1); `P2_3E2ETests` cenario 4d (FADE OUT desmarca START/STOP, TAP ~150 BPM, FADE IN inicia). CTest 23/23 Release e Debug.

### Fase 4 (SYNC STOP, BASS INVERSION, MANUAL BASS) — DONE
- Player: `setBassInversion(bool)` (OFF=baixo pela fundamental/root; ON=baixo pela nota mais grave/bass do acorde) e `setManualBassEnabled(bool)` (silencia a trilha Bass do estilo e toca uma nota manual no canal do Bass: 48 + pc, seguindo root/bass conforme BASS INVERSION). Libs de notas ativas/flush do canal mantidas.
- MainWindow: SYNC STOP (toggle no PadsAuxPanel) — rastreia notas seguradas do MIDI IN (`kbdNotesHeld_[128]`); ao soltar a ultima tecla com o player tocando, desmarca/para o START/STOP. Toggles BASS INV / MAN BASS no PadsAuxPanel (objectNames auxBassInvBtn / auxManualBassBtn / auxSyncStopBtn).
- Testes: `KorgMidiStylePlayerTests` bloco 12 (inversion ON/OFF, manual bass on/off e volta da linha do estilo); `P2_3E2ETests` cenario 4e (SYNC STOP para ao soltar a tecla + toggles). CTest 23/23 Release e Debug.

### Fase 5 (STS 1..4, TEMPO LOCK, STYLE CHANGE, MEMORY) — DONE
- PadsAuxPanel: botoes STS 1..4 (enviam PC 64..67 no Control channel), toggles TEMPO LOCK e MEMORY, botao STYLE CHG.
- MainWindow:
  - `sendKorgControlProgram(pc, label)` — no LIVE envia `sendProgramChange(korgControlChannel_, pc)`; em simulacao loga `SIM CTRL PC=..`. Canal Control default = MIDI 1 (0-based 0); os canais 9..16 sao das trilhas do estilo (PA700_SETUP secao 7). Config do canal ainda nao tem UI (constante/member).
  - TEMPO LOCK: loadKorgStyleFile mantem o BPM atual quando o lock esta ON.
  - STYLE CHANGE: guarda o path/index do estilo atual; o botao alterna atual <-> anterior.
  - MEMORY: ligar guarda snapshot (BPM, volumes/mute/solo do MIDI 16, BASS INV, MAN BASS, SYNC STOP, TEMPO LOCK, AUTO FILL, variacao); desligar restaura (MixerPanel ganhou getter/setter de volume e setters de mute/solo; ChannelStrip ganhou volume()/setMuted/setSoloed; LcdPanel ganhou bpmValue()).
- Testes: P2_3E2ETests cenario 4f (STS 1/4 no log `SIM CTRL PC=64/67`, TEMPO LOCK mantem BPM 300 ao recarregar, MEMORY restaura BPM salvo). CTest 23/23 Release e Debug.
- Deixado para Fase 6: selecao de estilo no Korg via Bank+PC (tabela de bancos por modelo) e UI de configuracao do canal Control; validacao no Pa700.
