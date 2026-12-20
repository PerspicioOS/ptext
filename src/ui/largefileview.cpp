// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "largefileview.h"

#include "app/document.h"
#include "app/searchcontroller.h"
#include "core/linefileindex.h"
#include "editorfont.h"

#include <QClipboard>
#include <QFontDatabase>
#include <QFontMetricsF>
#include <QGuiApplication>
#include <QPainter>

#include <cmath>

namespace {
constexpr qreal kPadLeft = 14;
constexpr qreal kPadTop = 8;
constexpr qreal kGap = 14;
constexpr int kMaxDisplayChars = 4000;      // por linha (linhas gigantes são cortadas na tela)
}

LargeFileView::LargeFileView(QQuickItem *parent)
    : QQuickPaintedItem(parent)
{
    setActiveFocusOnTab(true);
    setAcceptedMouseButtons(Qt::LeftButton | Qt::RightButton);
    setFillColor(Qt::transparent);
    setOpaquePainting(false);
    updateFont();
}

void LargeFileView::setDocument(Document *doc)
{
    if (doc == m_doc)
        return;
    for (const auto &c : std::as_const(m_connections))
        disconnect(c);
    m_connections.clear();
    m_doc = doc;
    if (m_doc) {
        m_connections << connect(m_doc, &Document::stateChanged, this, &LargeFileView::rebind);
        SearchController *s = m_doc->search();
        m_connections << connect(s, &SearchController::foundLine, this, [this](int line, int col, int len, bool wrapped) {
            m_hitColumn = col;
            m_hitLength = len;
            setCursorLine(line, false);
            ensureVisible(line);
            if (wrapped) emit searchWrapped(false);
        });
        m_connections << connect(s, &SearchController::notFound, this, &LargeFileView::searchNotFound);
        m_connections << connect(s, &SearchController::resultsChanged, this, [this] { update(); });
        m_connections << connect(s, &SearchController::activeChanged, this, [this] { update(); });
    }
    rebind();
    emit documentChanged();
}

void LargeFileView::rebind()
{
    m_index = m_doc && m_doc->state() == QLatin1String("viewer") ? m_doc->lineIndex() : nullptr;
    m_top = 0;
    m_hScroll = 0;
    m_cursorLine = m_anchorLine = 0;
    m_hitColumn = -1;
    if (m_doc && m_index) {
        const int pos = m_doc->viewState().topBlock;
        m_top = qBound(0, pos, maxTop());
    }
    emit cursorChanged();
    emit scrollChanged();
    update();
}

void LargeFileView::updateFont()
{
    m_font = editorFont(m_fontFamily, m_fontPointSize);
    const QFontMetricsF fm(m_font);
    m_lineHeight = std::ceil(fm.lineSpacing());
    m_ascent = fm.ascent();
    m_charWidth = fm.horizontalAdvance(QLatin1Char('0'));
}

void LargeFileView::setFontFamily(const QString &f)
{
    if (f == m_fontFamily) return;
    m_fontFamily = f;
    updateFont();
    emit appearanceChanged();
    update();
}

void LargeFileView::setFontPointSize(qreal s)
{
    if (s == m_fontPointSize) return;
    m_fontPointSize = s;
    updateFont();
    emit appearanceChanged();
    emit scrollChanged();
    update();
}

int LargeFileView::lineCount() const { return m_index ? m_index->lineCount() : 0; }
int LargeFileView::visibleLines() const { return qMax(1, int((height() - kPadTop * 2) / m_lineHeight)); }
int LargeFileView::maxTop() const { return qMax(0, lineCount() - visibleLines()); }
int LargeFileView::selectedLines() const { return qAbs(m_cursorLine - m_anchorLine) + 1; }

qreal LargeFileView::gutterWidth() const
{
    if (!m_lineNumbers)
        return 0;
    const int digits = qMax(3, int(std::log10(qMax(1, lineCount()))) + 1);
    return kPadLeft + digits * m_charWidth + kGap;
}

void LargeFileView::setTop(int top)
{
    top = qBound(0, top, maxTop());
    if (top == m_top) return;
    m_top = top;
    if (m_doc) {
        Document::ViewState v = m_doc->viewState();
        v.topBlock = m_top;
        m_doc->setViewState(v);
    }
    update();
    emit scrollChanged();
}

qreal LargeFileView::verticalPosition() const { return maxTop() > 0 ? qreal(m_top) / maxTop() : 0; }
void LargeFileView::setVerticalPosition(qreal f) { setTop(int(std::round(qBound<qreal>(0, f, 1) * maxTop()))); }
qreal LargeFileView::verticalSize() const
{
    return lineCount() > 0 ? qBound<qreal>(0.02, qreal(visibleLines()) / lineCount(), 1) : 1;
}

qreal LargeFileView::horizontalPosition() const
{
    const qreal content = qMin(m_index ? m_index->longestLineBytes() : 0, kMaxDisplayChars) * m_charWidth;
    const qreal range = content - (width() - gutterWidth() - kPadLeft);
    return range > 0 ? qBound<qreal>(0, m_hScroll / range, 1) : 0;
}

void LargeFileView::setHorizontalPosition(qreal f)
{
    const qreal content = qMin(m_index ? m_index->longestLineBytes() : 0, kMaxDisplayChars) * m_charWidth;
    const qreal range = content - (width() - gutterWidth() - kPadLeft);
    m_hScroll = range > 0 ? qBound<qreal>(0, f, 1) * range : 0;
    update();
    emit scrollChanged();
}

qreal LargeFileView::horizontalSize() const
{
    const qreal content = qMin(m_index ? m_index->longestLineBytes() : 0, kMaxDisplayChars) * m_charWidth;
    const qreal area = width() - gutterWidth() - kPadLeft;
    return content > area ? qBound<qreal>(0.02, area / content, 1) : 1;
}

void LargeFileView::setCursorLine(int line, bool extend)
{
    line = qBound(0, line, qMax(0, lineCount() - 1));
    m_cursorLine = line;
    if (!extend)
        m_anchorLine = line;
    else
        m_hitColumn = -1;
    emit cursorChanged();
    update();
}

void LargeFileView::ensureVisible(int line)
{
    if (line < m_top)
        setTop(line - visibleLines() / 3);
    else if (line >= m_top + visibleLines())
        setTop(line - visibleLines() / 3);
}

void LargeFileView::goToLine(int line)
{
    setCursorLine(line - 1, false);
    m_hitColumn = -1;
    setTop(m_cursorLine - visibleLines() / 3);
}

int LargeFileView::lineAt(qreal y) const
{
    return m_top + int(std::floor((y - kPadTop) / m_lineHeight));
}

void LargeFileView::copy()
{
    if (!m_index) return;
    const int a = qMin(m_cursorLine, m_anchorLine), b = qMax(m_cursorLine, m_anchorLine);
    const qint64 limit = 16 * 1024 * 1024;
    QString text = m_index->lines(a, b, limit);
    if (text.size() >= limit)
        emit copyTruncated();
    QGuiApplication::clipboard()->setText(text);
}

void LargeFileView::selectAll()
{
    m_anchorLine = 0;
    m_cursorLine = qMax(0, lineCount() - 1);
    emit cursorChanged();
    update();
}

void LargeFileView::findNext(bool backward)
{
    if (!m_doc) return;
    m_doc->search()->setActive(true);
    m_doc->search()->requestFindLine(m_cursorLine, backward ? (m_hitColumn >= 0 ? m_hitColumn : 0)
                                                            : (m_hitColumn >= 0 ? m_hitColumn : -1), backward);
}

QString LargeFileView::displayText(const QString &raw, QVector<int> *columnMap) const
{
    // Tabulações viram espaços; controles viram os símbolos visíveis (␀, ␛…)
    QString out;
    out.reserve(raw.size());
    if (columnMap) columnMap->resize(raw.size() + 1);
    int col = 0;
    for (int i = 0; i < raw.size(); ++i) {
        if (columnMap) (*columnMap)[i] = int(out.size());
        const QChar c = raw[i];
        if (c == u'\t') {
            const int n = m_tabWidth - (col % m_tabWidth);
            out += QString(n, QLatin1Char(' '));
            col += n;
        } else if (c.unicode() < 0x20) {
            out += QChar(char16_t(0x2400 + c.unicode()));
            ++col;
        } else if (c.unicode() == 0x7F) {
            out += QChar(char16_t(0x2421));
            ++col;
        } else {
            out += c;
            ++col;
        }
    }
    if (columnMap) (*columnMap)[raw.size()] = int(out.size());
    return out;
}

void LargeFileView::paint(QPainter *p)
{
    if (!m_index)
        return;
    p->setFont(m_font);
    p->setRenderHint(QPainter::TextAntialiasing);
    const QFontMetricsF fm(m_font);
    const qreal gutter = gutterWidth();
    const qreal left = (m_lineNumbers ? gutter : kPadLeft) - m_hScroll;
    const int n = visibleLines() + 1;
    const int selA = qMin(m_cursorLine, m_anchorLine), selB = qMax(m_cursorLine, m_anchorLine);
    const QVector<LineFileIndex::Hit> hits = m_doc ? m_doc->search()->hitsBetween(m_top, m_top + n) : QVector<LineFileIndex::Hit>();
    int hi = 0;
    const QRectF textClip(gutter, 0, width() - gutter, height());

    for (int i = 0; i < n; ++i) {
        const int ln = m_top + i;
        if (ln >= lineCount()) break;
        const qreal y = kPadTop + i * m_lineHeight;
        bool truncated = false;
        const QString raw = m_index->line(ln, kMaxDisplayChars, &truncated);
        QVector<int> map;
        const QString text = displayText(raw, &map);

        p->save();
        p->setClipRect(textClip);
        if (ln >= selA && ln <= selB && selA != selB)
            p->fillRect(QRectF(gutter, y, width() - gutter, m_lineHeight), m_selectionColor);
        else if (ln == m_cursorLine && hasActiveFocus())
            p->fillRect(QRectF(gutter, y, width() - gutter, m_lineHeight), m_currentLineColor);
        while (hi < hits.size() && hits[hi].line < ln) ++hi;
        for (int k = hi; k < hits.size() && hits[k].line == ln; ++k) {
            const LineFileIndex::Hit &h = hits[k];
            if (h.column >= raw.size()) continue;
            const int c1 = map.value(h.column), c2 = map.value(qMin(int(raw.size()), h.column + h.length));
            const qreal x1 = fm.horizontalAdvance(text.left(c1)), x2 = fm.horizontalAdvance(text.left(c2));
            QColor c = m_searchColor;
            if (ln == m_cursorLine && h.column == m_hitColumn) c = m_selectionColor;
            p->fillRect(QRectF(left + x1, y, qMax<qreal>(2, x2 - x1), m_lineHeight), c);
        }
        p->setPen(m_textColor);
        p->drawText(QPointF(left, y + m_ascent), text);
        if (truncated) {
            p->setPen(m_gutterColor);
            p->drawText(QPointF(left + fm.horizontalAdvance(text) + m_charWidth, y + m_ascent), QStringLiteral("…"));
        }
        p->restore();

        if (m_lineNumbers) {
            const QString num = QString::number(ln + 1);
            p->setPen(ln == m_cursorLine ? m_textColor : m_gutterColor);
            p->drawText(QPointF(gutter - kGap - fm.horizontalAdvance(num), y + m_ascent), num);
        }
    }
}

void LargeFileView::keyPressEvent(QKeyEvent *e)
{
    const bool shift = e->modifiers() & Qt::ShiftModifier;
    if (e == QKeySequence::Copy) { copy(); e->accept(); return; }
    if (e == QKeySequence::SelectAll) { selectAll(); e->accept(); return; }
    int line = m_cursorLine;
    switch (e->key()) {
    case Qt::Key_Up: line -= 1; break;
    case Qt::Key_Down: line += 1; break;
    case Qt::Key_PageUp: line -= visibleLines() - 1; setTop(m_top - (visibleLines() - 1)); break;
    case Qt::Key_PageDown: line += visibleLines() - 1; setTop(m_top + (visibleLines() - 1)); break;
    case Qt::Key_Home:
        if (e->modifiers() & Qt::ControlModifier) line = 0; else { m_hScroll = 0; update(); e->accept(); return; }
        break;
    case Qt::Key_End:
        if (e->modifiers() & Qt::ControlModifier) line = lineCount() - 1; else { e->accept(); return; }
        break;
    case Qt::Key_Left: m_hScroll = qMax<qreal>(0, m_hScroll - m_charWidth * 4); update(); emit scrollChanged(); e->accept(); return;
    case Qt::Key_Right: setHorizontalPosition(horizontalPosition() + 0.05); e->accept(); return;
    default:
        e->ignore();
        return;
    }
    setCursorLine(line, shift);
    ensureVisible(m_cursorLine);
    e->accept();
}

void LargeFileView::mousePressEvent(QMouseEvent *e)
{
    forceActiveFocus(Qt::MouseFocusReason);
    const int ln = lineAt(e->position().y());
    if (e->button() == Qt::RightButton) {
        if (ln < qMin(m_cursorLine, m_anchorLine) || ln > qMax(m_cursorLine, m_anchorLine))
            setCursorLine(ln, false);
        emit contextMenuRequested(e->position().x(), e->position().y());
    } else {
        setCursorLine(ln, e->modifiers() & Qt::ShiftModifier);
    }
    e->accept();
}

void LargeFileView::mouseMoveEvent(QMouseEvent *e)
{
    const int ln = lineAt(e->position().y());
    setCursorLine(ln, true);
    if (e->position().y() < 0) setTop(m_top - 1);
    else if (e->position().y() > height()) setTop(m_top + 1);
    e->accept();
}

void LargeFileView::wheelEvent(QWheelEvent *e)
{
    if (e->modifiers() & Qt::ControlModifier) {
        const int steps = e->angleDelta().y() > 0 ? 1 : (e->angleDelta().y() < 0 ? -1 : 0);
        if (steps) emit zoomRequested(steps);
        e->accept();
        return;
    }
    QPointF delta = !e->pixelDelta().isNull() ? QPointF(e->pixelDelta()) / m_lineHeight
                                              : QPointF(e->angleDelta()) / 120.0 * 3;
    if (e->modifiers() & Qt::ShiftModifier)
        delta = QPointF(delta.y(), delta.x());
    if (delta.y() != 0) setTop(m_top - int(std::round(delta.y())));
    if (delta.x() != 0) {
        m_hScroll = qMax<qreal>(0, m_hScroll - delta.x() * m_charWidth * 3);
        update();
        emit scrollChanged();
    }
    e->accept();
}

void LargeFileView::geometryChange(const QRectF &n, const QRectF &o)
{
    QQuickPaintedItem::geometryChange(n, o);
    setTop(m_top);
    emit scrollChanged();
}

void LargeFileView::focusInEvent(QFocusEvent *e) { QQuickPaintedItem::focusInEvent(e); update(); }
void LargeFileView::focusOutEvent(QFocusEvent *e) { QQuickPaintedItem::focusOutEvent(e); update(); }
