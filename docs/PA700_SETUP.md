# Setup do Korg Pa700 para usar com o Prosound-wk (Kotlin/Korg como modulo sonoro)

Objetivo: o Prosound-wk toca o arranjo completo (ritmo, acordes, fills) lendo o `.STY`,
e o **Pa700 funciona como modulo de som** — quem toca os instrumentos e o teclado,
controlado pelo app via MIDI. Voce NAO precisa tocar o painel do Pa700 para o ritmo tocar.

## 0. Premissas
- App (Prosound-wk) aberto no PC, com o arquivo de estilo `.STY` carregado.
- Cabo USB tipo-B (Pa700 -> PC) OU interface MIDI USB (cabo MIDI IN/OUT no teclado).
- Pa700 ligado e com o estilo de fabrica/usuario carregado na memoria interna
  (o estilo no Pa700 e usado apenas como **base timbrica**; o app nao le o som do Pa, apenas manda notas + Bank/PC).

## 1. Canais MIDI do Pa700 (Global MIDI IN Channels)
Em **Global > MIDI > MIDI IN Channels** (confirme o caminho exato no manual do Pa700),
atribua os canais conforme o mapeamento do arquivo `.STY`:

| Trilha do .STY | Canal |
|---|---|
| Bass | 8 |
| Drum | 9 |
| Percussion | 10 |
| Acc 1 | 11 |
| Acc 2 | 12 |
| Acc 3 | 13 |
| Acc 4 | 14 |
| Acc 5 | 15 |

> Se o estilo carregar com canais diferentes (o proprio Pa700 mostra os canais
> em `Style Play > Track`), basta **remapear no app** ou no Pa700 para bater.

Opcional (nao necessario para tocar): `Chord` em qualquer canal livre se voce quiser
que o Pa700 envie o texto do acorde ao PC (ex.: para exibir no HUD do app).

## 2. Nao deixar o Pa700 tocar junto (evitar dupla voz)
Opção A (recomendada): **desligue o arranger interno** do Pa700 para os canais acima
(ou use **Local Control = Off** para as partes de estilo) — o app manda as notas,
o Pa700 apenas soa.

Opção B: deixar o arranger do Pa700 ligado e **não** apertar START no Pa700; o Pa700
so toca o que o app mandar (a Parte do estilo responde as notas vindas de MIDI IN).
Cuidado: nao tocar intro/fill no Pa700 manualmente.

## 3. Estilo no Pa700 (base timbrica)
O app toca com os **Bank/PC do proprio .STY** (ex.: BK120 PC96 Drum, BK121 PC112 Bass...).
Esses valores devem cair em instrumentos existentes no Pa700. Se soar diferente do que
voce espera:
- ou o estilo e de outro modelo (Pa4X) e os sons nao existem na mesma posicao no Pa700,
- ou o Pa700 precisa ser configurado (ver YouTube "Pa700 change style drum kit" etc. — confirmar cada caso).
O app sempre manda os mesmos Bank/PC do arquivo; nao ha (ainda) edicao de timbres dentro do app.

## 4. Verificacao rapida (5 minutos)
1. Abra o Prosound-wk, Settings > MIDI, selecione a porta do Pa700 (ex.: "Pa700 USB MIDI" / interface MIDI).
2. Carregue "Ballada 1" (FAVORITE01.STY) — o BPM deve aparecer como **0** (sem meta de tempo).
3. Aperte START. Voce deve ouvir o ritmo no Pa700 sem tocar os botoes dele.
4. Clique nos botoes INTRO/FILL/MAIN/ENDING no app — o Pa700 responde.
5. Abra **Global > MIDI > MIDI OUT** e ligue o canal Control (ex.: 16) so se quiser o Pa700 como controlador remoto (opcional; nao necessario). Para **STS 1..4** do app, veja a secao 7 (Control no MIDI IN num canal livre, ex.: 1).
6. Se nao sair som: confira canais (painel Track no pa700), volume global, e se o app esta no modo **LAB/Live** (simualcao logada vs. MIDI real — em Simulacao nao sai som no hardware!).

## 5. O que NAO funciona no Pa700 (limitacoes de hardware)
- Os botoes fisicos do Pa700 (INTRO/FILL/START...) **nao** enviam MIDI — o painel do Pa e independente. A troca de secao acontece pelo app.
- Nao ha mensagem "bar/beat" do Pa700 de volta para o app: a barra de progresso do app e interna (parser), nao espelho do Pa700.
- Pa700 nao envia SysEx de estilo de volta; o app e quem sabe tudo do arquivo.

## 6. OK/NOK
- OK: ritmo no app toca no Pa700 ao apertar START no app.
- NOK silencioso: canais errados no MIDI IN; ou Pa700 com arranger interno ligado mas sem notas de baixo (o app envia as notas, nao acordes via Control).
- OK parcial: alguns instrumentos fazem nada -> checar se o modelo Pa700 tem os bancos (ex. 121/64) para Bank MSB/LSB enviado; ajustar no app via `ENABLE_KORG_STYLE_CHANNEL_OVERRIDE` (futuro) ou remapear no Korg.
## 7. Canal Control (STS 1..4) — Fase 5
Os botoes **STS 1..4** do painel auxiliar enviam Program Change **64..67** no **Control channel** do Pa700
(por manual: Bank+PC 64..67; com estilo ja selecionado basta o PC). No Pa700, o canal Control e configurado em
`Global > MIDI > MIDI IN Channels` (um unico papel por canal).

ATENCAO: os canais **9..16** estao ocupados pelas trilhas do estilo (Bass=9, Drum=10, Perc=11, Acc1..5=12..16).
Portanto NAO use o 16 para Control — escolha um canal livre, ex.: **Control = 1**.
O app envia por padrao no **canal MIDI 1** (0-based 0 = korgControlChannel_ no MainWindow).
Se voce configurar outro no Pa700, ajuste o mesmo valor no app (constante/setter a expor na config).
