# Dependências e licenças

## Para rodar (Debian 13)

| Pacote | Para quê | Licença |
|---|---|---|
| `libqt6core6`, `libqt6gui6`, `libqt6network6`, `libqt6qml6`, `libqt6quick6` (via `${shlibs:Depends}`) | Qt 6 (texto, janela, QML; Network só para o soquete local da janela única) | LGPL-3.0 (ou GPL-2.0/3.0) |
| `qml6-module-qtquick`, `-controls`, `-layouts`, `-window`, `-templates`, `qml6-module-qtqml-workerscript` | módulos QML usados pela interface e pela Perspicio UI | LGPL-3.0 |
| `qml6-module-qtquick-dialogs` | diálogos de abrir/salvar (no Plasma viram o diálogo do KDE) | LGPL-3.0 |
| `libkf6syntaxhighlighting6` (via `${shlibs:Depends}`) | destaque de sintaxe, 387 linguagens; já vem com o Plasma (Kate e KWrite usam) | MIT |
| `qml6-module-perspicio-ui` (≥ 0.1.0, < 0.2) | aparência Liquid Glass | MIT |
| `qt6-svg-plugins` | ícone SVG | LGPL-3.0 |
| Recomendados: `fonts-hack` ou `fonts-dejavu-core`, `breeze-icon-theme`, `xdg-utils` | fonte monoespaçada, ícones dos tipos de arquivo, "tornar editor padrão" | MIT/Bitstream, LGPL, MIT |

Nenhuma biblioteca é copiada para dentro do pacote: tudo vem do sistema. Não há Electron, WebView,
tecnologias web nem serviços de rede.

## Para compilar

`cmake` (≥ 3.21), `ninja-build`, `debhelper` (13), `qt6-base-dev`, `qt6-declarative-dev`,
`qt6-declarative-dev-tools` (≥ 6.7), `libkf6syntaxhighlighting-dev`, `qml6-module-perspicio-ui`,
`qml6-module-qttest`, `xvfb`, `xauth` (testes). Lista completa em `debian/control`.

## Compatibilidade de licenças e obrigações

- **Código do Textus**: MIT (Copyright (c) 2026 Perspicio OS). Permite usar, modificar,
  redistribuir, vender e criar derivados, inclusive proprietários, mantendo o aviso de créditos.
- **Qt (LGPL-3.0)**: o Textus liga as bibliotecas Qt **dinamicamente** e não modifica o Qt, o que
  atende a LGPL. Quem distribuir o Textus junto com o Qt (por exemplo numa imagem do sistema)
  deve oferecer o código-fonte do Qt usado ou indicar onde obtê-lo (no Debian, os pacotes-fonte
  do Qt cumprem isso) e não pode impedir a troca das bibliotecas Qt. Um derivado proprietário do
  Textus continua podendo usar o Qt sob a LGPL nessas mesmas condições.
- **KSyntaxHighlighting (MIT)**: compatível; manter o aviso de copyright do KDE ao redistribuir. As
  definições de linguagem e os temas vêm dentro da biblioteca, com as licenças informadas em cada
  arquivo de definição (MIT na maioria; algumas LGPL), todas usadas sem modificação.
- **Perspicio UI (MIT)**: mesmo autor e licença.
- Nenhum código de terceiros foi copiado para o Textus. Os quatro controles copiados do Vox
  (`SettingRow`, `SettingSwitch`, `OptionSelector`, `NumberStepper`) são do mesmo projeto e da
  mesma licença MIT.
- O ícone do Textus é original (MIT). Os ícones de tipo de arquivo nas abas vêm do tema de ícones
  do sistema e não são distribuídos com o Textus.
