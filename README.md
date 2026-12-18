# Pak Man MC-1000

Conversão do **"Pak Man"** do catálogo de software do
**Dick Smith Electronics VZ-200** para o **CCE MC-1000**,
parte do conjunto **"MC 1000 - VZ200"**. Recria as regras
genéricas do gênero labirinto com pontos e fantasmas —
comer todos os pontos, pílulas de energia invertem a caça,
fruta de bônus — com implementação própria em C (z88dk,
alvo `+mc1000`): **código, labirinto, desenhos e sons são
originais** — nenhum código, gráfico ou labirinto de
nenhum programa original foi copiado ou consultado. A base
declarada é o título do catálogo DSE VZ-200 e as regras
genéricas do gênero. Repositório sugerido:
`mc1000-vz200-pak-man`.

**Versão 1** — reaproveita o motor dos portes anteriores do
Marcelo (Freeway v2, H.E.R.O., River Raid, Lunar Lander,
Ghost Hunter, Moon Patrol, Mousetrap), já funcionais no
aparelho: leitura direta da matriz pelo AY-3-8910, IRQ
própria, modo de jogo inicializado e desenho incremental
(sem piscada).

## Duas versões de vídeo: CG6 e GR

Como nos demais jogos do conjunto, são **duas versões de
vídeo do mesmo fonte** (`-DGR_MODE` para a GR), cada uma com
fita principal de modo de jogo (TLOAD), fita reserva BASIC
(`LOAD` + `RUN`), `.cas` e preview próprios:

| | **CG6** (principal) | **GR** |
|---|---|---|
| Modo MC6847 | CG6, porta `0x80 = 0x98` | GR = CG2, porta `0x80 = 0x88` |
| Resolução | 128×192, 4 cores | 128×64, 4 cores |
| VRAM usada | 6 KB | 2 KB |
| Labirinto | casas de 8×14 px | casas de 8×4 px |
| Fitas | `pak-man-mc1000-cg6.wav` (+ `-cg6-basic`) | `pak-man-mc1000-gr.wav` (+ `-gr-basic`) |
| Preview | `preview-cg6.png` | `preview-gr.png` |

A **GR** é o modo gráfico clássico do MC-1000 e tem a mesma
resolução gráfica do VZ-200 (128×64): os pixels ficam altos
na tela e o HUD vira uma linha compacta, com a barra de
progresso da fase embaixo. A **CG6** usa a tela inteira de
192 linhas, com HUD de duas linhas (recorde e mensagens) e
a mesma barra de progresso embaixo. Labirinto (16×12
casas), regras, controles, pontuação e sons são os mesmos
nas duas; muda a resolução.

![Tela do jogo CG6](preview-cg6.png)
![Tela do jogo GR](preview-gr.png)

(Os previews GR são esticados para 512×768, como os pixels
altos aparecem na tela de verdade.)

## O jogo

- O Pak come os **82 pontos** (10 pontos) e as **4 pílulas
  de energia** dos cantos (50) do labirinto próprio de
  16×12 casas, com **túnel lateral** na linha do meio: sai
  de um lado e entra do outro (fantasma anda devagar no
  túnel). Limpar tudo avança de fase, com bônus de 250 + 50
  por fase, fantasmas mais rápidos e pílula mais curta. O
  Pak anda sem parar na direção escolhida; a direção nova
  entra na próxima casa, e virar para trás é imediato, no
  meio da casa.
- **4 fantasmas** perseguem com personalidades: o
  **perseguidor** mira direto no Pak, o **emboscador** mira
  3 casas à frente dele, o **flanqueador** mira o ponto
  espelhado do perseguidor em relação a 2 casas à frente do
  Pak e o **tímido** persegue de longe e foge para o canto
  quando chega perto. Períodos de **dispersão** (4 s para
  os cantos, a cada 12 s de caça) evitam que fiquem
  previsíveis. A caça usa busca em largura no labirinto,
  já contando o túnel. Um fantasma já começa fora da casa
  central; os outros **saem um de cada vez pela porta** da
  casa.
- **Pílula de energia** inverte a caça por ~6 s na fase 1
  (menos nas seguintes, mínimo 3 s): os fantasmas fogem,
  mudam de cor (piscam no fim do efeito) e podem ser
  comidos, valendo **200/400/800/1600** em cadeia na mesma
  pílula. Fantasma comido volta para a casa e sai de novo
  após alguns segundos.
- **Fruta de bônus** aparece sob a casa dos fantasmas após
  **30 e 60 itens** comidos na fase, por ~9 s: vale
  **100/300/500/700** pontos conforme a fase.
- Tocar num fantasma fora da pílula **perde uma vida**; os
  pontos já comidos ficam. São **3 vidas**, com **vida
  extra a cada 5000 pontos**. Recorde guardado enquanto
  estiver ligado.
- Som AY original: bip alternado ao comer ponto, subida da
  pílula e da fruta, varredura ao comer fantasma, descida
  da morte e fanfarra de fase/vida extra.

## Controles

Quem começa o jogo escolhe o modo, porque a tecla **Q é
eletricamente o mesmo ponto do "baixo" do joystick 1**
(linha Y1 da matriz: sobe=I, desce=Q, esquerda=Y, direita=1,
fogo=9). Não misture os dois no meio da partida. O fogo só
começa e volta do fim de jogo; durante a partida não tem
ação.

| Ação | Teclado (começar por `M`/espaço) | Joystick 1 (começar pelo fogo) |
|---|---|---|
| Andar | `Q` sobe, `A` desce, `O` esquerda, `P` direita | direções |
| Título/fim: começar/voltar | `M` ou espaço | botão de fogo (ou `9`) |

Se o joystick de tela do MAME4droid não responder mesmo
começando pelo fogo, confira nas configurações da
máquina/DIP switches do MAME a opção **"JOYSTICK A (P1)
keyboard mapping" = On**: sem ela o joystick 1 não entra na
matriz e nenhum código do jogo consegue ligá-la de dentro. O
teclado virtual funciona independentemente.

## Vídeo: modos CG6 e GR do MC6847

- **CG6: 128×192, 4 cores, 2 bits por pixel**, VRAM direta em
  `0x8000` (32 bytes por linha, 6 KB), porta `0x80 = 0x98`.
  **GR (CG2): 128×64, 4 cores, 2 bits por pixel**, mesma
  VRAM e mesmo layout de linha, só 64 linhas (2 KB), porta
  `0x80 = 0x88`. Nas duas, **CSS=0** (verde, amarelo, azul,
  vermelho): azul é o fundo do labirinto, verde são as
  paredes, amarelo são os pontos, o Pak e o HUD, vermelho
  são os fantasmas, a porta da casa e a fruta. O CSS=1
  (buff, ciano, magenta, laranja) não tem esse azul escuro
  de fundo nem o verde das paredes.
- **Desenho incremental**: o labirinto é desenhado uma vez;
  a cada quadro só as casas sob o Pak e os fantasmas são
  repintadas e os bichos redesenhados, e o HUD só redesenha
  os valores que mudaram. A lógica roda a 20 passos/s
  compensada por `dt`.

## Regra do projeto: modo de jogo do MC-1000

Pedido do Marcelo: **usar o modo de jogo (gaming mode) do
MC-1000 na implementação de jogos**. Como ficou usado aqui:

- A fita principal é compilada com `zcc +mc1000
  -subtype=gaming` (startup=2): carregamento por **TLOAD**,
  origem `0x0100`, entrada em `0x0200`, página de variáveis
  de sistema do modo de jogo em `0x0100`–`0x01FF`.
- Na partida, o jogo **reinicializa essa página** nos valores
  seguros do cabeçalho do crt0: música/shape desligados com
  `0xFF`, ganchos `MC_JOB`/`MC_JOBM` como `RET`, `MC_KEY0`
  sem tecla pendente, placares zerados — e **espelha o
  placar** em `MC_SCOREA` (pontos/10) e `MC_SCOREB`
  (recorde/10).
- Os serviços da **IRQ da ROM** (música, shape, teclado)
  **não são encadeados**: eles mexem no AY-3-8910 e na tela
  no meio do quadro. A IRQ de 368 Hz é própria (só conta
  ticks) e entrada, som e desenho são diretos no hardware.
- A versão BASIC (`LOAD` + `RUN`) é só reserva; roda o mesmo
  código e a mesma inicialização.

## Como carregar no MAME4droid Current (Android)

Arquivo principal: **`pak-man-mc1000-cg6.wav`** (fita em
áudio; o binário tem 15.373 bytes). Para a versão GR, o
mesmo passo a passo com **`pak-man-mc1000-gr.wav`**
(14.734 bytes).

1. Copie o `.wav` escolhido para a pasta
   **`MAME4droid/roms`** do celular (nome exato, sem sufixo
   `(1)`). O arquivo na pasta não monta a fita sozinho.
2. Abra o MAME4droid e inicie o **MC-1000 vazio**
   (`[Inicia vazio]`), até o prompt `OK` do BASIC.
3. Menu do MAME (**START+COIN** juntos, com a máquina
   rodando) → **File Manager → Cassette** → selecione o
   `.wav` escolhido.
4. **Tape Control → Rewind**.
5. No BASIC, digite **`TLOAD`** e aperte Enter. A tela fica
   parada enquanto a máquina escuta — é esperado, não é
   falha.
6. Menu do MAME → **Tape Control → Play** e aguarde carregar.
7. Na tela de título, comece com **`M`** (teclado) ou com o
   **fogo do joystick** (joystick).

### Se não carregar

- **Versão alternativa (BASIC):**
  `pak-man-mc1000-cg6-basic.wav` (ou `-gr-basic`), monte do
  mesmo jeito, rebobine, digite **`LOAD`**, dê Play e, no
  prompt `OK`, digite **`RUN`**.
- Confira rebobinar antes de tentar de novo e dar Play
  depois do `TLOAD`/`LOAD`.

Os `.cas` (`-cg6.cas`, `-gr.cas`) são os mesmos programas
para outros emuladores; no MAME, `.wav`.

## Arquivos

- `src/pak.c` — código-fonte completo e original (as duas
  versões de vídeo saem dele; a GR com `-DGR_MODE`).
- `pak.bin` / `pak.cas` / `pak.wav` — **CG6** principal
  (modo de jogo/TLOAD, origem `0x0100`, 15.373 bytes; BSS
  termina em `0x3D0D`, folga de pilha até `0x3FFF` nos 16 KB).
- `pak-basic.bin` / `.cas` / `.wav` — CG6 reserva `LOAD` +
  `RUN` (15.126 bytes; BSS termina em `0x3EEB`).
- `pak-gr.bin` / `pak-gr.cas` / `pak-gr.wav` — **GR**
  principal (TLOAD, 14.734 bytes; BSS termina em `0x3A8E`).
- `pak-gr-basic.bin` / `.cas` / `.wav` — GR reserva
  `LOAD` + `RUN` (14.487 bytes; BSS termina em `0x3C6C`).
- `*.map` — símbolos dos builds (o smoke test lê as variáveis
  por eles).
- `build.sh` — recompila as quatro variantes com o z88dk
  local do projeto do Freeway, se existir, senão o do PATH.
  Usa `-pragma-define:CRT_ENABLE_STDIO=0` (sem stdio).
- `tests/smoke_z80.py` — smoke test em emulador Z80 genérico
  (requer os pacotes Python `z80` e `Pillow`); rode com
  `pak` (CG6) e `pak-gr` (GR).
- `preview-cg6.png` / `preview-gr.png` e
  `preview-title-cg6.png` / `preview-title-gr.png` — telas
  do jogo e do título de cada versão, capturadas nesse teste.

## Como recompilar

```sh
./build.sh
```

Equivalente:

```sh
zcc +mc1000 -subtype=gaming -create-app -m -O3 -pragma-define:CRT_ENABLE_STDIO=0 -Cz--audio -Cz--fast -o pak src/pak.c
zcc +mc1000 -create-app -m -O3 -pragma-define:CRT_ENABLE_STDIO=0 -Cz--audio -Cz--fast -o pak-basic src/pak.c
zcc +mc1000 -subtype=gaming -DGR_MODE -create-app -m -O3 -pragma-define:CRT_ENABLE_STDIO=0 -Cz--audio -Cz--fast -o pak-gr src/pak.c
zcc +mc1000 -DGR_MODE -create-app -m -O3 -pragma-define:CRT_ENABLE_STDIO=0 -Cz--audio -Cz--fast -o pak-gr-basic src/pak.c
```

## O que foi testado

- Compilação limpa das quatro variantes (CG6/GR × TLOAD/
  BASIC); tamanhos e fim do BSS conferidos contra os 16 KB.
- Smoke test em emulador Z80 genérico (sem BIOS), matriz do
  AY simulada impondo a direção do reg7 (começando com a
  direção errada de propósito), rodado nas duas versões de
  vídeo: **40/40 verificações na CG6 e 40/40 na GR** —
  labirinto lido do fonte com todos os pontos, pílulas e a
  fruta alcançáveis com o túnel ligando os lados, casa e
  porta não alcançáveis pelo Pak (busca em largura), 86
  itens, porta de vídeo de cada modo (`0x98`/`0x88`), reg7
  no título e reescrito nas varreduras, linhas
  Y0/Y1/Y4/Y5/Y7, variáveis do modo de jogo, vetor IM1
  próprio, título desenhado, `M` começando no modo teclado,
  Pak andando e comendo pontos, `Q`/`A`/`O`/`P` mudando a
  direção, túnel atravessando para o outro lado, fruta
  aparecendo aos 30 itens e sendo comida (+100), pílula
  assustando os fantasmas e fantasma plantado sendo comido
  (+200), limpar a fase avançando e repondo o labirinto,
  fantasma saindo da casa pela porta e caçando, fantasma no
  Pak perdendo vida, fogo começando no modo joystick com as
  quatro direções andando, fim de jogo voltando ao título.
  Os quatro previews (`preview-*.png`,
  `preview-title-*.png`) saíram daí, um par por versão de
  vídeo.
- Partidas simuladas com direções aleatórias nas duas
  versões, sem travar: os fantasmas caçaram e pegaram o Pak
  (3 mortes e fim de jogo nas duas), com 13–18 itens comidos
  — jogador aleatório morre rápido; a dificuldade real é
  para calibrar no teste do Marcelo.
- **Não provado pelo smoke test:** carregamento da fita,
  cores exatas, ritmo e sensação da caça, flicker e
  teclado/joystick de tela no MAME4droid de verdade — é o
  teste do Marcelo. Se algo parecer errado, uma foto da tela
  ajuda a diagnosticar.

## Limitações e próximos passos

- Um jogador só; recorde só enquanto o programa estiver
  ligado.
- Um labirinto só, repetido nas fases seguintes com
  fantasmas mais rápidos (a partir da fase 3 na mesma
  velocidade do Pak, da fase 6 mais rápidos que ele) e
  pílula mais curta. Sem segundo labirinto nem cenas de
  intervalo: é a simplificação declarada desta versão.
- Fantasma comido volta direto para a casa (sem voltar
  como olhos pelo labirinto) e sai de novo após alguns
  segundos.
- A fruta aparece sempre no mesmo lugar (sob a casa), aos
  30 e 60 itens da fase.
- Placar limitado a 30000 pontos (int de 16 bits); vida
  extra a cada 5000.
- O WAV usa `--fast` (pensado para emulador); para um
  MC-1000 real, gerar sem `--fast`.
- Próximos passos naturais: ajuste fino de velocidade dos
  fantasmas, tempos de saída da casa e duração da pílula
  depois do primeiro teste real, e um segundo labirinto se
  o Marcelo quiser.
