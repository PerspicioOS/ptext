# Changelog

## 0.1.4 — 2026-12-30

- `ptext --line <número> arquivo` abre o arquivo nesta linha, também com o PText já aberto e em arquivos muito grandes. O `.desktop` declara `X-Perspicio-OpenLine=true`, para outros aplicativos saberem que podem pedir.

## 0.1.3 — 2026-12-23

- Automated Debian builds and cryptographically verified build provenance.

## 0.1.2 — 2026-12-22

- Regularização da rastreabilidade entre código-fonte e pacote DEB.
- Versão corretiva sem alterações funcionais planejadas.

## 0.1.1 — 2026-12-21

O Textus agora se chama **PText**. Só a identidade mudou; interface, funções e ícone são os mesmos.

- Executável, pacote, `.desktop`, AppStream, manual e módulo QML com o nome `ptext`/`PText`.
- Configurações, recentes, sessão e cópias de recuperação do Textus são copiados na primeira abertura.
- O pacote substitui o `textus` sozinho; associações de arquivos passam para o PText.

## 0.1.0 — 2026-12-20

Primeira versão do Textus, o editor de texto do Perspicio OS.

### Motor
- Texto em `QTextDocument` (desfazer/refazer, cursores, Unicode) com layout próprio, linha por
  linha (`PlainLayout`), e vista própria (`EditorView`, `QQuickPaintedItem`): só o que aparece
  na tela é medido e desenhado. O `TextEdit` do Qt Quick foi medido e descartado (1 MB: ~140 MB e
  ~370 ms por tecla; o Textus: ~8 MB e ~1 ms).
- Destaque incremental com o KSyntaxHighlighting (387 linguagens), em fatias de até 6 ms,
  começando pela tela; cada tecla recolore só o que muda.
- Abrir e salvar em threads de trabalho; pesquisa e substituição também, com limite de tempo.
- Modo de visualização para arquivos acima de 32 MB (índice de linhas, leitura sob demanda) e
  para binários.

### Recursos
- Abas, arquivos recentes, sessão, reabrir aba fechada, arrastar e soltar, janela única
  (`--wait`, `--new-instance`).
- Edição de linhas, indentação, maiúsculas/minúsculas, espaços no fim, tabulações em espaços.
- Pesquisa/substituição com expressões regulares e contagem.
- Codificações e finais de linha preservados e trocáveis na barra de status.
- Gravação atômica, links e permissões preservados, alterações externas detectadas, conflitos
  perguntados, bloqueio de salvar por cima quando a decodificação não é exata.
- Recuperação automática (também ao receber SIGTERM/SIGHUP).
- Configurações (Aparência, Editor, Comportamento, Sobre), tema claro/escuro, transparência e
  desfoque da Perspicio UI.
- `.desktop`, tipos MIME, AppStream, ícone (SVG + PNGs), manual `textus(1)`, pacote Debian.
