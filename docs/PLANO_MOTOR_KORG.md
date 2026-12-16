# Plano — Motor KORG (rodar ritmos `.STY` no teclado via USB)

> **Objetivo:** mapear o estado atual do motor KORG do ProSound Arranger, dizer **se já dá para dar START** e listar, passo a passo, **o que falta implementar/corrigir** para reproduzir um ritmo KORG com **fidelidade total** enviando tudo ao **teclado KORG conectado por USB** (MIDI Out — o app **não** sintetiza áudio do ritmo; ele manda MIDI).
> Base: `src/core/KorgStyleModel.{hpp,cpp}`, `src/core/KorgMidiStylePlayer.{hpp,cpp}`, `src/core/SetStyleImporter.*`, `src/midi/KorgMidiRouter.*`, `src/midi/MidiOutputManager.*`, `src/ui/MainWindow.cpp`, `src/ui/widgets/RhythmStrip.*`.

---

## 1. Resposta direta: já posso dar START?

**Não com fidelidade.** Hoje o botão ▶ só faz o **relógio** andar e **não envia notas**:

- O parser do `.STY` é um **stub**: `KorgStyleBank::parseStyleByIndex()` (`KorgStyleModel.cpp`) devolvia um `KorgStyleDocument` **sem trilhas/eventos**. Ou seja, **nenhuma nota/CC/PC** era lida do arquivo.
- O player (`KorgMidiStylePlayer::runLoop`) percorre `doc.tracks` — como estava vazio, **não enviava nada**; só atualizava `currentBar/currentBeat`.
- O alvo de saída precisa estar em **ExternalKorgMidi** e a **porta conectada** — hoje o topo mostra **“KORG: Desconectado”**.

### 1.1 DESCOBERTA IMPORTANTE (2026-12-16) — o `.STY` KORG **não é SMF**
Ao implementar o parse real, verifiquei nos fixtures reais (`sf2/OriginalJan2025.SET/STYLE/FAVORITE01.STY`, `USER01.STY`):
- **NÃO existe `MThd` nem `MTrk`** no arquivo (busca binária: `MThd@-1`, `MTrk@-1`).
- O arquivo é um container **KORF proprietário**: `KORF` na TOC (22 entradas na FAVORITE01) e, depois da TOC, um **stream de eventos KORG compacto** (não-SMF), com offsets por entrada na TOC.
- **Consequência:** um parser SMF **não decodifica** ritmos KORG. O **P0 correto é portar o decoder proprietário** já provado no projeto irmão **`arranjador-pro`**: `src/core/KorgStyleModel.cpp` — funções `parseRawMidiEvents` (linha ~2028), `convertRawTrackToStyleTrack` (~2039), `parseStyleByIndex` (~893), `decompressOc31` (~556), `styleTocEntries` (~883). Ele devolve elementos/CVs/eventos a partir deste mesmo layout KORF.
- **Status (2026-12-16, atualizado):** **P0 PARCIAL AVANÇADO.** Implementado no `KorgStyleModel`: parse do container **KORF** (chunk `0x01`/`0x02 "KORF"`), **TOC v0/v1** (todas as entradas, alinhadas à **XRef/KBEG**), **decompressão OC31/OC32/OC20** e **decodificação do stream compacto de eventos Korg** (opcodes NoteOn/Off/CC/Aftertouch/PitchBend/Meta/DeltaTime). **Provado:** `KorgStyleModelTests` decodifica o `FAVORITE01.STY` → **58 trilhas / 1580 NoteOn / 12288 ticks**. **Pendente:** mapeamento **chave→Elemento/CV** (qual stream é Drum/Bass/Acc e por CV) — hoje a atribuição de canal é **heurística** (ordem do arquivo → 9/10/8/11..15); sem isso o ritmo **toca** (P1 envia as notas) mas com timbres/canais possivelmente trocados.


---

## 2. Estado atual (o que existe hoje)

| Área | O que já existe | Limitação atual |
|---|---|---|
| **Modelo** (`KorgStyleModel.hpp`) | `KorgBankTocEntry` (name/objectType/bank/pos), `KorgStyleSummary`, `KorgStyleMidiEvent{tick,status,data1,data2}`, `KorgStyleTrackData{channel,isDrumOrPerc,events}`, `KorgStyleDocument{tempo,numerator,denominator,lengthTicks,tracks}` | Modelo **mínimo**; 1 elemento só; **sem CV/ChordTable/NTT/CASM/Master track/velocity como campo** (velocity vai em `data2`) |
| **Parser** (`KorgStyleModel.cpp`) | `loadFromFile` acha “KORF” e lê a **TOC** (24B por entrada); `styleSummaries()` filtra `objectType==2` | `parseStyleByIndex` é **stub** (só tempo). Não lê elementos, trilhas, eventos, CASM |
| **Player** (`KorgMidiStylePlayer.cpp`) | Thread de clock (`steady_clock`), BPM atômico, `requestElement`, transposição **simples** (`transposeNoteForTrack`: bateria fixa, resto `+root`), bar/beat | Sem scheduler sample-accurate de verdade (loop por microssegundos), sem CV/fill/auto-fill/queue no compasso, sem NTT/limites/máscaras |
| **Importer/UI de import** (`SetStyleImporter`) | `scanSetDirectory`, importação p/ `imports/styles/user_<U>/slot_<S>/`, `meta.json` (`internalIndex`), nomes de categoria | Copia o `.STY` e guarda índice; **não** interpreta CASM/NTT |
| **Roteamento** (`KorgMidiRouter`) | Output Target `ExternalKorgMidi`, canais UP1..LOW=0..3, Style=8..15, split, voice mixer, SysEx Learn (`SysExActionMapping`), panic | O **style player não usa** o router para selecionar timbres do teclado (Bank/PC por trilha) |
| **Saída física** (`MidiOutputManager` + RtMidi) | `sendNoteOn/Off/CC/PC/PB/SysEx`, firewall (trust só p/ SysEx), Identity, audit log | Não há seleção de **Bank/MSB/LSB/PC por trilha do estilo** antes de tocar |
| **UI** (`RhythmStrip`, `LcdPanel`) | ▶/⏸/⏹, VAR A..D, mostra Bar/Beat/Var, “KORG: Desconectado”, LIVE | Sem INTRO/FILL/ENDING/BREAK, sem conexão/estado do teclado |

---

## 3. O que um motor de arranjador KORG precisa (fidelidade total)

### 3.1 Leitura do `.STY` (KORF / SMF + chunks)
1. **Container KORF**: ler a **TOC** (tipo 2 = Style; tipo 7 = STS/Performances) e **NÃO** misturar `StylePerformance` com `Style`.
2. **SMF interno** do estilo: `MThd` + **trilhas** com eventos. Separar o **Master MIDI Track** (tempo `0x51`, time signature `0x58`, marcadores de seção) das **8 trilhas de acompanhamento**.
3. **15 Style Elements** (bits/máscara): `VAR1..4`, `INTRO1..3`, `FILL1..4`, `BREAK`, `ENDING1..3` (IDs já existem em `KorgStyleElementId`). Cada elemento tem: **máscara de CVs com dados**, **compasso/tempo**, `cueMode`.
4. **8 trilhas** → canais (Korg Pa): **Bass=8(9º canal), Drum=9, Perc=10, Acc1..5=11..15** (mapa já usado no código). Cada trilha tem **Track Config**: `MSB/LSB/Program`, `expression`, **Key Range (low/high)**, **NTT**.
5. **Chord Table (24 entradas) + Chord Variations (CV, até 6 por VAR)**: o ritmo tem **CVs diferentes por qualidade de acorde**; a Chord Table mapeia acorde → CV.
6. **Master track de cada CV**: eventos de **Tempo/TimeSig**, Pitch Bend, CC, SysEx de setagem.
7. **CASM/Ctb2/Ctab** (Yamaha-style? na Korg é o bloco próprio): `NTR`/`NTT`/`RTR`, **Note Limit**, **ChordMute/NoteMute**, **HighKey**, e as regras de transposição por trilha.
8. **Velocity** das notas (já está em `data2` do NoteOn) e **duração** (NoteOn→NoteOff).
9. **STS (Single Touch Setting)** e **PAD 1..4** (arquivos `.PRF`/`.PAD` no `.SET`), se vamos trocar timbres/sons por seção.

### 3.2 Motor de reprodução (o que falta no `KorgMidiStylePlayer`)
1. **Scheduler sample-accurate** no tempo do estilo (não por `sleep(500µs)`); converter tick→tempo com o BPM e enviar eventos **na ordem exata**.
2. **Seleção de CV por acorde** (`Chord Table`) e **troca dinâmica** ao mudar o acorde; **transposição NTT/NTR** com **key range** e **máscaras**.
3. **Seções**: tocar `MAIN A..D`; **FILL** correto por variação (AA..DD); **INTRO 1..3**; **ENDING 1..3**; **BREAK**; **auto-fill**; **queue no próximo compasso** (a troca de seção/variation acontece na virada do compasso, nunca no meio).
4. **SYNC START/STOP**: armar e iniciar com o primeiro acorde; parar com ENDING.
5. **Tempo/compasso por seção** (o `.STY` pode mudar `0x58`).
6. **Programação dos timbres do teclado ANTES de tocar**: por trilha, enviar **Bank Select MSB (CC0) + LSB (CC32) + Program Change** ao Korg (isso é o que faz o ritmo “soar certo” no teclado). Reutilizar `KorgMidiRouter::sendBankAndProgram`.
7. **Panic** (`CC64=0 + CC120/CC123`) ao parar/trocar.
8. **Estado de conexão** do teclado (verificar porta + Identity `F0 7E 7F 06 01 F7` fabricante `0x42`).
9. **Telemetria** (bar/beat/var/CV ativos) — hoje existe parcial.

### 3.3 Decisão de arquitetura: **quem transpõe? (NTT)**
- **Opção A (recomendada p/ hardware):** enviar os eventos **crus** do estilo e deixar o **teclado KORG** fazer o NTT/acompanhamento (o Korg Pa já faz isso quando recebe o Style por MIDI no modo “Song/Style”). **Menos complexidade** e máxima fidelidade nativa.
- **Opção B (software):** implementar NTT/CASM **no app** e enviar notas já transpostas (funciona com qualquer Korg/GM, mas é reimplementar o motor Korg).
- **Recomendação:** seguir **A** para fidelidade (o Korg toca o estilo); usar **B** só para preview/local. Documentar qual o produto quer.

---

## 4. Passo a passo de implementação (roadmap)

### Fase P0 — Parse real do `.STY` (sem isso nada toca)
> **Status 2026-12-16:** **PARCIAL AVANÇADO.** Implementado: container **KORF** + **TOC v0/v1** + **XRef/KBEG** + **decompressão OC31/OC32/OC20** + **decode do stream compacto de eventos Korg** → `KorgStyleDocument` com trilhas/eventos/ticks (FAVORITE01 = 58 trilhas/1580 NoteOn). **FALTA:** mapeamento **Elemento/CV** (por seção) e `Track Config` (MSB/LSB/PC/expression/keyRange/NTT). Hoje o canal é atribuído por **heurística de ordem**.
1. `KorgStyleBank::loadFromFile`: container **KORF** + **TOC** (todas as entradas) + **XRef/KBEG** — **feito**.
2. `parseStyleByIndex`: **decompressão OC31** + walk de chunks + **decode de eventos** — **feito**; **falta** o walk de `StyleElementData`/CV e o `MIDITrackMap`.
3. Cache no `meta.json` — pendente.
- **Arquivos:** `KorgStyleModel.{hpp,cpp}`; **teste:** `KorgStyleModelTests` (já prova trilhas/notas no FAVORITE01).

### Fase P1 — Scheduler + envio ao teclado
> **Status 2026-12-16:** **CONCLUÍDO (núcleo).** `runLoop` reescrito: eventos **achatados e ordenados por tick**, scheduler por **tick** (BPM), envio em ordem, wrap no fim do loop, `requestElement`, panic no stop. **Prova:** `KorgMidiStylePlayerTests` (bloco 2) — nota de bateria 36 sem transposição e baixo 48→53 com root+5, panic ao parar. Falta (parte de P1 p/ hardware): garantir **Bank/MSB/LSB/PC por trilha** e **exigir porta conectada** (ver P5).
4. Reescrever `runLoop` com **scheduler tick→tempo** preciso — **feito**.
5. No start: **enviar Bank/MSB/LSB/PC por trilha** (usar `KorgMidiRouter::sendBankAndProgram`) — pendente (depende de ler Track Config no P0/CASM).
6. Garantir alvo **ExternalKorgMidi** + porta aberta (bloquear Play se “Desconectado”) — pendente (P5).
- **Arquivos:** `KorgMidiStylePlayer.cpp` (feito), `KorgMidiRouter.cpp`, `MidiOutputManager.cpp` (pendente).

### Fase P2 — Seções (VAR/FILL/INTRO/ENDING/BREAK)
7. `requestElement` + **queue na virada de compasso**; **auto-fill** por variação; **INTRO/ENDING/BREAK**; **SYNC START/STOP**.
8. UI: botões **INTRO/VAR/FILL/BREAK/ENDING** no `RhythmStrip` (hoje só VAR A..D).
- **Arquivos:** `KorgMidiStylePlayer.*`, `RhythmStrip.*`, `MainWindow.cpp`.

### Fase P3 — Chord Table / CV / NTT (conforme Opção A ou B)
9. **Opção A:** enviar estilo cru ao Korg (sem CV/NTT no app) — só mapear canal/programa.
10. **Opção B:** implementar **Chord Table → CV**, **NTT/NTR/RTR**, **Key Range**, **Note/Chord masks** e transposição por trilha.
- **Arquivos:** `KorgStyleModel.*` (modelo+parse de CASM), `KorgMidiStylePlayer.cpp`.

### Fase P4 — STS / PAD / Timbres por seção
11. Ler `.PRF` (STS) e `.PAD` do `.SET` e aplicar por seção/voz.
- **Arquivos:** `KorgStyleModel.*`, `SetStyleImporter.*`, `KorgMidiRouter.cpp`.

### Fase P5 — Conexão/verificação e robustez
12. Detectar porta Korg, **Identity Reply**, mostrar **“KORG Verificado”**; **panic** em parar/trocar/erro.
- **Arquivos:** `KorgIdentityVerifier.cpp`, `MidiOutputManager.cpp`, `MainWindow.cpp`.

### Fase P6 — Testes e regressão
13. Ampliar testes: parse de arquivos reais (MAIN/FILL/END), ordem de eventos, tempo por seção, troca de seção na virada, PC por trilha, panic.

---

## 5. Riscos e critérios de aceite

**Riscos**
- **Formato KORF/SMF interno** varia entre modelos (Pa700/Pa4X/Pa5X) → validar em arquivos reais de cada geração.
- **Quem transpõe** (NTT no app vs teclado) muda todo o desenho → decidir antes da Fase P3.
- **Latência/lock** no envio (RtMidi) — manter fora da thread de UI (já é thread dedicada).
- **Porta/Driver** (USB MIDI) e **canal de estilo** (Korg pode usar 9..16; o mapa interno usa 8..15 → conferir offset 1-based do teclado).

**Aceite (fidelidade)**
- [ ] START toca **notas** do MAIN A no Korg, com **timbre certo por trilha** (Bank/MSB/LSB/PC enviados).
- [ ] **VAR A..D**, **FILL** (AA..DD), **INTRO 1..3**, **ENDING 1..3**, **BREAK** funcionam e trocam **na virada do compasso**.
- [ ] **Auto-fill** e **SYNC START/STOP** corretos.
- [ ] **Tempo/compasso por seção** respeitados; **velocity** e durações fiéis.
- [ ] (Se Opção B) **Chord Table/CV + NTT** corretos por acorde/trilha.
- [ ] **Panic** sem nota presa; estado “KORG Verificado” quando conectado.

---

## 6. Resumo executivo

- **Hoje:** consigo **selecionar** o ritmo (browser + `.verified` removido do fluxo), mas **não dar START com som** — o parser é stub (`parseStyleByIndex` só lê tempo) e o player não tem eventos nem envia PC por trilha. O painel mostra **“KORG: Desconectado”**.
- **Próximo passo imediato (P0):** implementar o **parse completo do `.STY`** (trilhas/eventos/tempo) e (P1) o **scheduler + envio Bank/PC por trilha** ao teclado.
- Depois: **seções** (P2), **Chord/CV/NTT** conforme decisão A/B (P3), **STS/PAD** (P4), **verificação de conexão/panic** (P5) e **testes** (P6).
