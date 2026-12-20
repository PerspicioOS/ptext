// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "textstats.h"

#include "blockdata.h"

#include <QTextBlock>
#include <QTextDocument>

namespace TextStats {

int countWords(QStringView text)
{
    int words = 0;
    bool inToken = false;
    bool tokenHasWordChar = false;
    for (qsizetype i = 0; i < text.size(); ++i) {
        const QChar c = text[i];
        if (c.isSpace()) {
            if (inToken && tokenHasWordChar)
                ++words;
            inToken = false;
            tokenHasWordChar = false;
        } else {
            inToken = true;
            if (!tokenHasWordChar) {
                if (c.isHighSurrogate() && i + 1 < text.size()) {
                    const char32_t ucs = QChar::surrogateToUcs4(c, text[i + 1]);
                    tokenHasWordChar = QChar::isLetterOrNumber(ucs);
                } else {
                    tokenHasWordChar = c.isLetterOrNumber();
                }
            }
        }
    }
    if (inToken && tokenHasWordChar)
        ++words;
    return words;
}

qint64 documentWords(QTextDocument *doc)
{
    qint64 total = 0;
    for (QTextBlock b = doc->begin(); b.isValid(); b = b.next()) {
        BlockData *d = BlockData::get(b);
        if (!d || d->words < 0) {
            d = BlockData::ensure(b);
            d->words = countWords(b.text());
        }
        total += d->words;
    }
    return total;
}

qint64 documentCharacters(QTextDocument *doc)
{
    // characterCount inclui um separador por bloco (as quebras de linha) e um final extra
    qint64 chars = doc->characterCount() - 1;
    // Desconta a segunda metade dos pares substitutos só em documentos pequenos (contar exige
    // percorrer tudo); nos grandes a diferença é irrelevante.
    if (chars < 2000000) {
        for (QTextBlock b = doc->begin(); b.isValid(); b = b.next()) {
            const QString t = b.text();
            for (QChar c : t)
                if (c.isLowSurrogate())
                    --chars;
        }
    }
    return chars;
}

}   // namespace TextStats
