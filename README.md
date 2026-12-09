# Standel 25L15 — plugin de simulação em nível de componente

Plugin de áudio (VST3 / AU / Standalone, JUCE) que simula a cabeça do amplificador
valvulado **Standel 25L15** (projeto original de Bob Crooks, 10/1953)
componente por componente, a partir do esquemático "Standel 25L15 V.08".

O foco desta primeira versão é o **DSP**: a interface é a genérica do JUCE
(sliders e caixas), a GUI definitiva vem depois.

## O que é simulado

| Bloco | Circuito real | Como é modelado |
|---|---|---|
| Entrada | 12AX7 V1A (só o canal 1) | Triodo de Koren + corrente de grade (Child-Langmuir), Newton por amostra |
| Canal 1 | 220k/220k, capacitor "bright" .001, Contour (.0047 + 250k) e Hi Cut (1M + .001) | Rede passiva exata (MNA, regra trapezoidal) |
| Canal 2 / mixer | Removidos | Substituídos pelos equivalentes fixos do Ch 2 em 0 (carga de 1,1 MΩ no topo do Volume, corrente de V1B no catodo e no trilho), então o Ch 1 soa igual ao do amp real |
| Tonalidade | 12AT7 V2a + seguidor catódico V2b com catodo comum (390 Ω), 12AU7 V3a; Bass/Treble num **laço de realimentação negativa** | Laço inteiro simulado junto (3 válvulas acopladas) |
| Inversor de fase | 12AU7 V3b catodino (20k/2.2k/20k, grade autopolarizada) | Triodo + acoplamentos .1 µF, grid stoppers 47k, corrente de grade das 807 (bloqueio) |
| Potência | 2 × 807 push-pull, polarização catódica sem bypass, telas a B+ por 100 Ω, sem NFB | Tetrodo de Koren (807 ≈ 6L6) com desvio de corrente para a tela no joelho |
| Transformador de saída | ≈ 6,6 kΩ : 8 Ω | Transformador ideal + indutância de magnetização + dispersão + resistência dos enrolamentos + capacitância |
| Carga | 8 Ω no secundário | Resistiva por padrão (cabeça pura, sem emulação de falante); carga reativa do JBL D130 opcional |
| Fonte | 5U4, resistor 235 Ω, choques 1,5 H e 15 H, desacoplamentos | Circuito completo → *sag* e interação entre estágios |

Detalhes da modelagem, calibração e validação contra as tensões medidas no
esquemático: [docs/MODELO.md](docs/MODELO.md).

## Interface

![Interface](docs/img/gui.png)

Desenhada a partir do painel do 25L15: bandeja verde martelada com paredes
douradas, serigrafia dourada, knobs chicken-head pretos e chave POWER ON
(desligada = bypass). Tudo é desenhado em vetor/procedural, então fica nítido
em qualquer tamanho (a janela é redimensionável). Os ajustes de estúdio
(nível de entrada/saída, carga e oversampling) ficam nas plaquinhas de
alumínio abaixo do painel. Duplo clique num knob volta ao padrão.
Fontes: Archivo Black (OFL) e Yellowtail (Apache 2.0), em `plugin/fonts/`.

## Controles

- **Input level**: ganho digital antes do amp (0 dBFS = 2 V de pico no jack). Um
  captador single-coil vintage dá ~0,2–0,4 V de pico; um DI gravado com pico em
  −12 dBFS já equivale a 0,5 V. Se o DI estiver muito quente, baixe aqui.
- **Volume**: pot de 1 MΩ na grade de V2a.
- **Bass / Treble**: controles reais do laço de realimentação.
- **Contour**: corte de médios (.0047 + reostato 250k no meio da ponte 220k/220k).
- **Hi Cut**: corte de agudos (reostato 1M + .001 no topo do Volume).
- **Power**: chave POWER ON. Desligada, o plugin passa o sinal seco (bypass).
- **Output load**: carga resistiva de 8 Ω (padrão) ou carga reativa do JBL D130.
  A saída é sempre a tensão no secundário do trafo, sem emulação de gabinete:
  use um IR ou plugin de falante depois.
- **Output**, **Oversampling** (1x / 2x / 4x).

## Compilar

Requer CMake ≥ 3.22 e um compilador C++17. O JUCE é baixado automaticamente.

```bash
cmake -S . -B build -DCMAKE_BUILD_TYPE=Release
cmake --build build --config Release
```

Os binários ficam em `build/plugin/Standel25L15_artefacts/`.
Também há builds automáticos (Windows, macOS, Linux) na aba *Actions* do GitHub.

### Ferramenta de teste offline

```bash
cmake -S . -B build -DSTANDEL_BUILD_PLUGIN=OFF && cmake --build build
./build/standel_cli dc                     # ponto de operação DC vs. esquemático
./build/standel_cli ac --input 1 --vol1 5  # 440 Hz @ 1,8 Vrms (teste do esquemático)
./build/standel_cli thd --input 1          # harmônicos vs. nível
./build/standel_cli bench                  # custo de CPU
./build/standel_cli render di.wav out.wav --input 1 --vol1 6 --bass 5 --treble 5
```
