# PText 0.1.1 — Relatório de desempenho

> Relatório feito na versão 0.1.0, quando o aplicativo se chamava Textus. A 0.1.1 muda só a identidade
> (nome PText); as capturas de tela e os números são daquela versão.

## Ambiente (atenção)

**Não é o Dell Latitude 3400.** Contêiner com 2 núcleos, **sem GPU**, Qt 6.8.2, Xvfb (X11) a
1366 × 768, sem KDE Plasma e **sem Wayland**. Todas as medições usam **renderização por
software**, de dois jeitos (distinguidos nas tabelas):

- **OpenGL pelo Mesa llvmpipe**: o caminho padrão do Qt Quick, mas com o OpenGL feito na CPU.
- **Renderização por software do Qt Quick** (`QT_QUICK_BACKEND=software`).

**Não houve medição com aceleração gráfica** (não há GPU aqui). Os números servem para comparar
alternativas e achar gargalos; no Dell, com a Intel UHD 620, precisam ser medidos de novo
(roteiro no fim). Build Release. Cada número é a **mediana de 5 execuções** (memória e CPU:
mediana de 3); os valores de cada execução estão nos registros.

Ferramentas, ambas no repositório:
- `bench/ptextbench.cpp` (`-DPTEXT_BUILD_BENCH=ON`): o motor sem janela.
- `bench/gui-bench.py`: o aplicativo de verdade, com a variável `PTEXT_BENCH_PROBE` (só para
  medição: imprime a hora do primeiro quadro, ou do documento aberto e desenhado, e sai).

## 1. Aplicativo (janela, QML, Perspicio UI)

Tempo do `exec` até o quadro desenhado. Arquivos já no cache do sistema.

| Medição | OpenGL (llvmpipe) | Software do Qt Quick | Meta |
|---|---:|---:|---|
| Inicialização (até o primeiro quadro) | 233 ms | 122 ms | < 1 s ✅ |
| Abrir 1 MB de C++ (aberto, colorido na tela, desenhado) | 270 ms | 164 ms | "praticamente instantâneo" ✅ |
| Abrir 10 MB | 1 311 ms | 1 269 ms | "poucos segundos" ✅ |
| Abrir 50 MB (modo de visualização) | 256 ms | 127 ms | — |
| Abrir 100 MB (modo de visualização) | 258 ms | 115 ms | "controlado e responsivo" ✅ |

Os 10 MB abrem em thread de trabalho: a janela continua respondendo (mostra "Abrindo…"). 50 e
100 MB passam do limite de 32 MB e abrem no modo de visualização (só o índice de linhas); a
pesquisa em todo o arquivo de 100 MB (75 072 ocorrências) terminou em menos de 3 s, sem travar.

### Memória e CPU ocioso

| Situação | RSS (llvmpipe) | PSS (llvmpipe) | CPU ocioso |
|---|---:|---:|---:|
| Documento vazio | 178 MB | 174 MB | 2,3 % |
| 5 documentos pequenos (~14 KB) | 187 MB | 183 MB | 2,7 % |
| 10 documentos pequenos | 188 MB | 184 MB | 2,4 % |
| Arquivo de 10 MB aberto para edição | 320 MB | 316 MB | 0,0 % |
| Arquivo de 100 MB (visualização) | 192 MB | 188 MB | 0,0 % |
| **Documento vazio, software do Qt Quick** | **77 MB** | **74 MB** | **0,6 %** |
| 1 documento pequeno, software do Qt Quick | 80 MB | 77 MB | 0,8 % |

**De onde vêm os ~100 MB a mais com llvmpipe**: do próprio driver OpenGL por software do Mesa
(`libLLVM` sozinho = 52 MB residentes, mais o gallium e os buffers do rasterizador). No Dell, o
driver da Intel (iris) não usa o LLVM para desenhar. O PText em si fica em **~77 MB com um
documento**, abaixo da meta de 100 MB. Além disso, o Qt deste ambiente não é compartilhado com
outros programas (PSS ≈ RSS); no Debian com Plasma as bibliotecas Qt já estão na memória e o PSS
fica menor.

**CPU ocioso**: o que gasta é o cursor piscando (um quadro a cada ~0,5 s). Com llvmpipe cada
quadro é desenhado pela CPU (2,3 %); com o software do Qt Quick, só o pedaço que muda (0,6 %).
Nas medições de 10 MB e 100 MB o editor não estava com o foco (o arquivo terminou de abrir depois que a janela apareceu, sem gerenciador de janelas para devolver o foco), então o cursor não piscava: 0,0 %. Com "reduzir animações"
do sistema o cursor não pisca.

### Comparação com o KWrite (mesmo ambiente)

Tempo até a janela ficar visível (o mesmo método para os dois), com um arquivo de 14 KB:

| | Mediana | Execuções |
|---|---:|---|
| PText (então Textus 0.1.0) | **197 ms** | 570, 197, 196, 162, 206 |
| KWrite 23.08 (KF5, Qt 5) | 249 ms | 251, 277, 229, 249, 236 |

Memória com um arquivo pequeno: KWrite RSS 119 MB / PSS 96 MB, dos quais 39 MB do `libLLVM`
(llvmpipe) — ou seja, ~80 MB sem o driver, parecido com o PText. CPU ocioso do KWrite: 0,2–0,3 %.

Ressalvas: é o KWrite do Ubuntu 24.04 (KF5/Qt 5), não o KF6 do Debian 13. O tempo "até a janela
visível" do KWrite não inclui terminar de abrir arquivos grandes, então não comparamos 10 MB.
O **Kate** não abriu neste ambiente, então não entrou na comparação.

## 2. Motor (ptextbench, sem janela)

| Medição | Mediana |
|---|---:|
| Abrir 1 MB (ler, decodificar, montar o documento, medir a primeira tela) | 70 ms |
| Abrir 10 MB | 897 ms |
| Abrir 50 MB ("Editar mesmo assim") | 5 488 ms |
| Pesquisa simples em 10 MB (160 088 ocorrências) | 31 ms |
| Expressão regular em 10 MB (40 022 ocorrências) | 17 ms |
| Palavras completas em 10 MB (80 044 ocorrências) | 21 ms |
| Substituir todas: 16 008 ocorrências em 1 MB (um passo de desfazer) | 51 ms |
| Carregar as 387 linguagens do KSyntaxHighlighting | 3 ms |
| Destaque de 1 MB de C++: primeira tela / documento todo | 0,5 ms / 133 ms |
| Destaque de 8 MB de C++: primeira tela / documento todo | 0,8 ms / 1 157 ms |
| Maior fatia de destaque no ócio (interface livre entre as fatias) | 6–7 ms |
| Tecla + recolorir a tela, 8 MB com destaque (200 teclas, inclui abrir `/*`) | mediana 0,026 ms, pior 0,16 ms |
| Desenhar uma tela inteira em pontos diferentes de 10 MB (rolagem) | mediana 0,87 ms, pior 2,0 ms |
| Tecla + desenhar a tela, 10 MB | mediana 0,83 ms, pior 28,9 ms (a primeira tecla, que monta caches) |

"Documento todo" é a soma das fatias: o destaque completo de 8 MB leva ~1,2 s, mas em pedaços de
no máximo ~7 ms, com a tela já colorida em menos de 1 ms.

## 3. Gargalos encontrados pelas medições e corrigidos

| Problema | Antes | Depois |
|---|---|---|
| `TextEdit` do Qt Quick como motor (protótipo) | 1 MB: +142 MB e ~370 ms por tecla | motor próprio: +8 MB, ~1 ms |
| Índice do modo de visualização: procurava `\r` até o fim do bloco de 4 MB a cada linha | 100 MB: ~20 % em 15 s (build de depuração) | 100 MB: ~0,1–0,3 s |
| Destaque: depois de convergir, varria o resto do documento a cada tecla | 8 MB: ~7 ms por tecla | 0,026 ms |

## 4. Aprendizados do Vox aplicados

- Mesmo tipo de vista do Vox (`QQuickPaintedItem`), que se mostrou leve no UHD 620.
- Nada de reconstruir a interface por alteração: uma vista para todas as abas, só a área visível
  é medida e desenhada, atualizações agrupadas (`scheduleUpdate`).
- Trabalho pesado fora da thread da interface (abrir, salvar, contar ocorrências) ou em fatias
  curtas (destaque).

## 5. Roteiro para medir no Dell

```sh
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release -DPTEXT_BUILD_BENCH=ON && cmake --build build
./build/ptextbench 5
python3 bench/gui-bench.py ./build/ptext ~/pasta-com-os-arquivos 5
```

O `gui-bench.py` espera na pasta: `codigo-1MB.cpp`, `codigo-10MB.cpp`, `codigo-50MB.cpp`,
`servidor-100MB.log` e `pequeno0.cpp` a `pequeno9.cpp` (qualquer conteúdo; os usados aqui eram
cópias de `src/core/encoding.cpp`). Medir com o Plasma em Wayland, com e sem
`QT_QUICK_BACKEND=software`, e comparar com `kwrite` e `kate` do próprio Debian 13.
