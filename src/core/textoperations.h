// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include <QString>

class QTextDocument;
class QTextBlock;

// Operações de edição sobre linhas. Cada uma vira um único passo de "Desfazer" e devolve a
// seleção resultante (âncora e posição do cursor).
namespace TextOps {

struct Selection {
    int anchor = 0;
    int position = 0;
    int start() const { return anchor < position ? anchor : position; }
    int end() const { return anchor < position ? position : anchor; }
};

struct Indentation {
    int tabWidth = 4;
    bool useSpaces = true;
};

Selection duplicateLines(QTextDocument *doc, Selection sel);
Selection deleteLines(QTextDocument *doc, Selection sel);
Selection moveLines(QTextDocument *doc, Selection sel, bool up);
Selection indentLines(QTextDocument *doc, Selection sel, Indentation ind);
Selection unindentLines(QTextDocument *doc, Selection sel, Indentation ind);
// Sem seleção: a palavra sob o cursor
Selection changeCase(QTextDocument *doc, Selection sel, bool upper);
// Remove espaços e tabulações no fim das linhas (do documento inteiro, ou só das selecionadas)
Selection trimTrailingWhitespace(QTextDocument *doc, Selection sel, bool onlySelection, int *changedLines = nullptr);
// Troca tabulações por espaços, respeitando as colunas (do documento inteiro ou da seleção)
Selection tabsToSpaces(QTextDocument *doc, Selection sel, int tabWidth, bool onlySelection, int *changed = nullptr);

// Indentação de uma linha (espaços e tabulações do começo)
QString leadingWhitespace(const QString &line);
// Texto para indentar a partir da coluna atual até a próxima parada de tabulação
QString indentUnit(Indentation ind, int visualColumn);
// Coluna visual (tabulações expandidas) de uma posição dentro da linha
int visualColumn(const QString &line, int position, int tabWidth);

}   // namespace TextOps
