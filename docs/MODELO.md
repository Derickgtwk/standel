# Modelo do Standel 25L15 — referência, método e validação

## 1. Qual esquemático foi usado

Foram enviados três esquemáticos:

| Arquivo | O que é | Uso |
|---|---|---|
| **1953 Bob Crooks Schematic – Standel 25L15 v.08** | O 25L15 original: 12AX7 na entrada, 12AT7 + 12AU7 no laço de tonalidade, 12AU7 inversor, 2 × 807, 5U4, JBL D130 | **Referência principal** |
| Standel.jpeg (redesenho colorido) | Variante próxima: 6AV6 na entrada, saída 1625, controles Contour e Hi‑Cut, ajuste de bias | Conferência da topologia (o laço de tonalidade V2a/V2b/V3a, o inversor e a fonte são os mesmos) |
| MyStandelAmp.jpg | Standel transistorizado posterior (com módulo de vibrato) | **Não é o 25L15** — não foi usado |

O esquemático do Bob Crooks foi escolhido como base porque é o circuito
original e traz **tensões DC e AC medidas** (sinal de 440 Hz a 1,8 Vac na entrada),
o que permite calibrar e validar o modelo.

### Contour e Hi Cut (do esquemático redesenhado)

O canal 1 dos dois esquemáticos tem a mesma rede: acoplamento, ponte
220k/220k com capacitor "bright" de .001 e, no meio da ponte, um shunt para
terra. No v.08 do Bob Crooks esse shunt é fixo (22k + .005, com uma chave
desenhada ao lado). No esquemático redesenhado ele vira o controle
**Contour**: .0047 em série com um reostato de 250k, ou seja, um corte de
médios variável. O mesmo esquemático tem o **Hi Cut**: reostato de 1M + .001
do topo do Volume para terra. Os dois foram modelados componente a
componente na rede do canal 1 do 25L15:

- Contour 0 = 250k (quase sem corte), Contour 10 = 0 Ω (corte máximo,
  ≈ −6 dB em 300–400 Hz). Contour ≈ 7 equivale à rede fixa do v.08.
- Hi Cut 0 = 1M (sem efeito), Hi Cut 10 = 0 Ω (agudos cortados acima de
  ~1 kHz).

![Contour e Hi Cut](img/contour_hicut.png)

## 2. Método: simulação em nível de componente

Cada bloco do amplificador é descrito como um *netlist* (resistores,
capacitores, indutores, transformador ideal, fontes e válvulas) em
`core/StandelAmp.cpp`. O motor (`core/Circuit.*`) faz análise nodal
modificada (MNA), discretiza capacitores e indutores pela regra trapezoidal e
reduz tudo a um modelo de estado (método "K/DK"):

```
p = Ds·s + Eu·u          parte linear das tensões nas válvulas
v = p + K·f(v)           resolvido por Newton-Raphson a cada amostra
s[n+1] = A·s + B·u + C·i atualiza capacitores e indutores
```

Assim a parte linear (tone stack, acoplamentos, transformador, falante) tem
exatamente a resposta dos componentes reais, e as não-linearidades das
válvulas interagem com as impedâncias reais ao redor delas. Quando um pot é
mexido, as matrizes são recalculadas (com suavização).

O amp é dividido em 5 blocos que trocam tensões a cada amostra:

1. **Entrada** — V1A 12AX7, rede do canal 1 (com Contour e Hi Cut), pot de
   Volume, corrente de grade de V2a. O canal 2 foi removido (ver abaixo).
2. **Tonalidade** — V2a (ganho) e V2b (seguidor catódico) 12AT7 compartilhando
   390 Ω sem bypass; V3a 12AU7. A rede Bass/Treble (.05 → 270k → Bass 1M ‖ .001
   → grade de V2b → 4,7k → Treble 50k com .01 no cursor) é um **laço de
   realimentação negativa** de V3a de volta ao catodo de V2a. As três válvulas
   são resolvidas juntas.
3. **Inversor** — V3b 12AU7 catodino (20k placa / 2,2k + 20k catodo, grade de
   470k autopolarizada), acoplamentos de .1 µF, *grid stoppers* de 47k,
   resistores de grade de 100k voltando à rede de polarização, e a **corrente
   de grade das 807** (que produz o "bloqueio"/compressão em saturação).
4. **Potência** — 2 × 807 push-pull, rede catódica 250 Ω + 2 × 100 Ω + pot de
   balanço 100 Ω (sem capacitor de bypass, então a polarização desloca em
   classe AB), telas a B+ por 100 Ω, transformador de saída ≈ 6,6 kΩ : 8 Ω,
   **sem realimentação global**, carregado pelo modelo elétrico do D130.
5. **Fonte** — 5U4 (modelo médio, queda Child-law) + 235 Ω, choque 1,5 H / 90 Ω,
   choque 15 H / 90 Ω, filtros e desacoplamentos até cada trilho do pré.
   As correntes de todas as válvulas passam pela fonte → *sag* real.

### Modelos de válvula

- Triodos 12AX7 / 12AT7 / 12AU7: modelo de Norman Koren com os parâmetros
  publicados, mais corrente de grade (diodo 3/2 suave) e capacitâncias
  intereletródicas onde importam.
- 807: tetrodo de feixe = 6L6 com anodo no topo → parâmetros Koren do 6L6GC,
  com o "joelho" suavizado e desvio de corrente para a tela quando a placa
  desce (comportamento real que o modelo original omite).

### Saída: cabeça pura (padrão)

O plugin funciona como **cabeça**: a saída é a tensão no secundário do
transformador de saída, com uma **carga resistiva de 8 Ω** (como numa load box).
Não há emulação de falante nem de gabinete; a resposta do falante fica para
um IR ou plugin separado.

Opcionalmente ("Output load" = JBL D130), o secundário pode ser carregado pelo
modelo elétrico do D130 (Re, Le com perdas, RLC mocional). Como o amp é
pentodo sem NFB, essa carga reativa muda a resposta (ressonância grave e
agudos subindo nos terminais). Ela vem desligada.

O motor ainda contém um modelo acústico do D130 (pressão pela aceleração do
cone), acessível só pela ferramenta de linha de comando (`--cab`); o plugin não
o usa.

## 3. Calibração

Os tubos reais variam bastante em relação aos parâmetros médios publicados.
Para chegar perto das tensões medidas no esquemático, foram feitos dois
ajustes (em `TubeCal::calibrated()`):

- Perveância das válvulas do pré multiplicada por 1,15–1,5 (dentro da
  variação normal de produção).
- O resistor de desacoplamento D → E foi ajustado de 3,9k para 5,45k: com 3,9k
  e as correntes dos tubos, o trilho E ficaria em ~409 V, mas o esquemático
  mede 377 V. Os trilhos medidos (377 / 288 V) foram priorizados porque definem
  o headroom do pré.
- A resistência DC do primário do transformador (380 Ω por metade) reproduz a
  queda medida de 480 → 455 V.

### Ponto de operação DC (modelo × esquemático)

| Nó | Modelo | Esquemático |
|---|---:|---:|
| Placa V1A | 219 V | 210 V |
| Placa V2a | 230 V | 205 V |
| Placa V3a | 171 V | 157 V |
| Placa V3b | 302 V | 283 V |
| Placas 807 | 455 V | 455 V |
| B+ (CT do trafo) | 479 V | 480 V |
| Telas | 477 V | 471 / 462 V |
| Trilho E | 383 V | 377 V |
| Trilho 288 | 294 V | 288 V |
| Trilho F | 339 V | 319 V |
| Trilho H | 318 V | 295 V |
| Catodo das 807 | 43,5 V (≈ 62 mA por válvula) | — ² |

(V1B, do canal 2 removido: o esquemático marca 150 V, o que exigiria uma
triode quase 3× mais "quente" que V1A; provavelmente medido em outra condição.)
² A nota "Plate to Cathode should be ~350 vdc" implicaria ~100 V no catodo e
>300 mA nas 807, o que não é fisicamente compatível com a rede de 325 Ω; o
modelo dá ~412 V placa-catodo e ~26 W de dissipação por 807.

### Tensões AC (440 Hz, 1,8 Vrms, Ch 1, Volume 5)

| Nó | Modelo | Esquemático |
|---|---:|---:|
| Placa V1A | 54,3 V | 55 V |
| Meio do 220k/220k | 16,2 V | 18 V |
| Grades das 807 / saídas do inversor | 26,1 V | 28 V |

Com o Volume Ch 2 no máximo (carregando o Ch 1, versão anterior do modelo com
os dois canais), o modelo dava 1,59 V na grade de V3a e 1,45 V na grade de V2b,
contra 1,6 V e 1,5 V medidos — o que confirma a topologia do laço de
tonalidade. Algumas medições do esquemático não são
compatíveis entre si (ex.: 75 Vac na placa de V2a, que é ligada diretamente à
grade de V3a medida com 1,6 Vac), então elas foram tiradas com ajustes
diferentes; o modelo não foi forçado a bater com essas.

### Distorção (Ch 1, Volume 6, 220 Hz)

Limpo e dominado por 2ª harmônica em baixo nível; a 3ª cresce quando o
push-pull e a fonte começam a comprimir. ≈ 8 W com 1,6 % THD, ≈ 19 W com 3,5 %,
satura em ~35–40 W de pico nos terminais com o B+ cedendo (480 → 468 V).

### Headroom por posição do Volume (220 Hz, carga 8 Ω)

| Volume | 0,3 V pico (captador vintage) | 0,5 V pico (captador forte) |
|---|---|---|
| 3 | 0,2 W, 1,6 % THD | 0,6 W, 2,6 % |
| 5 | 2 W, 1,9 % | 5 W, 3,4 % |
| 7 | 11 W, 5,7 % (começa a quebrar) | 20 W, 12 % |
| 10 | ~34 W, 24 % (saturado) | ~34 W, 32 % |

O ganho até as grades das 807 está ancorado nas tensões medidas no
esquemático (55 Vac na placa de V1A e 28 Vac nas grades das 807 com 1,8 Vac
na entrada). Por isso o modelo é limpo até a metade do Volume e só satura do
7 para cima, como um amp sem master volume da época. Com 0,3 V de pico, o
Volume 10 já leva as 807 ao limite.

### Resposta dos controles

![Resposta](img/resposta.png)

À esquerda, a família de curvas Bass/Treble (medida com a carga do D130;
com a carga resistiva padrão o pico grave em ~85 Hz e a subida acima de 2 kHz
devidos ao falante não aparecem); à direita, a saída acústica por canal
(modelo acústico, não usado pelo plugin; a curva do Ch 2 é da versão anterior
com os dois canais). O Ch 1 é brilhante (capacitor .001 e o shunt 22k/.005
escavam os médios).

### Só o canal 1

O plugin tem só o canal 1. O amp real tem um segundo canal na outra metade
de V1, que divide o catodo (620 Ω ‖ 50 µF) e o trilho H com V1A e entra no
topo do Volume por um resistor de mistura de 100k. Remover tudo isso sem
compensar mudaria o Ch 1: sem a carga do mixer ele ganha de +0,3 dB nos
agudos a +2 dB nos graves. Por isso o modelo mantém os equivalentes fixos do
Ch 2 com o volume em 0:

- 1,1 MΩ do topo do Volume ao terra (100k do mixer + pot do Ch 2 com cursor no terra);
- 1306 Ω no catodo de V1A, que dá os mesmos 1,29 V que o 620 Ω com as duas
  triodes conduzindo;
- 291 kΩ do trilho H ao terra, a mesma corrente (≈1,1 mA) que V1B puxava.

Comparado com a versão de dois canais (Ch 2 em 0), a resposta de frequência
difere no máximo 0,07 dB, as tensões DC 0,1 V e a THD nada mensurável. O
Newton também ficou mais leve (uma triode a menos).

## 4. Pontos incertos (para revisar com o amp real)

- **Contour / Hi Cut**: vêm do esquemático redesenhado; a curva dos
  potenciômetros (taper) não está indicada, então foi escolhida para espalhar
  o efeito ao longo do knob.
- **Carga D130 (opcional)**: parâmetros típicos de catálogo (fs ≈ 40 Hz,
  Qms 4, Qes 0,14, versão 8 Ω como no esquemático).
- **Transformador de saída**: "possivelmente 6,6 kΩ" no esquemático;
  indutância do primário (40 H), dispersão e capacitância são estimativas
  típicas. Saturação do núcleo ainda não é modelada.
- **5U4**: modelo médio (sem ripple de 120 Hz — o amp sai sem zumbido).

## 5. Desempenho

Por amostra, cada bloco resolve um Newton pequeno (4–6 incógnitas). O que
mantém o custo baixo e estável:

- **Preditor pelo Jacobiano**: o chute inicial de cada amostra é um passo de
  Newton a partir da solução anterior, usando a fatoração LU guardada da
  amostra anterior. A maioria das amostras converge em 1–2 avaliações.
- **Teto fixo de iterações** (16) sem reinícios: o custo de pior caso é
  limitado, então transientes fortes não geram picos.
- Capacitâncias intereletródicas, indutância de dispersão e capacitância
  entre enrolamentos do trafo foram retiradas: agem só bem acima de 20 kHz e
  deixavam o sistema "rígido" na taxa de amostragem (a diferença no espectro é
  0,00 dB em todas as bandas de áudio).
- Matriz única para saídas e estados, e recálculo de matrizes (ao mexer em
  knobs) sem alocação de memória no thread de áudio.

Medido num vCPU de nuvem, 48 kHz, oversampling 1x, blocos de 256 amostras,
DI de guitarra com Volume 7 (melhor de 5 execuções):

| Sinal | Antes: média / p99 / máx | Depois: média / p99 / máx |
|---|---|---|
| Nível normal | 24 % / 46 % / 64 % | 15 % / 23 % / 27 % |
| DI muito quente (+6 dB) | 27 % / 75 % / 110 % | 20 % / 42 % / 54 % |

Com 2x de oversampling o custo praticamente dobra; 4x, quadruplica.

## 6. Próximos passos sugeridos

- GUI definitiva.
- Saturação do transformador de saída e do choque.
- Recalibrar com medições do seu amp (tensões DC por nó), se disponível.
