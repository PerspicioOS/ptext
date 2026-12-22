# Limitações conhecidas (PText 0.1.1)

> Relatório feito na versão 0.1.0, quando o aplicativo se chamava Textus. A 0.1.1 muda só a identidade
> (nome PText); as capturas de tela e os números são daquela versão.

## Do ambiente onde foi feito

- **Não foi testado no KDE Plasma, nem em Wayland, nem com GPU.** O desenvolvimento foi num
  contêiner com X virtual e renderização por software. Desfoque real, diálogo de arquivos do KDE,
  atalhos globais e desempenho no Dell precisam ser conferidos (roteiro em [TESTES.md](TESTES.md)).
- **O pacote `.deb` não foi gerado.** Este ambiente é Ubuntu 24.04 (Qt 6.4, sem KDE Frameworks 6 e
  sem o pacote da Perspicio UI). O pacote-fonte foi gerado e validado (`dpkg-buildpackage -S`,
  lintian) e a instalação foi simulada; o `.deb` sai no Debian 13 com `./build-deb.sh`.
- Os números de desempenho são de renderização por software (ver [DESEMPENHO.md](DESEMPENHO.md)).

## Do editor

- **Leitores de tela**: a área de edição informa nome e papel ("texto editável"), mas não expõe o
  conteúdo e o cursor para leitores de tela (falta a interface `QAccessibleTextInterface` na vista
  própria). A navegação por teclado é completa.
- **Arquivos acima de 32 MB** abrem só para leitura; "Editar mesmo assim" vai até 256 MB e usa
  ~8 vezes o tamanho do arquivo em memória (50 MB ≈ 460 MB, ~5,5 s para abrir). Acima de 256 MB,
  só leitura. No modo de visualização a seleção é por linhas inteiras, sem quebra automática, e
  linhas com mais de 4 000 caracteres aparecem cortadas na tela (a busca e a cópia usam a linha
  inteira, até 1 milhão de caracteres por linha).
- **Destaque de sintaxe** desligado acima de 8 MB (a edição continua rápida; há aviso).
- **Arquivos com finais de linha misturados** são unificados no tipo predominante ao salvar
  (aviso ao abrir). **Arquivos com bytes inválidos** na codificação, ou com U+2029, não podem ser
  salvos por cima (só "Salvar como" ou reabrir com outra codificação), para não perder dados.
- **Mostrar espaços e tabulações** usa a mesma cor do texto (o Qt desenha os pontos e setas com a
  cor do texto); fica mais forte do que no Kate.
- Ao salvar com outro dono ou com ACL/atributos estendidos, a gravação atômica cria um arquivo novo
  com as permissões preservadas, mas não o dono (se for de outro usuário) nem ACLs e atributos
  estendidos. Arquivos em pastas sem permissão de escrita são gravados diretamente (sem atomicidade).
- "Alterado externamente" não distingue movido de renomeado ou excluído (o aviso diz os três).
- Os menus não mostram os atalhos ao lado dos itens (o `GlassMenuItem` não tem essa coluna).
- O título "Sem título" e todos os textos estão em português; ainda não há traduções.
- O cursor piscando custa ~0,6 % de CPU com a renderização por software (2,3 % com OpenGL por
  software); com "reduzir animações" do sistema ele não pisca.
- Sem comparação com o Kate (não abriu no ambiente de teste); só com o KWrite.

## Fora do escopo desta versão (pedido)

IA, plugins, autocompletar, LSP, depurador, terminal, Git, prévia de Markdown, edição
colaborativa, nuvem, projetos, texto formatado, DOCX/ODT.
