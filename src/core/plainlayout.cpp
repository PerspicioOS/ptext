// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "plainlayout.h"

#include "blockdata.h"

#include <QTextBlock>
#include <QTextDocument>
#include <QTextOption>

#include <cmath>

PlainLayout::PlainLayout(QTextDocument *doc)
    : QAbstractTextDocumentLayout(doc)
    , m_metrics(m_font)
{
    updateMetrics();
}

void PlainLayout::updateMetrics()
{
    m_metrics = QFontMetricsF(m_font);
    m_lineHeight = std::ceil(m_metrics.lineSpacing() * m_lineSpacing);
    // Linha mais alta: o texto fica centralizado verticalmente no espaço extra
    m_lineOffset = std::floor((m_lineHeight - m_metrics.height()) / 2);
    m_ascent = m_metrics.ascent() + m_lineOffset;
    m_charWidth = m_metrics.horizontalAdvance(QLatin1Char('0'));
    if (m_charWidth <= 0)
        m_charWidth = 8;
}

void PlainLayout::invalidateAll()
{
    ++m_generation;
    emit layoutInvalidated();
}

void PlainLayout::setFont(const QFont &font)
{
    if (font == m_font)
        return;
    m_font = font;
    // O QTextLayout de cada bloco usa a fonte padrão do documento (não a do layout)
    if (QTextDocument *doc = document())
        doc->setDefaultFont(font);
    updateMetrics();
    invalidateAll();
}

void PlainLayout::setTabWidth(int columns)
{
    columns = qBound(1, columns, 16);
    if (columns == m_tabWidth)
        return;
    m_tabWidth = columns;
    invalidateAll();
}

void PlainLayout::setWrapWidth(qreal width)
{
    width = width > 0 ? std::floor(width) : 0;
    if (qFuzzyCompare(width + 1, m_wrapWidth + 1))
        return;
    m_wrapWidth = width;
    invalidateAll();
}

void PlainLayout::setShowWhitespace(bool on)
{
    if (on == m_showWhitespace)
        return;
    m_showWhitespace = on;
    invalidateAll();
}

void PlainLayout::setLineSpacing(qreal factor)
{
    factor = qBound(1.0, factor, 2.0);
    if (qFuzzyCompare(factor, m_lineSpacing))
        return;
    m_lineSpacing = factor;
    updateMetrics();
    invalidateAll();
}

void PlainLayout::setPreedit(int blockNumber, int position, const QString &text,
                             const QList<QTextLayout::FormatRange> &formats)
{
    QTextDocument *doc = document();
    const int old = m_preeditBlock;
    m_preeditBlock = text.isEmpty() ? -1 : blockNumber;
    m_preeditPos = position;
    m_preeditText = text;
    m_preeditFormats = formats;
    if (old >= 0 && old != m_preeditBlock)
        invalidateBlock(doc->findBlockByNumber(old));
    if (m_preeditBlock >= 0)
        invalidateBlock(doc->findBlockByNumber(m_preeditBlock));
    emit layoutInvalidated();
}

void PlainLayout::invalidateBlock(const QTextBlock &block)
{
    if (!block.isValid())
        return;
    if (BlockData *d = BlockData::get(block))
        d->layoutGeneration = -1;
    if (QTextLayout *tl = block.layout())
        tl->clearLayout();
}

int PlainLayout::layoutBlock(const QTextBlock &constBlock)
{
    QTextBlock block = constBlock;
    if (!block.isValid())
        return 0;
    BlockData *data = BlockData::ensure(block);
    QTextLayout *tl = block.layout();
    if (data->layoutGeneration == m_generation && tl->lineCount() > 0)
        return data->lineCount;

    QTextOption option;
    option.setTabStopDistance(m_tabWidth * m_metrics.horizontalAdvance(QLatin1Char(' ')));
    option.setWrapMode(m_wrapWidth > 0 ? QTextOption::WrapAtWordBoundaryOrAnywhere : QTextOption::NoWrap);
    option.setUseDesignMetrics(false);
    if (m_showWhitespace)
        option.setFlags(QTextOption::ShowTabsAndSpaces);
    tl->setTextOption(option);
    tl->setFont(m_font);
    tl->setCacheEnabled(true);

    QList<QTextLayout::FormatRange> formats;
    if (m_formatProvider)
        m_formatProvider(block, formats);
    if (block.blockNumber() == m_preeditBlock) {
        tl->setPreeditArea(m_preeditPos, m_preeditText);
        // Os trechos coloridos depois da pré-edição andam junto
        for (QTextLayout::FormatRange &r : formats) {
            if (r.start >= m_preeditPos)
                r.start += int(m_preeditText.size());
            else if (r.start + r.length > m_preeditPos)
                r.length += int(m_preeditText.size());
        }
        formats += m_preeditFormats;
    } else if (!tl->preeditAreaText().isEmpty()) {
        tl->setPreeditArea(-1, QString());
    }
    tl->setFormats(formats);

    const qreal width = m_wrapWidth > 0 ? m_wrapWidth : 1e9;
    int lines = 0;
    tl->beginLayout();
    for (;;) {
        QTextLine line = tl->createLine();
        if (!line.isValid())
            break;
        line.setLineWidth(width);
        line.setPosition(QPointF(0, lines * m_lineHeight + m_lineOffset));
        ++lines;
    }
    tl->endLayout();

    data->lineCount = qMax(1, lines);
    data->layoutGeneration = m_generation;
    return data->lineCount;
}

int PlainLayout::lineCount(const QTextBlock &block) const
{
    if (m_wrapWidth <= 0)
        return 1;
    if (const BlockData *d = BlockData::get(block)) {
        if (d->layoutGeneration == m_generation && d->lineCount > 0)
            return d->lineCount;
    }
    // Estimativa sem medir: caracteres / colunas que cabem
    const int chars = block.length() - 1;
    const int cols = qMax(1, int(m_wrapWidth / m_charWidth));
    return qMax(1, (chars + cols - 1) / cols);
}

QSizeF PlainLayout::documentSize() const
{
    const QTextDocument *doc = document();
    return QSizeF(m_wrapWidth > 0 ? m_wrapWidth : 0, doc->blockCount() * m_lineHeight);
}

QRectF PlainLayout::frameBoundingRect(QTextFrame *) const
{
    return QRectF(QPointF(0, 0), documentSize());
}

QRectF PlainLayout::blockBoundingRect(const QTextBlock &block) const
{
    // O QTextCursor chama isto para garantir o layout antes de mover para cima/baixo
    const int lines = const_cast<PlainLayout *>(this)->layoutBlock(block);
    return QRectF(0, 0, m_wrapWidth > 0 ? m_wrapWidth : 1e6, lines * m_lineHeight);
}

void PlainLayout::documentChanged(int from, int charsRemoved, int charsAdded)
{
    Q_UNUSED(charsRemoved)
    QTextDocument *doc = document();
    QTextBlock block = doc->findBlock(from);
    const QTextBlock last = doc->findBlock(qMax(0, from + charsAdded));
    const int lastNumber = last.isValid() ? last.blockNumber() : doc->blockCount() - 1;
    // Só os blocos que mudaram perdem o layout; os novos nem têm dados ainda
    int n = 0;
    while (block.isValid() && block.blockNumber() <= lastNumber) {
        if (BlockData *d = BlockData::get(block)) {
            d->layoutGeneration = -1;
            d->words = -1;
        }
        if (n < 64)
            block.layout()->clearLayout();
        block = block.next();
        ++n;
    }
    emit layoutInvalidated();
}
