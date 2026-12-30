# PText 0.1.1 — Relatório de arquitetura

> Relatório feito na versão 0.1.0, quando o aplicativo se chamava Textus. A 0.1.1 muda só a identidade
> (nome PText); as capturas de tela e os números são daquela versão.

## 1. Visão geral

```
                  ┌──────────────────────── QML (qml/) ────────────────────────┐
                  │ Main.qml: janela GlassWindow, barra superior, menus,       │
                  │   atalhos, diálogos, fluxo de salvar/fechar               │
                  │ TabStrip · EditorPane · SearchBar · StatusBar · Settings   │
                  │ controls/ (componentes locais) · dialogs/                 │
                  └───────────────┬──────────────────────────┬────────────────┘
          singletons QML          │                          │ itens C++
  Documents · Settings · Recovery │                          │ EditorView · LargeFileView
  PTextApp                        ▼                          ▼          (src/ui)
┌──────────────────────── src/app (QObject, sem desenho) ──────────────────────────┐
│ DocumentManager (abas, recentes, sessão)   Document (um arquivo aberto)          │
│ FileWatcher (alterações externas)          SearchController (pesquisa/substituir)│
│ RecoveryManager (cópias periódicas)        SingleInstance (janela única)         │
│ Settings (preferências XDG)                PTextApp (integração com o sistema)   │
└───────────────────────────────┬──────────────────────────────────────────────────┘
                                ▼
┌──────────────────── src/core — biblioteca ptextcore (sem interface) ─────────────┐
│ encoding (detecção, conversão exata, finais de linha)   fileio (ler, gravar)    │
│ plainlayout (layout por linha)   highlighter (KSyntaxHighlighting incremental)   │
│ searchengine   textoperations   textstats   linefileindex   recoverystore        │
└──────────────────────────────────────────────────────────────────────────────────┘
```

Responsabilidades separadas como pedido: gerenciamento de documentos (`Document`), de abas
(`DocumentManager`), operações de arquivo (`fileio`, `encoding`), motor de edição (`PlainLayout`
+ `EditorView` sobre `QTextDocument`), destaque (`highlighter`), pesquisa (`searchengine` +
`SearchController`), recuperação (`recoverystore` + `RecoveryManager`), configurações
(`Settings`), integração com o sistema (`PTextApp`, `SingleInstance`, `main.cpp`, `data/`) e
interface (`qml/`). O núcleo é uma biblioteca estática sem nada de interface, testada à parte.

Tamanho: ~8 200 linhas de C++ (cabeçalhos incluídos) e ~2 650 de QML, sem contar ~1 900 linhas de testes.

## 2. Escolha do motor de edição

### Alternativas avaliadas

| Alternativa | Avaliação |
|---|---|
| `TextEdit` do Qt Quick (QQuickTextEdit + QTextDocument com o layout padrão) | **Medido e descartado.** O layout padrão (molduras, `QTextDocumentLayout`) mede o documento inteiro. Com 1 MB de C++: ~142 MB de memória a mais e ~370 ms por tecla; com 10 MB, ~1,4 GB. Com destaque, 1 MB não terminou de abrir em 5 minutos. |
| `QPlainTextEdit` (Qt Widgets) | Rápido (layout por bloco), mas é um widget: não entra numa janela QML/Perspicio UI sem gambiarras (QQuickWidget invertido, duas pilhas de desenho) e quebraria a identidade visual. |
| KTextEditor (o componente do Kate) | Maduro, mas também é Qt Widgets e puxa boa parte do KDE Frameworks (KIO, KParts, Sonnet…): dependência desproporcional para um editor minimalista em QML. |
| Motor próprio do zero (buffer, desfazer, cursores) | Vedado pelo pedido e desnecessário. |
| **`QTextDocument` + layout próprio por linha + vista própria** | **Escolhido.** |

### A solução

- **Modelo: `QTextDocument`** (Qt, maduro): armazenamento do texto, desfazer/refazer com
  agrupamento, `QTextCursor` (movimentos por palavra, seleção, inserção), Unicode completo
  (pares substitutos, combinação, bidirecional via `QTextLayout`).
- **Layout: `PlainLayout`** (~310 linhas), uma `QAbstractTextDocumentLayout` no espírito do
  `QPlainTextDocumentLayout` do Qt: cada linha do arquivo (bloco) só é medida quando aparece ou o
  cursor passa por ela; todas as linhas visuais têm a mesma altura. A rolagem é por "bloco do topo
  + deslocamento", como no `QPlainTextEdit`, então nada depende do tamanho do arquivo. Com quebra
  automática, as linhas fora da tela têm a altura estimada pela largura (fonte monoespaçada).
- **Vista: `EditorView`** (`QQuickPaintedItem`, o mesmo tipo do `TerminalView` do Vox): desenha só
  os blocos visíveis com `QTextLayout::draw` (seleção, linha atual, ocorrências, cursor,
  numeração) e trata teclado, mouse, roda e **métodos de entrada** (pré-edição, teclas mortas,
  CJK via `inputMethodEvent/Query`). Uma vista para todas as abas: trocar de aba troca o documento
  e restaura cursor e rolagem, sem textura extra por aba.
- **Destaque: KSyntaxHighlighting** (KDE Frameworks 6, MIT), por meio do `Highlighter`, que usa a
  API `AbstractHighlighter` em vez do `QSyntaxHighlighter`. O `QSyntaxHighlighter` recolore o
  documento inteiro ao abrir (sincronamente) e guarda formatos em `QTextLayout` por linha (memória).
  O `Highlighter` guarda, por linha, só o estado e trechos `{início, tamanho, id}`; processa em
  fatias de até 6 ms no ócio, a tela primeiro; ao digitar, refaz a linha e segue só enquanto o
  estado muda (abrir/fechar comentários), retomando do ponto certo se for interrompido.

### Medições que decidiram (protótipos, Qt 6.8.2, 2 núcleos, renderização por software)

| | TextEdit do Qt Quick | QTextDocument + layout por linha (o do PText) |
|---|---|---|
| Abrir 1 MB | — | 66 ms, ~8 MB |
| Memória com 1 MB | +142 MB | +8 MB |
| Tecla com 1 MB | ~370 ms | ~0,004 ms (inserção) + ~1 ms (desenho da tela) |
| Abrir 10 MB | +1,4 GB | 1,1 s, ~100 MB |
| Abrir 100 MB | inviável | 15,5 s, ~815 MB → por isso o modo de visualização |

### Critérios pedidos

- **Desempenho / documentos grandes**: custo por tecla e por quadro independe do tamanho
  (medições em [DESEMPENHO.md](DESEMPENHO.md)); abertura em thread de trabalho.
- **Memória**: ~2 bytes por caractere + dados por linha; layouts só das linhas visíveis.
- **Compatibilidade com QML**: item QML nativo (`EditorView`), propriedades e sinais ligados ao QML.
- **Unicode**: `QTextDocument`/`QTextLayout` (HarfBuzz); testado com acentos, CJK, emoji,
  combinação e pré-edição.
- **Manutenção**: o código próprio do motor é a vista, o layout e a vista de arquivos grandes (~2 400 linhas); armazenamento, desfazer,
  cursores, forma do texto e definições de linguagem vêm de bibliotecas mantidas (Qt, KDE).
- **Licenciamento**: Qt (LGPL-3.0, ligação dinâmica) e KSyntaxHighlighting (MIT) são compatíveis
  com o código MIT do PText. Ver [DEPENDENCIAS.md](DEPENDENCIAS.md).
- **Complexidade**: uma camada a mais que o `TextEdit`, justificada pelos números acima.

### Limites por tamanho (`Document`)

| Tamanho | Comportamento |
|---|---|
| até 8 MB | edição completa com destaque |
| 8 a 32 MB | edição completa, destaque desligado (aviso na janela) |
| acima de 32 MB | modo de visualização (só leitura, rápido); "Editar mesmo assim" até 256 MB |
| binário | aviso; "Ver mesmo assim" abre o modo de visualização (Latin-1, controles como ␀ ␛) |

O modo de visualização (`LineFileIndex` + `LargeFileView`) guarda só o deslocamento de cada linha
e lê do disco as linhas visíveis. O arquivo **não** é mapeado na memória de propósito: se outro
programa o encurtasse, um mapeamento derrubaria o PText (SIGBUS); a leitura comum só devolve
menos dados (há teste para isso).

## 3. Fluxos principais

### Abrir
`DocumentManager::openFile` → já aberto? seleciona a aba (compara também o caminho canônico, para
links) → `Document::open` → thread de trabalho: `FileIO::load` (lê, detecta e decodifica, confere
pela volta, analisa finais de linha) → monta o `QTextDocument` na própria thread e o move para a
thread da interface → `finishLoad` instala `PlainLayout` e `Highlighter`, detecta a linguagem
(nome, depois conteúdo/MIME) e avisa a vista.

### Codificação sem perda
`Encoding::decode` decodifica e **codifica de volta**: se os bytes não forem idênticos ao arquivo,
o documento fica marcado como "com perda" e salvar por cima é bloqueado (aviso + "Salvar
como…" ou trocar a codificação). Também bloqueia U+2029/U+FDD0/U+FDD1, que o `QTextDocument`
transformaria em quebra de linha. Windows-1252 é implementado no próprio PText (não depende do
ICU), com os cinco bytes indefinidos mapeados como o WHATWG, para a volta ser exata.
Ao salvar, um caractere que não existe na codificação gera aviso com o caractere e a linha.

### Salvar
`Document::save` → confere: sem nome (pede "Salvar como"), arquivo somente leitura, documento com
perda, **conflito** (arquivo mudou no disco: compara tamanho/data/inode e, se diferente, o SHA-1
do conteúdo) → texto (`toRawText`, que preserva espaço não separável) → final de linha original →
codificação → thread de trabalho: `FileIO::save` (`QSaveFile`: temporário + `fsync` + renomeação;
segue links simbólicos gravando no destino; preserva permissões; recusa pastas, dispositivos e
canais) → só marca "salvo" se o texto não mudou durante a gravação.

### Alterações externas
`FileWatcher` (`QFileSystemWatcher`) observa os arquivos e as pastas deles (programas que salvam
por renomeação trocam o arquivo e o aviso se perderia), com espera de 250 ms. A janela também
confere tudo ao voltar a ficar ativa. `Document::checkDisk` distingue alterado / sumido (movido,
renomeado ou excluído) / só "touch" (mesmo conteúdo). A janela mostra um aviso com
"Recarregar / Manter o meu" ou "Salvar de novo / Salvar como"; um arquivo que sumiu deixa o
documento como não salvo, para fechar perguntar.

### Fechar
Fila em `Main.qml`: para cada documento alterado, seleciona a aba e pergunta Salvar / Não salvar /
Cancelar; salvar pode passar por "Salvar como", conflito ou problema de codificação; Cancelar
interrompe tudo. Vale para fechar aba, fechar todas, fechar as outras e sair.

### Recuperação
`RecoveryManager` copia, no intervalo configurado, cada documento alterado para
`~/.local/state/ptext/recovery/<sessão>/` (conteúdo UTF-8 + metadados: caminho, codificação,
final de linha, linguagem, cursor, retrato do disco). A trava da sessão guarda PID, hora de início
do processo e `boot_id` (um processo novo com o mesmo PID ou um computador reiniciado não
enganam). Ao abrir, sessões órfãs são oferecidas; recuperar recria as abas como "não salvas"
(o retrato do disco permite avisar se o arquivo mudou nesse meio-tempo). Fechamento normal apaga a
sessão; SIGTERM/SIGHUP (desligamento) fazem uma cópia imediata e mantêm as cópias.

### Janela única
`SingleInstance`: soquete local em `$XDG_RUNTIME_DIR` (só o usuário), mensagem JSON com caminhos
absolutos (resolvidos pelo processo que recebeu os argumentos), limite de 1 MB. Com `--wait`, o
soquete fica aberto até as abas pedidas fecharem. `--line` vai num campo `line`, que um PText mais
antigo ignora; o `DocumentManager` guarda o pedido até o arquivo terminar de ser lido. O `.desktop`
declara `X-Perspicio-OpenLine=true`, para outros aplicativos saberem que podem pedir uma linha.

## 4. Interface

- Janela `GlassWindow` (blur do KWin, cantos de 18, botões amarelo/verde/vermelho), `TitleBar` com
  o nome do documento, ponto de "não salvo", "+" e "⋯".
- Barra de abas abaixo da barra superior, aparece com dois documentos ou mais (como no Vox).
- `EditorPane`: aviso (um por vez, o mais importante), editor ou vista de arquivo grande,
  indicadores de rolagem finos, estados "abrindo/erro/binário", painel de pesquisa flutuante.
- Barra de status discreta; codificação, final de linha e linguagem clicáveis.
- Configurações no mesmo padrão do Vox (barra lateral, linhas com switch/seletor/passo).
- Cores do editor só com tokens do `Theme`: texto `text`, seleção `selected`, linha atual `hover`,
  numeração `subtext`, cursor `accent` (cor de destaque do sistema), ocorrências = `accent` com
  14% (claro) / 24% (escuro) de opacidade.

## 5. Decisões que pedem aprovação visual

1. **Opacidade padrão 86%** (o Vox usa 74%): o pedido diz que a transparência deve respeitar a
   legibilidade do texto. O mínimo continua 74% e o usuário escolhe.
2. **Cor das ocorrências da pesquisa** (acento a 14%/24%) e **cursor na cor de destaque**.
3. **Componentes novos** (descritos em [PERSPICIO-UI.md](PERSPICIO-UI.md)): `ChoiceDialog`
   (três respostas), `ListPickerDialog`, `Banner`, `StatusButton`, `GlyphToggle`, `ScrollTrack`.
4. **Barra de abas só com 2+ documentos** (padrão do Vox), em linha própria abaixo da barra
   superior (o pedido separa barra superior e barra de abas).
