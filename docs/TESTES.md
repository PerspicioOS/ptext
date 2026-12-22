# PText 0.1.1 — Relatório de testes

> Relatório feito na versão 0.1.0, quando o aplicativo se chamava Textus. A 0.1.1 muda só a identidade
> (nome PText); as capturas de tela e os números são daquela versão.

## Ambiente em que os testes rodaram

O ambiente de desenvolvimento **não é** o notebook de referência:

- Contêiner Linux (Ubuntu 24.04), 2 núcleos, **sem GPU**, sem KDE Plasma e **sem Wayland**.
- Qt **6.8.2** (a mesma versão do Debian 13) vindo do conda-forge, porque o Ubuntu 24.04 só tem
  Qt 6.4; **KSyntaxHighlighting 6.9** compilado do código-fonte oficial do KDE (o Debian 13 tem a
  6.13, mesma API); **Perspicio UI 0.1.0** compilado do repositório `PerspicioOS/perspicio-ui`,
  sem o desfoque (o KWin não existe aqui).
- Interface testada num servidor X virtual (Xvfb, 1366 × 768 como a tela do Dell, com xcompmgr
  para a transparência), **sem gerenciador de janelas**, como usuário comum (não root).

Por isso, o que depende do KWin, do Wayland ou da GPU **não foi verificado** (lista no fim).

## 1. Testes automáticos (QtTest + CTest)

`ctest --test-dir build` — **11 conjuntos, 164 verificações, todas passando** (build Release,
como usuário comum; os conjuntos de interface rodam sem tela, `QT_QPA_PLATFORM=offscreen`).

| Conjunto | Verif. | O que cobre |
|---|---:|---|
| `tst_encoding` | 25 | Detecção (UTF-8, BOMs, UTF-16 sem BOM, Latin-1 × Windows-1252, binário); ida e volta **byte a byte** em 7 codificações; todos os 255 bytes de Latin-1/1252; UTF-8 inválido = "com perda"; BOM duplo preservado; posição do caractere que não cabe; finais de linha; caracteres perigosos para o QTextDocument |
| `tst_fileio` | 26 | **Abrir e salvar sem alterar devolve os mesmos bytes** (12 arquivos: LF, CRLF, CR, BOM, sem quebra no fim, vazio, Latin-1, 1252, UTF-16 LE/BE, espaços no fim, espaço não separável e U+2028); gravação atômica sem sobras; permissões 0750 preservadas; arquivo novo 0644; **link simbólico continua link** e o destino é gravado; link quebrado; somente leitura recusado sem tocar no original; pasta sem permissão; caminho com espaços, aspas, `$(id)`, acentos e CJK; pasta, inexistente e FIFO recusados; limite de tamanho; retrato do disco; finais misturados |
| `tst_textops` | 10 | Duplicar, excluir, mover linhas, indentar/desindentar (espaços e tabulação), maiúsculas/minúsculas (inclui "ß" → "SS"), espaços no fim, tabulações em espaços; cada operação é **um passo de desfazer** |
| `tst_search` | 14 | Simples, maiúsculas, palavras completas com acentos, expressões regulares (inclui `^` por linha e casar entre linhas), vazias ignoradas, **expressão inválida** (mensagem), **expressão catastrófica** `(a+)+b` não trava, cancelamento, limite de tempo, limite de ocorrências, `\1 \n \t \\` na substituição |
| `tst_highlighter` | 10 | Cores em C++; **fatias de tempo** num documento de 40 000 linhas (cada fatia < 60 ms, pedido 5 ms); editar recolore **só a linha alterada**; abrir/fechar comentário propaga e para; **trabalho interrompido não se perde** (regressão); trocar o tema mantém as cores (regressão); desligado; colorir a tela sem passar do pedido |
| `tst_layout` | 9 | Uma linha visual por bloco sem quebra; quebra exata e estimativa; **a fonte do documento segue o layout** (regressão) sem marcar alteração; cursor sobe/desce; edição invalida só o bloco; espaçamento entre linhas sem mexer no desfazer; 200 000 linhas baratas |
| `tst_linefileindex` | 11 | LF, CRLF, CR, vazio; **CRLF partido entre dois blocos de leitura**; UTF-16 com BOM, 1252, UTF-8 com BOM; linha gigante cortada; pesquisa e cópia; **arquivo encurtado por outro programa** não derruba |
| `tst_recovery` | 6 | Pasta 0700 e arquivos 0600; fim normal apaga tudo; **sessão de processo morto é encontrada**; sessão viva é ignorada e não é apagada; computador reiniciado detectado |
| `tst_document` | 31 | **Abrir e salvar sem alterar** (10 arquivos, inclui largura dupla e acentos combinados); editar e salvar mantendo CRLF; **conflito nunca silencioso** (só sobrescreve com confirmação); "touch" não é conflito; alteração e exclusão externas; "manter o meu"; somente leitura (salvar recusado, "Salvar como" funciona); arquivo com perda não sobrescreve e reabrir com a codificação certa resolve; U+2029 protegido; finais misturados unificados; trocar codificação e final de linha; erro de codificação ao salvar; detecção de linguagem (extensão, `#!/bin/bash`, manual, automática); binário (nunca grava); **arquivo de 32 MB no modo de visualização** com pesquisa; caminho novo só criado ao salvar; abas (sempre há um documento, substituir o "Sem título" vazio, mesmo arquivo por link, mover, fechar, reabrir); recentes (limite, zero desliga); pesquisa e substituir todas (um passo de desfazer, grupos `\1`); estatísticas |
| `tst_settings` | 5 | Padrões, limites, persistência |
| `tst_editorview` | 17 | A vista de verdade numa janela sem tela: digitar com acentos, CJK e emoji (Backspace apaga o emoji inteiro); **método de entrada** (pré-edição + composição "~" → "ã"); Enter mantém indentação; Tab e Backspace inteligentes; Tab/Shift+Tab em várias linhas; Home inteligente; seleção por palavra, Ctrl+Z, Ctrl+Y, Ctrl+Shift+Z; área de transferência (CRLF do Windows vira uma quebra); operações de linha; coluna desejada ao subir/descer; posição ↔ retângulo do cursor; rolagem e desenho com e sem quebra em 5 000 linhas; **digitar com desenho num documento de 1,6 MB: 6 ms por tecla** (build de depuração); fonte/tema/espaçamento não mexem no desfazer; trocar de documento restaura o cursor |

Os testes encontraram e ajudaram a corrigir bugs reais antes da entrega: UTF-8 inválido não era
detectado (`QStringDecoder::decode` é preguiçoso e o resultado era descartado); cores sumiam ao
trocar o tema; a fonte do editor era ignorada pelo `QTextLayout` de bloco; e o destaque podia
perder trabalho interrompido.

## 2. Testes manuais da interface (Xvfb, xdotool, capturas em `docs/images/`)

| Teste | Resultado |
|---|---|
| Abrir sem arquivo: documento "Sem título" vazio, pronto para digitar | ✅ |
| Digitar acentos, ç, €, CJK pela simulação de teclado | ✅ (com intervalo ≥ 30 ms entre teclas; abaixo disso o próprio xdotool perde caracteres ao remapear teclas — limitação da ferramenta, não do PText) |
| Ponto de "não salvo" no título e nas abas; título da janela com "•" | ✅ |
| Barra de abas, troca, fechar, ícone de "não salvo" | ✅ |
| Pesquisa (Ctrl+F), contagem "3 de 36", próxima/anterior, destaque de todas | ✅ |
| Substituir (Ctrl+H) com a segunda linha do painel | ✅ |
| Fechar com alterações: Salvar / Não salvar / Cancelar | ✅ |
| Menu principal cabe na janela padrão (foi reorganizado depois do teste) | ✅ |
| Seletor de linguagem com busca; menus de codificação e final de linha | ✅ |
| Configurações: quatro páginas | ✅ |
| Tema escuro (cores Breeze Dark no código) | ✅ |
| Aviso de alteração externa (Recarregar / Manter o meu) | ✅ |
| Arquivo de 100 MB: modo de visualização, pesquisa em todo o arquivo (75 072 ocorrências) | ✅ |
| Arquivo binário: aviso e "Ver mesmo assim" | ✅ |
| **Recuperação após `kill -9`** (cópia automática a cada 5 s no teste): diálogo na abertura seguinte, texto e cursor restaurados | ✅ |
| **Recuperação após SIGTERM** logo depois de digitar (antes de qualquer cópia automática) | ✅ |
| Teclas não vazam para o editor com um diálogo aberto | ✅ (bug encontrado neste teste e corrigido) |
| Ir para a linha (Ctrl+G) | ✅ |
| `ptext --help` / `--version` sem tela; opção inválida | ✅ |
| Recusa a rodar como root, sugerindo `sudoedit` | ✅ |
| Argumento com espaços, acentos, `$(touch …)` e `; rm -rf`: tratado só como nome (nada executado) | ✅ |
| Janela única: segundo `ptext arquivo` vira aba na mesma janela; o segundo processo termina | ✅ |
| `--wait` só termina quando a aba é fechada | ✅ |
| `.desktop` (`desktop-file-validate`) e AppStream (`appstreamcli validate`) | ✅ válidos |
| Pacote-fonte Debian (`dpkg-buildpackage -S`) e lintian | ✅ (só aviso de Standards-Version 4.7.0, que o lintian do Ubuntu 24.04 ainda não conhece) |
| Instalação simulada (`cmake --install` com DESTDIR): binário, .desktop, ícones, metainfo, manual | ✅ |

Atalhos de janela (Ctrl+N, Ctrl+F, Ctrl+H, Ctrl+G, Ctrl+W, Esc…) funcionaram **depois de dar o
foco à janela pelo xdotool**: sem gerenciador de janelas, o Qt não considera a janela ativa e os
atalhos de janela não disparam (o texto digitado chega ao editor mesmo assim). No Plasma a
janela é ativada ao abrir.

## 3. O que NÃO foi testado (e por quê)

- **KDE Plasma, Wayland, KWin**: não existem neste ambiente. Desfoque real, sombra e
  comportamento da janela no compositor, atalhos globais do Plasma e o diálogo de arquivos do KDE
  (aqui aparece o diálogo QML padrão do Qt) precisam ser conferidos no Dell.
- **GPU Intel UHD 620**: toda a renderização aqui é por software.
- **Métodos de entrada reais** (IBus/Fcitx, teclas mortas do teclado ABNT2): testados por eventos
  sintéticos (`QInputMethodEvent`) e pela simulação de teclado do X, não com um IME instalado.
- **Queda durante a gravação do arquivo**: a gravação é atômica (`QSaveFile`), coberta por teste de
  "sem sobras" e de recusa sem tocar no original; não foi simulado o corte de energia no meio do
  `rename` (o próprio sistema de arquivos garante a atomicidade).
- **Abrir pelo Fine**: o Fine abre arquivos pelo aplicativo padrão (`.desktop` + MIME); o `.desktop`
  do PText foi validado e aceita `%F`, mas o Fine não foi executado aqui.
- **Leitores de tela**: a vista do editor tem nome e papel acessíveis, mas não expõe o texto para
  leitores de tela (ver [LIMITACOES.md](LIMITACOES.md)).
- **Pacote .deb**: não foi possível gerar aqui (ver [LIMITACOES.md](LIMITACOES.md)).
- **Kate**: não abriu neste ambiente (KF5 do Ubuntu); a comparação foi só com o KWrite.

## 4. Roteiro para conferir no Dell (Debian 13 + Plasma 6.3 + Wayland)

1. `ctest --test-dir build --output-on-failure` (devem passar os 11).
2. Abrir sem arquivo e digitar com o teclado ABNT2 (acentos por tecla morta: ´ ~ ^ ` ¨ e ç).
3. Conferir desfoque/transparência a 86% e a 74%, tema claro/escuro do sistema e cor de destaque.
4. Abrir `codigo-10MB.cpp`, rolar rápido, digitar; abrir um log de 100 MB e pesquisar.
5. Editar um arquivo no PText e alterá-lo em outro editor (aviso); apagá-lo pelo Fine (aviso).
6. Digitar sem salvar, `killall -9 ptext`, abrir de novo (recuperação).
7. Fine → botão direito → Abrir com → PText; e Configurações › Comportamento › Editor padrão.
8. `SUDO_EDITOR="ptext --wait" sudoedit /etc/hosts`.
