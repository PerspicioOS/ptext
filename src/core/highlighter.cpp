// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "highlighter.h"

#include <QElapsedTimer>
#include <QTextBlock>
#include <QTextDocument>

#include <KSyntaxHighlighting/Format>
#include <KSyntaxHighlighting/Repository>
#include <KSyntaxHighlighting/State>

Highlighter::Highlighter(QTextDocument *doc, KSyntaxHighlighting::Repository *repository, QObject *parent)
    : QObject(parent)
    , m_doc(doc)
    , m_repository(repository)
{
    m_timer.setSingleShot(true);
    m_timer.setInterval(0);
    connect(&m_timer, &QTimer::timeout, this, [this] { process(6); });
    connect(doc, &QTextDocument::contentsChange, this, &Highlighter::onContentsChange);
}

bool Highlighter::isActive() const
{
    return m_enabled && definition().isValid()
           && definition().name() != QLatin1String("None");
}

void Highlighter::setDefinition(const KSyntaxHighlighting::Definition &def)
{
    if (def == definition())
        return;
    AbstractHighlighter::setDefinition(def);
    m_formats.clear();
    m_formatCache.clear();
    invalidateAll();
}

void Highlighter::setTheme(const KSyntaxHighlighting::Theme &theme)
{
    AbstractHighlighter::setTheme(theme);
    m_formatCache.clear();
    if (m_doc)
        emit blocksHighlighted(0, m_doc->blockCount() - 1);
}

void Highlighter::setNormalTextColor(const QColor &c)
{
    if (c == m_normalColor)
        return;
    m_normalColor = c;
    m_formatCache.clear();
}

void Highlighter::setEnabled(bool on)
{
    if (on == m_enabled)
        return;
    m_enabled = on;
    invalidateAll();
}

void Highlighter::invalidateAll()
{
    ++m_generation;
    m_dirty = 0;
    if (m_doc)
        emit blocksHighlighted(0, m_doc->blockCount() - 1);
    schedule();
}

void Highlighter::schedule()
{
    if (isActive() && m_dirty != INT_MAX && !m_timer.isActive())
        m_timer.start();
}

bool Highlighter::isValid(const QTextBlock &block) const
{
    const BlockData *d = BlockData::get(block);
    return d && d->highlightGeneration == m_generation;
}

void Highlighter::onContentsChange(int position, int removed, int added)
{
    Q_UNUSED(removed)
    if (!m_doc)
        return;
    QTextBlock block = m_doc->findBlock(position);
    const QTextBlock last = m_doc->findBlock(position + added);
    const int first = block.blockNumber();
    const int lastNumber = last.isValid() ? last.blockNumber() : m_doc->blockCount() - 1;
    while (block.isValid() && block.blockNumber() <= lastNumber) {
        if (BlockData *d = BlockData::get(block))
            d->highlightGeneration = -1;
        block = block.next();
    }
    if (first >= 0 && first < m_dirty)
        m_dirty = first;
    schedule();
}

void Highlighter::applyFormat(int offset, int length, const KSyntaxHighlighting::Format &format)
{
    if (length <= 0 || format.isDefaultTextStyle(theme()))
        return;
    m_current.append(FormatRun{offset, length, format.id()});
    if (!m_formats.contains(format.id()))
        m_formats.insert(format.id(), format);
}

// Formatação de um formato no tema atual (refeita quando o tema muda, sem recolorir o texto)
const QTextCharFormat &Highlighter::charFormat(int id)
{
    auto it = m_formatCache.find(id);
    if (it != m_formatCache.end())
        return *it;
    QTextCharFormat f;
    const auto fit = m_formats.constFind(id);
    if (fit != m_formats.constEnd()) {
        const KSyntaxHighlighting::Format &format = *fit;
        const KSyntaxHighlighting::Theme t = theme();
        if (format.hasTextColor(t)) {
            const QColor c = format.textColor(t);
            if (c != QColor(t.textColor(KSyntaxHighlighting::Theme::Normal)))
                f.setForeground(c);
        }
        if (format.hasBackgroundColor(t))
            f.setBackground(format.backgroundColor(t));
        if (format.isBold(t)) f.setFontWeight(QFont::Bold);
        if (format.isItalic(t)) f.setFontItalic(true);
        if (format.isUnderline(t)) f.setFontUnderline(true);
        if (format.isStrikeThrough(t)) f.setFontStrikeOut(true);
    }
    return *m_formatCache.insert(id, f);
}

void Highlighter::formatsFor(const QTextBlock &block, QList<QTextLayout::FormatRange> &out)
{
    if (!isActive())
        return;
    const BlockData *d = BlockData::get(block);
    if (!d || d->highlightGeneration < 0 || d->runs.isEmpty())
        return;
    out.reserve(out.size() + d->runs.size());
    for (const FormatRun &r : d->runs) {
        const QTextCharFormat &cf = charFormat(r.formatId);
        if (cf.properties().isEmpty())
            continue;
        QTextLayout::FormatRange fr;
        fr.start = r.start;
        fr.length = r.length;
        fr.format = cf;
        out.append(fr);
    }
}

bool Highlighter::ensureHighlighted(int blockNumber, int maxBlocks)
{
    if (!isActive() || m_dirty == INT_MAX || m_dirty > blockNumber)
        return true;
    if (blockNumber - m_dirty > maxBlocks)
        return false;
    // Processa só até o bloco pedido (o temporizador continua o resto depois, aos poucos)
    while (m_dirty != INT_MAX && m_dirty <= blockNumber)
        process(1000, blockNumber);
    return true;
}

void Highlighter::process(int budgetMs, int stopAfter)
{
    if (!m_doc || !isActive() || m_dirty == INT_MAX)
        return;
    QElapsedTimer timer;
    timer.start();

    QTextBlock block = m_doc->findBlockByNumber(m_dirty);
    if (!block.isValid()) {
        m_dirty = INT_MAX;
        return;
    }
    KSyntaxHighlighting::State state;
    if (const QTextBlock prev = block.previous(); prev.isValid()) {
        if (const BlockData *pd = BlockData::get(prev))
            state = pd->state;
    }

    int changedFirst = -1, changedLast = -1;
    int count = 0;
    while (block.isValid()) {
        BlockData *d = BlockData::ensure(block);
        const bool wasValid = d->highlightGeneration == m_generation;
        const KSyntaxHighlighting::State oldState = d->state;

        m_current.clear();
        const KSyntaxHighlighting::State newState = highlightLine(block.text(), state);
        if (!wasValid || d->runs != m_current) {
            d->runs = m_current;
            d->layoutGeneration = -1;            // cores mudaram: refazer o layout ao desenhar
            if (changedFirst < 0) changedFirst = block.blockNumber();
            changedLast = block.blockNumber();
        }
        d->state = newState;
        d->highlightGeneration = m_generation;
        state = newState;

        QTextBlock next = block.next();
        if (wasValid && oldState == newState) {
            // Convergiu: as linhas seguintes não mudam. Pula até o próximo bloco desatualizado,
            // sem passar do limite pedido (o resto da varredura fica para as próximas fatias).
            while (next.isValid() && isValid(next) && next.blockNumber() <= stopAfter
                   && (++count & 4095) != 0)
                next = next.next();
            if (next.isValid() && isValid(next)) {
                // Parou no meio da varredura: continua daqui depois, sem recolorir este bloco
                block = next;
                m_dirty = block.blockNumber();
                if (changedFirst >= 0)
                    emit blocksHighlighted(changedFirst, changedLast);
                schedule();
                return;
            }
            if (next.isValid()) {
                const QTextBlock p = next.previous();
                const BlockData *pd = p.isValid() ? BlockData::get(p) : nullptr;
                state = pd ? pd->state : KSyntaxHighlighting::State();
            }
        }
        block = next;
        if (block.isValid() && block.blockNumber() > stopAfter)
            break;
        if ((++count & 31) == 0 && timer.elapsed() >= budgetMs)
            break;
    }
    if (block.isValid()) {
        // Interrompido antes de convergir: este bloco precisa ser refeito. Marcá-lo garante que
        // não se perca o ponto de retomada se outra edição, acima, mudar m_dirty.
        if (BlockData *d = BlockData::get(block))
            d->highlightGeneration = -1;
        m_dirty = block.blockNumber();
    } else {
        m_dirty = INT_MAX;
    }
    if (changedFirst >= 0)
        emit blocksHighlighted(changedFirst, changedLast);
    schedule();
}
