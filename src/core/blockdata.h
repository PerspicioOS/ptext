// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include <QTextBlock>
#include <QTextBlockUserData>
#include <QVector>

#include <KSyntaxHighlighting/State>

// Dados que o Textus guarda em cada linha (bloco) do documento: estado do destaque de sintaxe,
// trechos coloridos, situação do layout e contagem de palavras. Tudo é recalculado sob demanda,
// só para as linhas que mudaram.
struct FormatRun {
    int start = 0;
    int length = 0;
    int formatId = 0;           // KSyntaxHighlighting::Format::id()
    bool operator==(const FormatRun &o) const
    {
        return start == o.start && length == o.length && formatId == o.formatId;
    }
};

class BlockData : public QTextBlockUserData
{
public:
    // Destaque
    KSyntaxHighlighting::State state;   // estado no fim da linha
    QVector<FormatRun> runs;
    int highlightGeneration = -1;       // igual à do Highlighter = válido

    // Layout (PlainLayout)
    int layoutGeneration = -1;          // igual à do PlainLayout = layout válido
    int lineCount = 0;                  // linhas visuais no último layout (0 = desconhecido)

    // Estatística
    int words = -1;                     // -1 = recontar

    static BlockData *get(const QTextBlock &block)
    {
        return static_cast<BlockData *>(block.userData());
    }
    static BlockData *ensure(QTextBlock &block)
    {
        auto *d = static_cast<BlockData *>(block.userData());
        if (!d) {
            d = new BlockData;
            block.setUserData(d);
        }
        return d;
    }
};
