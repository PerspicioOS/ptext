# Textus e a Perspicio UI

O Textus usa a **Perspicio UI 0.1.0** instalada no sistema (`import Perspicio.UI`, pacote
`qml6-module-perspicio-ui`), pela API pública, como o Vox. **Nenhum arquivo da biblioteca foi
alterado** e o Textus não leva cópia dela. A Perspicio UI Gallery não é dependência.

## Componentes da biblioteca usados

| Componente | Onde |
|---|---|
| `Theme` | todas as cores, fontes, raios, medidas e durações (inclusive as cores do editor) |
| `GlassWindow` | janela principal e janela de configurações (vidro, desfoque do KWin, cantos, bordas de redimensionar) |
| `TitleBar` | barras superiores (controles de janela amarelo/verde/vermelho) |
| `ToolbarButton` | "+", "⋯", setas e botões do painel de pesquisa |
| `PillButton` | botões dos diálogos, avisos e configurações |
| `SearchField` | campos de localizar/substituir e busca nas listas |
| `GlassPanel` | painel flutuante da pesquisa |
| `GlassMenu`, `GlassMenuItem`, `GlassMenuSeparator` | menu principal, submenus, menu de contexto, menu da aba, codificação, final de linha |
| `GlassDialog` | base dos diálogos novos (abaixo) |
| `TextInputDialog` | "Ir para a linha" |
| `AboutDialog` | "Sobre o Textus" |
| `Toast` | avisos curtos |
| `EmptyState` | erro ao abrir e arquivo binário |
| `GlassProgressBar` | "Abrindo…" |
| `Sidebar`, `SidebarItem`, `Separator`, `GlassSlider`, `FocusRing` | configurações |

## Componentes locais

### Cópias idênticas do Vox (ainda não estão na biblioteca)

`SettingRow`, `SettingSwitch`, `OptionSelector`, `NumberStepper` (`qml/controls/`): copiados sem
alteração do Vox 0.1.1, com aviso no cabeçalho. Já eram candidatos à biblioteca no relatório do
Vox; agora dois aplicativos usam o mesmo código, o que reforça mover para a Perspicio UI. Quando
entrarem, estes arquivos devem ser apagados.

### Novos no Textus — precisam da sua aprovação visual

Todos feitos só com tokens do `Theme` (nenhuma cor, raio ou medida inventada além do indicado):

| Componente | O que é | Por que não deu para usar um existente | Candidato à biblioteca? |
|---|---|---|---|
| `ChoiceDialog` | diálogo com três respostas (Salvar / Não salvar / Cancelar; Sobrescrever / Recarregar / Cancelar) | o `ConfirmDialog` só tem duas respostas | **Sim** (todo app com documentos precisa) |
| `ListPickerDialog` | lista longa com busca (387 linguagens, ~230 codificações); itens com a medida do item de menu (36 px, raio 9) | menu comum não serve para centenas de itens | Sim |
| `Banner` | aviso dentro da janela, acima do conteúdo, com botões (arquivo alterado por outro programa, somente leitura, arquivo grande); fundo `fieldBg`, borda fina, raio 10 | o `Toast` some sozinho e não tem ações | Sim (o Fine poderia usar para "pasta removida", por exemplo) |
| `StatusButton` | item clicável da barra de status: texto 12 (`fontCaption`), raio 9, `hover` | não existe barra de status na biblioteca | Talvez, junto com um `StatusBar` |
| `GlyphToggle` | botão liga/desliga com texto curto ("Aa", ".*"), forma do `ToolbarButton`, ligado = `selected` | o `ToolbarButton` não tem estado ligado | Sim (variante "checkable" do `ToolbarButton`) |
| `ScrollTrack` | indicador de rolagem fino e arrastável (vertical e horizontal), mesmo desenho do indicador do Vox | o do Vox é interno e só vertical | Sim |
| `TabStrip` | barra de abas; mesmo desenho das abas do Vox, mais ícone e ponto de "não salvo" | as abas do Vox são locais | Sim, unificando com o Vox |

### Valores novos que pedem aprovação

- Barra de status com 32 px de altura e itens de 24 px.
- Ponto de "não salvo": círculo de 8 px na cor do texto com `opacityControlIdle`.
- Cor das ocorrências da pesquisa: `accent` a 14 % (claro) / 24 % (escuro); a ocorrência atual
  usa `selected`, como a seleção.
- Cursor de texto de 2 px na cor `accent` (segue a cor de destaque do sistema).
- Opacidade padrão da janela 86 % (o mínimo do PHIG, 74 %, continua disponível): o pedido diz que
  a transparência deve respeitar a legibilidade do texto.

## Sugestão para a biblioteca (sem alterar nada sem autorização)

`GlassMenuItem` sem coluna de atalho: os menus do Textus não mostram os atalhos ao lado dos
itens. Uma propriedade `shortcutText` no `GlassMenuItem` ajudaria a descobrir os atalhos.
