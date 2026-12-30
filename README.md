# PText

**Native, lightweight and minimalist text editor for Perspicio OS.**

O PText é o editor de texto do Perspicio OS: simples para uma anotação, eficiente para um
arquivo de configuração e capaz o bastante para código. Fica entre o Bloco de Notas do Windows e
o Kate do KDE. Não é uma IDE nem um processador de textos.

![PText](docs/images/ptext-principal.png)

- Versão: **0.1.4** · Licença: **MIT** · Plataforma: Linux (referência: Debian 13 + KDE Plasma/Wayland)
- Feito em C++17, Qt 6 e QML, com a aparência da **Perspicio UI** (Liquid Glass)
- Quarto aplicativo nativo do ecossistema, depois do Fine, do PImage e do Vox

## O que ele faz

- **Abre pronto para escrever**: sem tela de boas-vindas; documentos novos se chamam "Sem título".
- **Abas** com ícone do tipo de arquivo, ponto de "não salvo", botão de fechar, arrastar para
  reordenar, botão do meio fecha. Abrir um arquivo já aberto só seleciona a aba dele (também por link simbólico).
- **Arquivos**: novo, abrir (vários), salvar, salvar como, salvar todos, fechar, fechar todas,
  reabrir aba fechada, recarregar do disco, recentes, arrastar arquivos para a janela.
- **Edição**: desfazer/refazer, área de transferência (também a seleção do botão do meio),
  duplicar/excluir/mover linhas, indentação (Tab/Shift+Tab com várias linhas), indentação
  automática, Home inteligente, maiúsculas/minúsculas, remover espaços no fim das linhas,
  tabulações em espaços, ir para a linha (`linha` ou `linha:coluna`).
- **Destaque de sintaxe** para 387 linguagens (KSyntaxHighlighting, o mesmo do Kate), com
  detecção pelo nome e pelo conteúdo (ex.: `#!/bin/bash` sem extensão) e escolha manual com busca.
  Cores Breeze claras ou escuras, conforme o tema. Incremental: nunca recolore o documento inteiro.
- **Pesquisa e substituição** num painel compacto: maiúsculas/minúsculas, palavras completas,
  expressões regulares (com `\1`, `\n` na substituição), contagem "3 de 36", todas as
  ocorrências destacadas, substituir todas num só passo de desfazer. Roda fora da thread da
  interface, com limite de tempo: expressão cara ou errada nunca trava a janela.
- **Codificações**: UTF-8 (com e sem BOM), UTF-16 LE/BE, ISO-8859-1, Windows-1252 e as demais do
  Qt/ICU. Finais de linha LF, CRLF e CR. Tudo é preservado ao salvar; trocar é pela barra de status.
- **Nunca perde dados em silêncio**: gravação atômica (QSaveFile + fsync), links simbólicos e
  permissões preservados, aviso quando outro programa altera, move ou apaga o arquivo, conflito
  perguntado antes de sobrescrever, bloqueio de salvar por cima quando a decodificação não é exata.
- **Recuperação automática** (não é salvamento automático): cópias locais, só do usuário, de
  tempos em tempos; oferecidas na próxima abertura depois de uma falha, `kill -9`, desligamento
  ou falta de energia.
- **Arquivos grandes**: acima de 32 MB, visualização rápida só para leitura (100 MB abre em
  ~0,3 s), com busca, cópia e "Editar mesmo assim" até 256 MB. Binários são detectados e só
  abrem para leitura se o usuário pedir.
- **Barra de status**: linha/coluna, seleção, palavras, caracteres, linguagem, codificação e final
  de linha (os três últimos clicáveis).
- **Uma janela só**: `ptext arquivo` com o PText aberto vira uma aba nova. `--wait` para
  `git commit`, `crontab -e` e `sudoedit`.
- **Privacidade**: nada de internet, telemetria, contas ou nuvem; nunca executa o conteúdo dos arquivos.

## Atalhos

| Atalho | Ação | Atalho | Ação |
|---|---|---|---|
| Ctrl+N | Novo documento | Ctrl+F / Ctrl+H | Localizar / Substituir |
| Ctrl+O | Abrir | F3 / Shift+F3 | Próxima / anterior ocorrência |
| Ctrl+S | Salvar | Ctrl+G | Ir para a linha |
| Ctrl+Shift+S | Salvar como | Ctrl+Tab / Ctrl+Shift+Tab | Próxima / aba anterior (também Ctrl+PgDown/PgUp) |
| Ctrl+Alt+S | Salvar todos | Ctrl++ / Ctrl+- / Ctrl+0 | Fonte maior / menor / normal (também Ctrl+roda) |
| Ctrl+W | Fechar aba | F11 | Tela cheia |
| Ctrl+Shift+T | Reabrir aba fechada | Ctrl+Q | Sair |
| Ctrl+Z | Desfazer | Ctrl+Shift+D | Duplicar linha |
| Ctrl+Shift+Z / Ctrl+Y | Refazer | Ctrl+Shift+K | Excluir linha |
| Ctrl+X / C / V | Recortar / Copiar / Colar | Alt+↑ / Alt+↓ | Mover linha |
| Ctrl+A | Selecionar tudo | Ctrl+] / Ctrl+[ | Aumentar / diminuir indentação |
| Esc | Fechar a pesquisa | Ctrl+U / Ctrl+Shift+U | MAIÚSCULAS / minúsculas |

Conflitos verificados: nenhum desses é atalho global padrão do KDE Plasma 6. Ctrl+Alt+S, Alt+↑/↓
e Ctrl+Shift+T só valem com a janela do PText ativa.

## Linha de comando

```sh
ptext                                   # documento vazio (ou a sessão anterior, se ligada)
ptext documento.txt                     # abre (caminhos relativos, com espaços e acentos)
ptext script.py arquivo2.json           # vários arquivos, uma aba cada
ptext --line 120 programa.cpp            # abre nesta linha, também com o PText já aberto
ptext --encoding windows-1252 antigo.txt
ptext --new-instance                    # outra janela
EDITOR="ptext --wait" git commit
SUDO_EDITOR="ptext --wait" sudoedit /etc/fstab   # arquivos do sistema, sem rodar como root
ptext --help ; ptext --version         # funcionam sem tela
```

Os argumentos são só dados: nada passa por shell. Um nome que ainda não existe abre vazio e é
criado ao salvar. O PText se recusa a abrir como root (use `sudoedit`, ou `--allow-root`).

## Compilar e instalar (Debian 13)

O PText usa o Perspicio UI instalado no sistema (`qml6-module-perspicio-ui` ≥ 0.1.0). Gere e
instale esse pacote primeiro, na pasta do `perspicio-ui`:

```sh
./build-deb.sh && sudo apt install ../qml6-module-perspicio-ui_*.deb
```

Depois, na pasta do PText:

```sh
./build-deb.sh                           # instala as dependências de compilação e gera o .deb
sudo apt install ../ptext_0.1.4_amd64.deb
```

Compilar sem empacotar:

```sh
sudo apt install cmake ninja-build qt6-base-dev qt6-declarative-dev libkf6syntaxhighlighting-dev \
    qml6-module-qtquick-dialogs qml6-module-perspicio-ui
cmake -S . -B build -G Ninja -DCMAKE_BUILD_TYPE=Release
cmake --build build
ctest --test-dir build --output-on-failure       # 11 conjuntos de testes
./build/ptext
```

Instalar **não muda o editor padrão** e não remove Kate, KWrite nem outros editores. Para usar o
PText nos arquivos de texto (inclusive pelo Fine): PText › Configurações › Comportamento ›
"Editor de texto padrão", ou Configurações do sistema › Aplicativos padrão. Desinstalar não apaga
documentos nem configurações.

## Onde ficam os dados

| O quê | Onde |
|---|---|
| Configurações | `~/.config/Perspicio/PText.conf` |
| Arquivos recentes e sessão | `~/.local/state/ptext/history.ini` |
| Cópias de recuperação | `~/.local/state/ptext/recovery/` (pasta 0700, arquivos 0600; apagadas ao fechar normalmente) |

`$XDG_CONFIG_HOME` e `$XDG_STATE_HOME` são respeitados.

## Vindo do Textus

O PText é o antigo Textus, com outro nome. Instale o pacote novo por cima, sem desinstalar o antigo: ele substitui o `textus` sozinho. Feche o
Textus antes, para que as últimas alterações dele entrem na cópia.

    sudo apt install ../ptext_0.1.4_amd64.deb

Na primeira abertura, o PText **copia** os dados do Textus:

| Antes | Agora |
|---|---|
| `~/.config/Perspicio/Textus.conf` | `~/.config/Perspicio/PText.conf` |
| `~/.local/state/textus/history.ini` | `~/.local/state/ptext/history.ini` |
| `~/.local/state/textus/recovery/` | `~/.local/state/ptext/recovery/` |

Nada do Textus é apagado, e nada que o PText já tenha é sobrescrito. As cópias de recuperação podem ter
texto dos seus documentos; depois de conferir tudo, você pode apagar `~/.local/state/textus` à mão.

As associações de arquivos (`mimeapps.list`) passam de `textus.desktop` para `ptext.desktop`. O pacote
mantém um `textus.desktop` oculto e o comando `textus` como ponte: imagens, documentos e atalhos fixados
que ainda usem o nome antigo abrem o PText.

## Documentação

- [Arquitetura e escolha do motor de edição](docs/ARQUITETURA.md)
- [Relatório de testes](docs/TESTES.md)
- [Relatório de desempenho](docs/DESEMPENHO.md)
- [Dependências e licenças](docs/DEPENDENCIAS.md)
- [Uso da Perspicio UI e componentes candidatos](docs/PERSPICIO-UI.md)
- [Limitações conhecidas](docs/LIMITACOES.md)
- [Changelog](CHANGELOG.md) · manual: `man ptext`

## Licença

MIT. Copyright (c) 2026 Perspicio OS. Veja [LICENSE](LICENSE) e as licenças das bibliotecas em
[docs/DEPENDENCIAS.md](docs/DEPENDENCIAS.md).
