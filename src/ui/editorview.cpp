// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "editorview.h"

#include "app/document.h"
#include "app/searchcontroller.h"
#include "core/highlighter.h"
#include "core/plainlayout.h"
#include "core/searchengine.h"
#include "core/textoperations.h"
#include "editorfont.h"

#include <QClipboard>
#include <QCursor>
#include <QFontDatabase>
#include <QGuiApplication>
#include <QInputMethod>
#include <QPainter>
#include <QStyleHints>
#include <QTextBlock>
#include <QTextDocument>
#include <QTextLayout>
#include <QtMath>

#include <cmath>

namespace {

// Texto da área de transferência pronto para inserir: só \n como quebra de linha
QString normalizedClipboardText(QClipboard::Mode mode)
{
    QString t = QGuiApplication::clipboard()->text(mode);
    if (t.contains(QLatin1Char('\r'))) {
        t.replace(QLatin1String("\r\n"), QLatin1String("\n"));
        t.replace(QLatin1Char('\r'), QLatin1Char('\n'));
    }
    return t;
}

QString toPlain(QString selected)
{
    // QTextCursor::selectedText usa U+2029 entre parágrafos
    selected.replace(QChar::ParagraphSeparator, QLatin1Char('\n'));
    return selected;
}

}   // namespace

EditorView::EditorView(QQuickItem *parent)
    : QQuickPaintedItem(parent)
{
    setFlag(ItemAcceptsInputMethod, true);
    setFlag(ItemIsFocusScope, false);
    setActiveFocusOnTab(true);
    setAcceptedMouseButtons(Qt::LeftButton | Qt::MiddleButton | Qt::RightButton);
    setAcceptHoverEvents(true);
    setCursor(Qt::IBeamCursor);
    setAntialiasing(true);
    setOpaquePainting(false);
    setFillColor(Qt::transparent);

    m_blinkTimer.setInterval(QGuiApplication::styleHints()->cursorFlashTime() / 2 > 0
                                 ? QGuiApplication::styleHints()->cursorFlashTime() / 2 : 530);
    connect(&m_blinkTimer, &QTimer::timeout, this, [this] {
        m_cursorOn = !m_cursorOn;
        update();
    });
    m_autoScroll.setInterval(40);
    connect(&m_autoScroll, &QTimer::timeout, this, [this] {
        if (!m_selecting) { m_autoScroll.stop(); return; }
        const qreal lh = m_layout ? m_layout->lineHeight() : 16;
        if (m_lastMouse.y() < 0) scrollBy(-lh * qMax(1.0, -m_lastMouse.y() / lh));
        else if (m_lastMouse.y() > height()) scrollBy(lh * qMax(1.0, (m_lastMouse.y() - height()) / lh));
        if (m_lastMouse.x() < textLeft()) scrollHorizontallyBy(-20);
        else if (m_lastMouse.x() > width()) scrollHorizontallyBy(20);
        selectByMode(positionAt(m_lastMouse), true);
    });
}

EditorView::~EditorView()
{
    saveViewState();
}

// ---------- Documento ----------

void EditorView::setDocument(Document *doc)
{
    if (doc == m_doc)
        return;
    saveViewState();
    for (const auto &c : std::as_const(m_connections))
        disconnect(c);
    m_connections.clear();
    m_doc = doc;
    if (m_doc) {
        m_connections << connect(m_doc, &Document::textDocumentChanged, this, &EditorView::rebind);
        m_connections << connect(m_doc, &Document::stateChanged, this, [this] { emit documentChanged(); update(); });
        SearchController *s = m_doc->search();
        m_connections << connect(s, &SearchController::found, this, [this](int start, int length, bool wrapped) {
            applySelection(start, start + length);
            ensureCursorVisible(true);
            if (wrapped)
                emit searchWrapped(false);
        });
        m_connections << connect(s, &SearchController::notFound, this, &EditorView::searchNotFound);
        m_connections << connect(s, &SearchController::resultsChanged, this, &EditorView::scheduleUpdate);
        m_connections << connect(s, &SearchController::activeChanged, this, &EditorView::scheduleUpdate);
    }
    rebind();
    emit documentChanged();
}

void EditorView::rebind()
{
    m_text = m_doc ? m_doc->textDocument() : nullptr;
    m_layout = m_doc ? m_doc->layout() : nullptr;
    m_maxTopValid = false;
    m_maxSeenWidth = 0;
    m_preedit.clear();
    if (!m_text) {
        m_cursor = QTextCursor();
        update();
        return;
    }
    m_cursor = QTextCursor(m_text);
    const Document::ViewState v = m_doc->viewState();
    const int maxPos = m_text->characterCount() - 1;
    m_cursor.setPosition(qBound(0, v.anchor, maxPos));
    m_cursor.setPosition(qBound(0, v.position, maxPos), QTextCursor::KeepAnchor);
    m_topBlock = qBound(0, v.topBlock, m_text->blockCount() - 1);
    m_topOffset = qMax<qreal>(0, v.topOffset);
    m_hScroll = qMax<qreal>(0, v.hScroll);

    m_connections << connect(m_text, &QTextDocument::contentsChange, this, [this](int pos, int removed, int added) {
        Q_UNUSED(pos) Q_UNUSED(removed) Q_UNUSED(added)
        m_maxTopValid = false;
        if (m_topBlock >= m_text->blockCount()) {
            m_topBlock = m_text->blockCount() - 1;
            m_topOffset = 0;
        }
        scheduleUpdate();
    });
    m_connections << connect(m_text, &QTextDocument::undoAvailable, this, &EditorView::undoChanged);
    m_connections << connect(m_text, &QTextDocument::redoAvailable, this, &EditorView::undoChanged);
    m_connections << connect(m_layout, &PlainLayout::layoutInvalidated, this, [this] {
        m_maxTopValid = false;
        scheduleUpdate();
    });
    if (Highlighter *h = m_doc->highlighter())
        m_connections << connect(h, &Highlighter::blocksHighlighted, this, [this](int first, int last) {
            if (last >= m_topBlock && first <= m_topBlock + m_visibleBlocks + 1)
                scheduleUpdate();
        });

    applyDocumentAppearance();
    applyLayoutParams();
    clampScroll();
    emit undoChanged();
    cursorMoved(false);
    emit scrollChanged();
    update();
}

void EditorView::applyDocumentAppearance()
{
    if (!m_doc)
        return;
    m_doc->setTheme(m_dark, m_textColor);
    m_doc->setHighlightingAllowed(m_syntax);
}

void EditorView::saveViewState()
{
    if (!m_doc || !m_text)
        return;
    Document::ViewState v;
    v.anchor = m_cursor.anchor();
    v.position = m_cursor.position();
    v.topBlock = m_topBlock;
    v.topOffset = m_topOffset;
    v.hScroll = m_hScroll;
    m_doc->setViewState(v);
}

// ---------- Aparência ----------

void EditorView::applyLayoutParams()
{
    if (!m_layout)
        return;
    m_layout->setFont(editorFont(m_fontFamily, m_fontPointSize));
    m_layout->setTabWidth(m_tabWidth);
    m_layout->setShowWhitespace(m_showWhitespace);
    m_layout->setLineSpacing(m_lineSpacing);
    m_layout->setWrapWidth(m_wordWrap ? textAreaWidth() : 0);
    if (m_wordWrap)
        m_hScroll = 0;
    m_maxTopValid = false;
}

#define TEXTUS_SETTER(name, member, after) \
    if (member == name) return; \
    member = name; \
    after; \
    emit appearanceChanged(); \
    update();

void EditorView::setFontFamily(const QString &f) { TEXTUS_SETTER(f, m_fontFamily, applyLayoutParams()) }
void EditorView::setFontPointSize(qreal s) { TEXTUS_SETTER(s, m_fontPointSize, applyLayoutParams(); ensureCursorVisible()) }
void EditorView::setLineSpacing(qreal f) { TEXTUS_SETTER(f, m_lineSpacing, applyLayoutParams()) }
void EditorView::setTabWidth(int w) { TEXTUS_SETTER(w, m_tabWidth, applyLayoutParams()) }
void EditorView::setWordWrap(bool on) { TEXTUS_SETTER(on, m_wordWrap, applyLayoutParams(); ensureCursorVisible(); emit scrollChanged()) }
void EditorView::setShowLineNumbers(bool on) { TEXTUS_SETTER(on, m_lineNumbers, applyLayoutParams()) }
void EditorView::setHighlightCurrentLine(bool on) { TEXTUS_SETTER(on, m_highlightLine, (void)0) }
void EditorView::setShowWhitespace(bool on) { TEXTUS_SETTER(on, m_showWhitespace, applyLayoutParams()) }
void EditorView::setCursorBlink(bool on) { TEXTUS_SETTER(on, m_blink, resetBlink()) }
void EditorView::setSyntaxHighlighting(bool on) { TEXTUS_SETTER(on, m_syntax, applyDocumentAppearance()) }
void EditorView::setDarkTheme(bool on) { TEXTUS_SETTER(on, m_dark, applyDocumentAppearance()) }
void EditorView::setTextColor(const QColor &c) { TEXTUS_SETTER(c, m_textColor, applyDocumentAppearance()) }
void EditorView::setSelectionColor(const QColor &c) { TEXTUS_SETTER(c, m_selectionColor, (void)0) }
void EditorView::setCurrentLineColor(const QColor &c) { TEXTUS_SETTER(c, m_currentLineColor, (void)0) }
void EditorView::setGutterColor(const QColor &c) { TEXTUS_SETTER(c, m_gutterColor, (void)0) }
void EditorView::setCursorColor(const QColor &c) { TEXTUS_SETTER(c, m_cursorColor, (void)0) }
void EditorView::setSearchColor(const QColor &c) { TEXTUS_SETTER(c, m_searchColor, (void)0) }

#undef TEXTUS_SETTER

void EditorView::geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry)
{
    QQuickPaintedItem::geometryChange(newGeometry, oldGeometry);
    if (newGeometry.size() != oldGeometry.size()) {
        if (m_wordWrap)
            applyLayoutParams();
        m_maxTopValid = false;
        clampScroll();
        emit scrollChanged();
    }
}

qreal EditorView::gutterWidth() const
{
    if (!m_lineNumbers || !m_layout || !m_text)
        return 0;
    const int digits = qMax(3, int(std::log10(qMax(1, m_text->blockCount()))) + 1);
    return kPadLeft + digits * m_layout->charWidth() + kGutterGap;
}

qreal EditorView::textAreaWidth() const
{
    return qMax<qreal>(40, width() - textLeft() - kPadRight);
}

qreal EditorView::contentWidth() const
{
    if (!m_layout || !m_doc)
        return 0;
    return qMax(m_maxSeenWidth, m_doc->longestLine() * m_layout->charWidth()) + m_layout->charWidth() * 2;
}

void EditorView::scheduleUpdate()
{
    if (m_updatePending)
        return;
    m_updatePending = true;
    QMetaObject::invokeMethod(this, [this] {
        m_updatePending = false;
        update();
        emit scrollChanged();
    }, Qt::QueuedConnection);
}

// ---------- Rolagem ----------

qreal EditorView::blockHeight(const QTextBlock &b) const
{
    return m_layout->layoutBlock(b) * m_layout->lineHeight();
}

void EditorView::computeMaxTop() const
{
    m_maxTopValid = true;
    m_maxTopBlock = 0;
    m_maxTopOffset = 0;
    if (!m_text || !m_layout)
        return;
    const qreal avail = height() - kPadTop * 2;
    qreal acc = 0;
    for (QTextBlock b = m_text->lastBlock(); b.isValid(); b = b.previous()) {
        const qreal h = blockHeight(b);
        if (acc + h >= avail) {
            m_maxTopBlock = b.blockNumber();
            m_maxTopOffset = acc + h - avail;
            return;
        }
        acc += h;
    }
}

void EditorView::clampScroll()
{
    if (!m_text || !m_layout)
        return;
    if (!m_maxTopValid)
        computeMaxTop();
    m_topBlock = qBound(0, m_topBlock, m_text->blockCount() - 1);
    if (m_topBlock > m_maxTopBlock || (m_topBlock == m_maxTopBlock && m_topOffset > m_maxTopOffset)) {
        m_topBlock = m_maxTopBlock;
        m_topOffset = m_maxTopOffset;
    }
    if (m_topOffset < 0)
        m_topOffset = 0;
    const qreal maxH = m_wordWrap ? 0 : qMax<qreal>(0, contentWidth() - textAreaWidth());
    m_hScroll = qBound<qreal>(0, m_hScroll, maxH);
}

void EditorView::scrollBy(qreal dy)
{
    if (!m_text || !m_layout || dy == 0)
        return;
    m_topOffset += dy;
    if (dy > 0) {
        QTextBlock b = m_text->findBlockByNumber(m_topBlock);
        while (b.isValid() && m_topOffset >= blockHeight(b) && b.next().isValid()) {
            m_topOffset -= blockHeight(b);
            b = b.next();
        }
        m_topBlock = b.blockNumber();
    } else {
        QTextBlock b = m_text->findBlockByNumber(m_topBlock);
        while (m_topOffset < 0 && b.previous().isValid()) {
            b = b.previous();
            m_topOffset += blockHeight(b);
        }
        m_topBlock = b.blockNumber();
        if (m_topOffset < 0)
            m_topOffset = 0;
    }
    clampScroll();
    saveViewState();
    update();
    emit scrollChanged();
}

void EditorView::scrollHorizontallyBy(qreal dx)
{
    if (m_wordWrap || dx == 0)
        return;
    m_hScroll += dx;
    clampScroll();
    update();
    emit scrollChanged();
}

int EditorView::visibleLineCount() const
{
    const qreal lh = m_layout ? m_layout->lineHeight() : 16;
    return qMax(1, int((height() - kPadTop * 2) / lh));
}

qreal EditorView::verticalPosition() const
{
    if (!m_text || !m_layout)
        return 0;
    if (!m_maxTopValid)
        computeMaxTop();
    const qreal maxTop = m_maxTopBlock + m_maxTopOffset / qMax<qreal>(1, blockHeight(m_text->findBlockByNumber(m_maxTopBlock)));
    if (maxTop <= 0)
        return 0;
    const qreal top = m_topBlock + m_topOffset / qMax<qreal>(1, blockHeight(m_text->findBlockByNumber(m_topBlock)));
    return qBound<qreal>(0, top / maxTop, 1);
}

void EditorView::setVerticalPosition(qreal f)
{
    if (!m_text || !m_layout)
        return;
    if (!m_maxTopValid)
        computeMaxTop();
    const qreal maxTop = m_maxTopBlock + m_maxTopOffset / qMax<qreal>(1, blockHeight(m_text->findBlockByNumber(m_maxTopBlock)));
    const qreal target = qBound<qreal>(0, f, 1) * maxTop;
    m_topBlock = int(std::floor(target));
    m_topOffset = (target - m_topBlock) * blockHeight(m_text->findBlockByNumber(m_topBlock));
    clampScroll();
    saveViewState();
    update();
    emit scrollChanged();
}

qreal EditorView::verticalSize() const
{
    if (!m_text)
        return 1;
    if (!m_maxTopValid)
        computeMaxTop();
    if (m_maxTopBlock == 0 && m_maxTopOffset <= 0)
        return 1;
    return qBound<qreal>(0.02, qreal(m_visibleBlocks) / qMax(1, m_text->blockCount()), 1);
}

qreal EditorView::horizontalPosition() const
{
    const qreal range = contentWidth() - textAreaWidth();
    return range > 0 && !m_wordWrap ? qBound<qreal>(0, m_hScroll / range, 1) : 0;
}

void EditorView::setHorizontalPosition(qreal f)
{
    const qreal range = contentWidth() - textAreaWidth();
    if (range <= 0 || m_wordWrap)
        return;
    m_hScroll = qBound<qreal>(0, f, 1) * range;
    update();
    emit scrollChanged();
}

qreal EditorView::horizontalSize() const
{
    if (m_wordWrap)
        return 1;
    const qreal cw = contentWidth();
    return cw > textAreaWidth() ? qBound<qreal>(0.02, textAreaWidth() / cw, 1) : 1;
}

void EditorView::ensureCursorVisible(bool center)
{
    if (!m_text || !m_layout || height() <= 0)
        return;
    const QTextBlock cb = m_cursor.block();
    QTextLayout *tl = cb.layout();
    m_layout->layoutBlock(cb);
    const int posInBlock = m_cursor.position() - cb.position();
    const QTextLine line = tl->lineForTextPosition(posInBlock);
    const qreal lh = m_layout->lineHeight();
    const qreal lineY = line.isValid() ? line.lineNumber() * lh : 0;
    const qreal avail = height() - kPadTop * 2;
    const int cbn = cb.blockNumber();

    bool far = cbn < m_topBlock || cbn - m_topBlock > visibleLineCount() * 2 + 2;
    if (!far && !center) {
        if (cbn == m_topBlock && lineY < m_topOffset) {
            m_topOffset = lineY;
        } else {
            // Distância do topo da tela até a linha do cursor
            qreal y = -m_topOffset;
            for (QTextBlock b = m_text->findBlockByNumber(m_topBlock); b.isValid() && b != cb; b = b.next())
                y += blockHeight(b);
            y += lineY;
            if (y < 0)
                scrollBy(y);
            else if (y + lh > avail)
                scrollBy(y + lh - avail);
        }
    } else {
        // Longe (ou pedido): põe a linha no topo e sobe um pouco para ela ficar no meio
        m_topBlock = cbn;
        m_topOffset = lineY;
        scrollBy(-(center || far ? avail / 3 : 0));
    }
    // Horizontal
    if (!m_wordWrap && line.isValid()) {
        const qreal x = line.cursorToX(posInBlock + (m_preedit.isEmpty() ? 0 : m_preeditCursor));
        const qreal w = textAreaWidth();
        const qreal margin = m_layout->charWidth() * 4;
        if (x < m_hScroll)
            m_hScroll = qMax<qreal>(0, x - margin);
        else if (x > m_hScroll + w - m_layout->charWidth())
            m_hScroll = x - w + margin;
        m_maxSeenWidth = qMax(m_maxSeenWidth, x);
    }
    clampScroll();
    saveViewState();
    update();
    emit scrollChanged();
}

void EditorView::centerCursor()
{
    ensureCursorVisible(true);
}

// ---------- Desenho ----------

void EditorView::collectVisible(QVector<VisibleBlock> *out)
{
    out->clear();
    if (!m_text || !m_layout)
        return;
    qreal y = kPadTop - m_topOffset;
    for (QTextBlock b = m_text->findBlockByNumber(m_topBlock); b.isValid() && y < height(); b = b.next()) {
        const qreal h = blockHeight(b);
        out->append(VisibleBlock{b.blockNumber(), b.position(), b.length(), y, h});
        y += h;
    }
}

void EditorView::paint(QPainter *p)
{
    if (!m_text || !m_layout)
        return;
    p->setRenderHint(QPainter::TextAntialiasing, true);
    const qreal lh = m_layout->lineHeight();

    // Cores do que vai aparecer: colore sincronamente se faltar pouco
    if (Highlighter *h = m_doc->highlighter())
        h->ensureHighlighted(m_topBlock + m_visibleBlocks + 2);

    QVector<VisibleBlock> vis;
    collectVisible(&vis);
    m_visibleBlocks = qMax(1, int(vis.size()));
    if (vis.isEmpty())
        return;

    const qreal left = textLeft();
    const qreal gutter = gutterWidth();
    const QRectF textClip(gutter, 0, width() - gutter, height());
    const int selStart = m_cursor.selectionStart();
    const int selEnd = m_cursor.selectionEnd();
    const bool hasSel = selStart != selEnd;
    const QTextBlock cursorBlock = m_cursor.block();
    const int cursorBlockNumber = cursorBlock.blockNumber();
    const int cursorInBlock = m_cursor.position() - cursorBlock.position();

    p->save();
    p->setClipRect(textClip);

    // Linha atual
    if (m_highlightLine && !hasSel && hasActiveFocus()) {
        for (const VisibleBlock &v : vis) {
            if (v.number != cursorBlockNumber)
                continue;
            const QTextLine line = cursorBlock.layout()->lineForTextPosition(cursorInBlock);
            const qreal y = v.y + (line.isValid() ? line.lineNumber() * lh : 0);
            p->fillRect(QRectF(gutter, y, width() - gutter, lh), m_currentLineColor);
        }
    }

    // Ocorrências da pesquisa
    const VisibleBlock &firstVis = vis.first();
    const VisibleBlock &lastVis = vis.last();
    const QVector<Search::Match> matches =
        m_doc->search()->matchesBetween(firstVis.position, lastVis.position + lastVis.length);
    if (!matches.isEmpty()) {
        int vi = 0;
        for (const Search::Match &m : matches) {
            while (vi < vis.size() && vis[vi].position + vis[vi].length <= m.start)
                ++vi;
            for (int k = vi; k < vis.size() && vis[k].position < m.start + m.length; ++k) {
                const VisibleBlock &v = vis[k];
                const QTextBlock b = m_text->findBlockByNumber(v.number);
                QTextLayout *tl = b.layout();
                const int s = qMax(0, m.start - v.position);
                const int e = qMin(v.length - 1, m.start + m.length - v.position);
                for (int li = 0; li < tl->lineCount(); ++li) {
                    const QTextLine line = tl->lineAt(li);
                    const int ls = line.textStart(), le = line.textStart() + line.textLength();
                    if (e <= ls || s >= le) continue;
                    const qreal x1 = line.cursorToX(qMax(s, ls));
                    const qreal x2 = line.cursorToX(qMin(e, le));
                    p->fillRect(QRectF(left - m_hScroll + x1, v.y + li * lh, qMax<qreal>(2, x2 - x1), lh), m_searchColor);
                }
            }
        }
    }

    // Texto (com a seleção)
    p->setPen(m_textColor);
    for (const VisibleBlock &v : vis) {
        const QTextBlock b = m_text->findBlockByNumber(v.number);
        QTextLayout *tl = b.layout();
        QList<QTextLayout::FormatRange> selections;
        const int bs = v.position, be = v.position + v.length;    // be inclui o separador
        if (hasSel && selStart < be && selEnd > bs) {
            QTextLayout::FormatRange r;
            r.start = qMax(0, selStart - bs);
            r.length = qMin(v.length - 1, selEnd - bs) - r.start;
            r.format.setBackground(m_selectionColor);
            if (r.length > 0)
                selections.append(r);
            // Quebra de linha selecionada: um pedacinho além do fim da linha
            if (selEnd > be - 1) {
                const QTextLine last = tl->lineAt(tl->lineCount() - 1);
                if (last.isValid()) {
                    const qreal x = last.cursorToX(v.length - 1);
                    p->fillRect(QRectF(left - m_hScroll + x, v.y + (tl->lineCount() - 1) * lh,
                                       m_layout->charWidth() * 0.6, lh), m_selectionColor);
                }
            }
        }
        tl->draw(p, QPointF(left - m_hScroll, v.y), selections, textClip);
        if (!m_wordWrap && tl->lineCount() > 0)
            m_maxSeenWidth = qMax(m_maxSeenWidth, tl->lineAt(0).naturalTextWidth());

        // Cursor
        if (v.number == cursorBlockNumber && hasActiveFocus() && m_cursorOn) {
            int cpos = cursorInBlock;
            if (!m_preedit.isEmpty())
                cpos += m_preeditCursor;
            p->save();
            p->setPen(m_cursorColor);
            tl->drawCursor(p, QPointF(left - m_hScroll, v.y), cpos, 2);
            p->restore();
        }
    }
    p->restore();

    // Numeração das linhas
    if (m_lineNumbers) {
        p->setFont(m_layout->font());
        const QFontMetricsF fm(m_layout->font());
        const qreal right = gutter - kGutterGap;
        for (const VisibleBlock &v : vis) {
            const QString num = QString::number(v.number + 1);
            const qreal w = fm.horizontalAdvance(num);
            p->setPen(v.number == cursorBlockNumber ? m_textColor : m_gutterColor);
            p->drawText(QPointF(right - w, v.y + m_layout->ascent()), num);
        }
    }
}

// ---------- Posições ----------

int EditorView::positionAt(const QPointF &point)
{
    if (!m_text || !m_layout)
        return 0;
    const qreal lh = m_layout->lineHeight();
    qreal y = kPadTop - m_topOffset;
    QTextBlock b = m_text->findBlockByNumber(m_topBlock);
    QTextBlock lastSeen = b;
    const qreal x = point.x() - textLeft() + m_hScroll;
    if (point.y() < y) {
        m_layout->layoutBlock(b);
        return b.position() + b.layout()->lineAt(0).xToCursor(x);
    }
    while (b.isValid()) {
        const qreal h = blockHeight(b);
        if (point.y() < y + h) {
            QTextLayout *tl = b.layout();
            const int li = qBound(0, int((point.y() - y) / lh), tl->lineCount() - 1);
            return b.position() + tl->lineAt(li).xToCursor(x);
        }
        y += h;
        lastSeen = b;
        if (y > height() + lh * 4)
            break;
        b = b.next();
    }
    // Abaixo do texto: última linha visual do último bloco visto
    m_layout->layoutBlock(lastSeen);
    QTextLayout *tl = lastSeen.layout();
    return lastSeen.position() + tl->lineAt(tl->lineCount() - 1).xToCursor(x);
}

QRectF EditorView::cursorRect()
{
    if (!m_text || !m_layout)
        return QRectF();
    const QTextBlock cb = m_cursor.block();
    qreal y = kPadTop - m_topOffset;
    QTextBlock b = m_text->findBlockByNumber(m_topBlock);
    if (cb.blockNumber() < m_topBlock)
        return QRectF(textLeft(), 0, 2, m_layout->lineHeight());
    for (int n = 0; b.isValid() && b != cb && n < 400; b = b.next(), ++n)
        y += blockHeight(b);
    m_layout->layoutBlock(cb);
    const int pos = m_cursor.position() - cb.position() + (m_preedit.isEmpty() ? 0 : m_preeditCursor);
    const QTextLine line = cb.layout()->lineForTextPosition(qMin(pos, cb.length() - 1));
    if (!line.isValid())
        return QRectF(textLeft(), y, 2, m_layout->lineHeight());
    return QRectF(textLeft() - m_hScroll + line.cursorToX(pos), y + line.lineNumber() * m_layout->lineHeight(),
                  2, m_layout->lineHeight());
}

// ---------- Estado ----------

int EditorView::cursorPosition() const { return m_text ? m_cursor.position() : 0; }
int EditorView::line() const { return m_text ? m_cursor.blockNumber() + 1 : 1; }
int EditorView::column() const { return m_text ? m_cursor.positionInBlock() + 1 : 1; }
int EditorView::selectionLength() const { return m_text ? m_cursor.selectionEnd() - m_cursor.selectionStart() : 0; }
bool EditorView::hasSelection() const { return m_text && m_cursor.hasSelection(); }
bool EditorView::canUndo() const { return m_text && m_text->isUndoAvailable(); }
bool EditorView::canRedo() const { return m_text && m_text->isRedoAvailable(); }
bool EditorView::readOnly() const { return !m_doc || m_doc->readOnly(); }

void EditorView::cursorMoved(bool ensureVisible)
{
    if (ensureVisible)
        ensureCursorVisible();
    resetBlink();
    if (m_doc)
        m_doc->search()->selectionChanged(m_cursor.selectionStart(), m_cursor.selectionEnd());
    saveViewState();
    emit cursorChanged();
    if (QInputMethod *im = QGuiApplication::inputMethod(); im && hasActiveFocus())
        im->update(Qt::ImQueryInput);
    update();
}

void EditorView::resetBlink()
{
    m_cursorOn = true;
    if (m_blink && hasActiveFocus())
        m_blinkTimer.start();
    else
        m_blinkTimer.stop();
}

void EditorView::updatePrimarySelection()
{
    QClipboard *cb = QGuiApplication::clipboard();
    if (cb->supportsSelection() && m_cursor.hasSelection())
        cb->setText(toPlain(m_cursor.selectedText()), QClipboard::Selection);
}

void EditorView::applySelection(int anchor, int position)
{
    if (!m_text)
        return;
    const int maxPos = m_text->characterCount() - 1;
    m_cursor.setPosition(qBound(0, anchor, maxPos));
    m_cursor.setPosition(qBound(0, position, maxPos), QTextCursor::KeepAnchor);
    cursorMoved();
}

// ---------- Edição ----------

void EditorView::undo()
{
    if (!m_text || readOnly()) return;
    m_text->undo(&m_cursor);
    cursorMoved();
}

void EditorView::redo()
{
    if (!m_text || readOnly()) return;
    m_text->redo(&m_cursor);
    cursorMoved();
}

void EditorView::copy()
{
    if (!m_text || !m_cursor.hasSelection()) return;
    QGuiApplication::clipboard()->setText(toPlain(m_cursor.selectedText()));
}

void EditorView::cut()
{
    if (!m_text || !m_cursor.hasSelection() || readOnly()) return;
    copy();
    m_cursor.removeSelectedText();
    cursorMoved();
}

void EditorView::paste()
{
    if (!m_text || readOnly()) return;
    insertText(normalizedClipboardText(QClipboard::Clipboard));
}

void EditorView::selectAll()
{
    if (!m_text) return;
    m_cursor.select(QTextCursor::Document);
    updatePrimarySelection();
    cursorMoved(false);
}

void EditorView::select(int start, int end)
{
    applySelection(start, end);
}

QString EditorView::selectedText() const
{
    return m_text ? toPlain(m_cursor.selectedText()) : QString();
}

void EditorView::insertText(const QString &text)
{
    if (!m_text || readOnly() || (text.isEmpty() && !m_cursor.hasSelection()))
        return;
    m_cursor.insertText(text);
    cursorMoved();
}

void EditorView::goToLine(int line, int column)
{
    if (!m_text) return;
    const QTextBlock b = m_text->findBlockByNumber(qBound(1, line, m_text->blockCount()) - 1);
    const int pos = b.position() + qBound(0, column - 1, b.length() - 1);
    m_cursor.setPosition(pos);
    ensureCursorVisible(true);
    cursorMoved(false);
}

static TextOps::Selection sel(const QTextCursor &c) { return TextOps::Selection{c.anchor(), c.position()}; }

void EditorView::duplicateLines()
{
    if (!m_text || readOnly()) return;
    const TextOps::Selection s = TextOps::duplicateLines(m_text, sel(m_cursor));
    applySelection(s.anchor, s.position);
}

void EditorView::deleteLines()
{
    if (!m_text || readOnly()) return;
    const TextOps::Selection s = TextOps::deleteLines(m_text, sel(m_cursor));
    applySelection(s.anchor, s.position);
}

void EditorView::moveLines(bool up)
{
    if (!m_text || readOnly()) return;
    const TextOps::Selection s = TextOps::moveLines(m_text, sel(m_cursor), up);
    applySelection(s.anchor, s.position);
}

void EditorView::indent()
{
    if (!m_text || readOnly()) return;
    const TextOps::Selection s = TextOps::indentLines(m_text, sel(m_cursor), {m_tabWidth, m_insertSpaces});
    applySelection(s.anchor, s.position);
}

void EditorView::unindent()
{
    if (!m_text || readOnly()) return;
    const TextOps::Selection s = TextOps::unindentLines(m_text, sel(m_cursor), {m_tabWidth, m_insertSpaces});
    applySelection(s.anchor, s.position);
}

void EditorView::changeCase(bool upper)
{
    if (!m_text || readOnly()) return;
    const TextOps::Selection s = TextOps::changeCase(m_text, sel(m_cursor), upper);
    applySelection(s.anchor, s.position);
}

int EditorView::trimTrailingWhitespace()
{
    if (!m_text || readOnly()) return 0;
    int n = 0;
    const TextOps::Selection s = TextOps::trimTrailingWhitespace(m_text, sel(m_cursor), false, &n);
    applySelection(s.anchor, s.position);
    return n;
}

int EditorView::tabsToSpaces()
{
    if (!m_text || readOnly()) return 0;
    int n = 0;
    const TextOps::Selection s = TextOps::tabsToSpaces(m_text, sel(m_cursor), m_tabWidth, m_cursor.hasSelection(), &n);
    applySelection(s.anchor, s.position);
    return n;
}

void EditorView::findNext(bool backward)
{
    if (!m_doc) return;
    m_doc->search()->setActive(true);
    m_doc->search()->requestFind(m_cursor.selectionStart(), m_cursor.selectionEnd(), backward);
}

bool EditorView::replaceCurrent(const QString &replacement)
{
    if (!m_doc || !m_text || readOnly())
        return false;
    SearchController *s = m_doc->search();
    const QRegularExpression re = s->expression();
    const QString selected = toPlain(m_cursor.selectedText());
    const QRegularExpressionMatch m = Search::matchExactly(re, selected);
    bool replaced = false;
    if (m.hasMatch()) {
        m_cursor.insertText(Search::expandReplacement(replacement, m, s->regex()));
        replaced = true;
        cursorMoved();
    }
    findNext(false);
    return replaced;
}

void EditorView::insertNewline()
{
    QString indent;
    if (m_autoIndent) {
        const QString line = m_cursor.block().text();
        indent = TextOps::leadingWhitespace(line.left(m_cursor.positionInBlock()));
    }
    m_cursor.insertText(QStringLiteral("\n") + indent);
}

void EditorView::insertTab()
{
    if (m_cursor.hasSelection()) {
        const QTextBlock a = m_text->findBlock(m_cursor.selectionStart());
        const QTextBlock b = m_text->findBlock(m_cursor.selectionEnd());
        if (a != b) {                    // várias linhas: indenta todas
            indent();
            return;
        }
    }
    const int col = TextOps::visualColumn(m_cursor.block().text(), m_cursor.positionInBlock(), m_tabWidth);
    m_cursor.insertText(TextOps::indentUnit({m_tabWidth, m_insertSpaces}, col));
}

void EditorView::smartBackspace()
{
    if (!m_cursor.hasSelection() && m_insertSpaces) {
        const QString before = m_cursor.block().text().left(m_cursor.positionInBlock());
        if (!before.isEmpty() && before.trimmed().isEmpty() && !before.contains(QLatin1Char('\t'))) {
            // Só espaços antes do cursor: volta até a parada de tabulação anterior
            const int col = int(before.size());
            const int target = ((col - 1) / m_tabWidth) * m_tabWidth;
            m_cursor.movePosition(QTextCursor::Left, QTextCursor::KeepAnchor, col - target);
            m_cursor.removeSelectedText();
            return;
        }
    }
    m_cursor.deletePreviousChar();
}

void EditorView::smartHome(bool select)
{
    const QTextBlock b = m_cursor.block();
    m_layout->layoutBlock(b);
    const int pos = m_cursor.positionInBlock();
    const QTextLine line = b.layout()->lineForTextPosition(pos);
    const QTextCursor::MoveMode mode = select ? QTextCursor::KeepAnchor : QTextCursor::MoveAnchor;
    if (line.isValid() && line.lineNumber() > 0) {
        m_cursor.movePosition(QTextCursor::StartOfLine, mode);
        return;
    }
    // Primeira linha visual: alterna entre o primeiro caractere visível e a coluna 0
    const int indent = int(TextOps::leadingWhitespace(b.text()).size());
    const int target = pos == indent ? 0 : indent;
    m_cursor.setPosition(b.position() + target, mode);
}

void EditorView::moveCursor(QTextCursor::MoveOperation op, bool select, int n)
{
    // Para cima/baixo o QTextCursor precisa do layout das linhas envolvidas atualizado
    if (op == QTextCursor::Up || op == QTextCursor::Down || op == QTextCursor::StartOfLine
        || op == QTextCursor::EndOfLine) {
        QTextBlock b = m_cursor.block();
        m_layout->layoutBlock(b);
        int k = 0;
        for (QTextBlock x = b.previous(); x.isValid() && k < n + 1; x = x.previous(), ++k)
            m_layout->layoutBlock(x);
        k = 0;
        for (QTextBlock x = b.next(); x.isValid() && k < n + 1; x = x.next(), ++k)
            m_layout->layoutBlock(x);
    }
    m_cursor.movePosition(op, select ? QTextCursor::KeepAnchor : QTextCursor::MoveAnchor, n);
}

// ---------- Teclado ----------

bool EditorView::event(QEvent *e)
{
    if (e->type() == QEvent::ShortcutOverride) {
        // Teclas que são do editor (não deixar um atalho da janela pegar)
        auto *ke = static_cast<QKeyEvent *>(e);
        const Qt::KeyboardModifiers mods = ke->modifiers() & ~Qt::KeypadModifier;
        const bool plainText = !ke->text().isEmpty() && ke->text().at(0).isPrint()
                               && !(mods & (Qt::ControlModifier | Qt::MetaModifier));
        if (plainText || ke == QKeySequence::Copy || ke == QKeySequence::Cut || ke == QKeySequence::Paste
            || ke == QKeySequence::Undo || ke == QKeySequence::Redo || ke == QKeySequence::SelectAll
            || ke == QKeySequence::Delete || ke == QKeySequence::DeleteStartOfWord
            || ke == QKeySequence::DeleteEndOfWord || ke->key() == Qt::Key_Backspace
            || ke->key() == Qt::Key_Home || ke->key() == Qt::Key_End
            || ((ke->key() == Qt::Key_Left || ke->key() == Qt::Key_Right || ke->key() == Qt::Key_Up
                 || ke->key() == Qt::Key_Down) && !(mods & Qt::AltModifier))
            || (ke->key() == Qt::Key_Y && mods == Qt::ControlModifier)) {
            e->accept();
            return true;
        }
    }
    return QQuickPaintedItem::event(e);
}

void EditorView::keyPressEvent(QKeyEvent *e)
{
    if (!m_text) {
        e->ignore();
        return;
    }
    const bool ro = readOnly();
    auto done = [&](bool edit) {
        if (edit && ro) return;
        cursorMoved();
        if (m_cursor.hasSelection())
            updatePrimarySelection();
        e->accept();
    };

    // Área de transferência e desfazer
    if (e == QKeySequence::Copy) { copy(); e->accept(); return; }
    if (e == QKeySequence::Cut) { cut(); e->accept(); return; }
    if (e == QKeySequence::Paste) { paste(); e->accept(); return; }
    if (e == QKeySequence::Undo) { undo(); e->accept(); return; }
    if (e == QKeySequence::Redo || (e->key() == Qt::Key_Y && e->modifiers() == Qt::ControlModifier)) {
        redo(); e->accept(); return;
    }
    if (e == QKeySequence::SelectAll) { selectAll(); e->accept(); return; }

    // Movimento
    struct Nav { QKeySequence::StandardKey key; QTextCursor::MoveOperation op; bool select; };
    static const Nav navs[] = {
        {QKeySequence::MoveToNextChar, QTextCursor::Right, false},
        {QKeySequence::MoveToPreviousChar, QTextCursor::Left, false},
        {QKeySequence::MoveToNextWord, QTextCursor::NextWord, false},
        {QKeySequence::MoveToPreviousWord, QTextCursor::PreviousWord, false},
        {QKeySequence::MoveToNextLine, QTextCursor::Down, false},
        {QKeySequence::MoveToPreviousLine, QTextCursor::Up, false},
        {QKeySequence::MoveToEndOfLine, QTextCursor::EndOfLine, false},
        {QKeySequence::MoveToStartOfDocument, QTextCursor::Start, false},
        {QKeySequence::MoveToEndOfDocument, QTextCursor::End, false},
        {QKeySequence::SelectNextChar, QTextCursor::Right, true},
        {QKeySequence::SelectPreviousChar, QTextCursor::Left, true},
        {QKeySequence::SelectNextWord, QTextCursor::NextWord, true},
        {QKeySequence::SelectPreviousWord, QTextCursor::PreviousWord, true},
        {QKeySequence::SelectNextLine, QTextCursor::Down, true},
        {QKeySequence::SelectPreviousLine, QTextCursor::Up, true},
        {QKeySequence::SelectEndOfLine, QTextCursor::EndOfLine, true},
        {QKeySequence::SelectStartOfDocument, QTextCursor::Start, true},
        {QKeySequence::SelectEndOfDocument, QTextCursor::End, true},
    };
    if (e == QKeySequence::MoveToStartOfLine) { smartHome(false); done(false); return; }
    if (e == QKeySequence::SelectStartOfLine) { smartHome(true); done(false); return; }
    for (const Nav &n : navs) {
        if (e == n.key) {
            // Seta com seleção sem Shift: vai para a ponta da seleção
            if (!n.select && m_cursor.hasSelection() && (n.op == QTextCursor::Left || n.op == QTextCursor::Right)) {
                m_cursor.setPosition(n.op == QTextCursor::Left ? m_cursor.selectionStart() : m_cursor.selectionEnd());
            } else {
                moveCursor(n.op, n.select);
            }
            done(false);
            return;
        }
    }
    if (e == QKeySequence::MoveToNextPage || e == QKeySequence::SelectNextPage
        || e == QKeySequence::MoveToPreviousPage || e == QKeySequence::SelectPreviousPage) {
        const bool down = e == QKeySequence::MoveToNextPage || e == QKeySequence::SelectNextPage;
        const bool select = e == QKeySequence::SelectNextPage || e == QKeySequence::SelectPreviousPage;
        const int lines = qMax(1, visibleLineCount() - 1);
        scrollBy((down ? 1 : -1) * lines * m_layout->lineHeight());
        moveCursor(down ? QTextCursor::Down : QTextCursor::Up, select, lines);
        done(false);
        return;
    }

    if (ro) {
        e->ignore();
        return;
    }

    // Apagar
    if (e == QKeySequence::DeleteStartOfWord) {
        if (!m_cursor.hasSelection()) m_cursor.movePosition(QTextCursor::PreviousWord, QTextCursor::KeepAnchor);
        m_cursor.removeSelectedText();
        done(true);
        return;
    }
    if (e == QKeySequence::DeleteEndOfWord) {
        if (!m_cursor.hasSelection()) m_cursor.movePosition(QTextCursor::NextWord, QTextCursor::KeepAnchor);
        m_cursor.removeSelectedText();
        done(true);
        return;
    }
    if (e->key() == Qt::Key_Backspace && !(e->modifiers() & (Qt::ControlModifier | Qt::AltModifier))) {
        smartBackspace();
        done(true);
        return;
    }
    if (e == QKeySequence::Delete) {
        m_cursor.deleteChar();
        done(true);
        return;
    }
    if (e->key() == Qt::Key_Return || e->key() == Qt::Key_Enter) {
        if (e->modifiers() & (Qt::ControlModifier | Qt::AltModifier)) { e->ignore(); return; }
        insertNewline();
        done(true);
        return;
    }
    if (e->key() == Qt::Key_Tab && !(e->modifiers() & (Qt::ControlModifier | Qt::AltModifier))) {
        insertTab();
        done(true);
        return;
    }
    if (e->key() == Qt::Key_Backtab && !(e->modifiers() & (Qt::ControlModifier | Qt::AltModifier))) {
        unindent();
        e->accept();
        return;
    }
    if (e->key() == Qt::Key_Escape) {
        e->ignore();
        return;
    }

    // Texto digitado (AltGr gera texto com Ctrl+Alt em alguns teclados)
    const Qt::KeyboardModifiers mods = e->modifiers();
    const bool ctrlLike = (mods & (Qt::ControlModifier | Qt::MetaModifier))
                          && (mods & (Qt::ControlModifier | Qt::AltModifier)) != (Qt::ControlModifier | Qt::AltModifier);
    const QString text = e->text();
    if (!ctrlLike && !text.isEmpty() && (text.at(0).isPrint() || text.at(0).isSurrogate())) {
        m_cursor.insertText(text);
        done(true);
        return;
    }
    e->ignore();
}

void EditorView::inputMethodEvent(QInputMethodEvent *e)
{
    if (!m_text || readOnly()) {
        e->ignore();
        return;
    }
    if (!e->commitString().isEmpty() || e->replacementLength() > 0) {
        if (e->replacementLength() > 0) {
            const int start = m_cursor.position() + e->replacementStart();
            m_cursor.setPosition(qMax(0, start));
            m_cursor.setPosition(qMin(m_text->characterCount() - 1, start + e->replacementLength()),
                                 QTextCursor::KeepAnchor);
        }
        m_cursor.insertText(e->commitString());
    }
    // Pré-edição: aparece sublinhada no lugar do cursor, sem entrar no documento
    m_preedit = e->preeditString();
    m_preeditCursor = int(m_preedit.size());
    QList<QTextLayout::FormatRange> formats;
    const QTextBlock b = m_cursor.block();
    const int pos = m_cursor.positionInBlock();
    for (const QInputMethodEvent::Attribute &a : e->attributes()) {
        if (a.type == QInputMethodEvent::Cursor) {
            m_preeditCursor = a.start;
        } else if (a.type == QInputMethodEvent::TextFormat) {
            QTextCharFormat f = qvariant_cast<QTextFormat>(a.value).toCharFormat();
            if (f.isValid()) {
                QTextLayout::FormatRange r;
                r.start = pos + a.start;
                r.length = a.length;
                r.format = f;
                formats.append(r);
            }
        }
    }
    if (!m_preedit.isEmpty() && formats.isEmpty()) {
        QTextLayout::FormatRange r;
        r.start = pos;
        r.length = int(m_preedit.size());
        r.format.setFontUnderline(true);
        formats.append(r);
    }
    m_layout->setPreedit(b.blockNumber(), pos, m_preedit, formats);
    e->accept();
    cursorMoved();
}

QVariant EditorView::inputMethodQuery(Qt::InputMethodQuery query) const
{
    auto *self = const_cast<EditorView *>(this);
    switch (query) {
    case Qt::ImEnabled:
        return m_text != nullptr && !readOnly();
    case Qt::ImHints:
        return int(Qt::ImhMultiLine | Qt::ImhNoPredictiveText);
    case Qt::ImCursorRectangle:
        return self->cursorRect();
    case Qt::ImFont:
        return m_layout ? m_layout->font() : QFont();
    case Qt::ImCursorPosition:
        return m_text ? m_cursor.positionInBlock() : 0;
    case Qt::ImAnchorPosition:
        return m_text ? qBound(0, m_cursor.anchor() - m_cursor.block().position(), m_cursor.block().length() - 1) : 0;
    case Qt::ImSurroundingText:
        return m_text ? m_cursor.block().text() : QString();
    case Qt::ImCurrentSelection:
        return selectedText();
    case Qt::ImAbsolutePosition:
        return m_text ? m_cursor.position() : 0;
    default:
        return QQuickPaintedItem::inputMethodQuery(query);
    }
}

// ---------- Mouse ----------

void EditorView::selectByMode(int pos, bool extend)
{
    if (!extend || m_selectMode == 0) {
        m_cursor.setPosition(pos, extend ? QTextCursor::KeepAnchor : QTextCursor::MoveAnchor);
        cursorMoved();
        return;
    }
    // Arrastar depois de clique duplo/triplo: estende por palavras/linhas
    QTextCursor c(m_text);
    c.setPosition(pos);
    if (m_selectMode == 1) c.select(QTextCursor::WordUnderCursor);
    else c.select(QTextCursor::BlockUnderCursor);
    int s = c.selectionStart(), en = c.selectionEnd();
    if (c.selectionStart() == c.selectionEnd()) s = en = pos;
    if (s < m_originStart) applySelection(m_originEnd, s);
    else applySelection(m_originStart, qMax(en, m_originEnd));
}

void EditorView::mousePressEvent(QMouseEvent *e)
{
    if (!m_text) return;
    forceActiveFocus(Qt::MouseFocusReason);
    const QPointF p = e->position();
    const int pos = positionAt(p);

    if (e->button() == Qt::MiddleButton) {
        QClipboard *cb = QGuiApplication::clipboard();
        if (cb->supportsSelection() && !readOnly()) {
            m_cursor.setPosition(pos);
            m_cursor.insertText(normalizedClipboardText(QClipboard::Selection));
            cursorMoved();
        }
        e->accept();
        return;
    }
    if (e->button() == Qt::RightButton) {
        if (pos < m_cursor.selectionStart() || pos > m_cursor.selectionEnd() || !m_cursor.hasSelection()) {
            m_cursor.setPosition(pos);
            cursorMoved(false);
        }
        emit contextMenuRequested(p.x(), p.y());
        e->accept();
        return;
    }

    // Clique simples, duplo (palavra) ou triplo (linha)
    const int dist = QGuiApplication::styleHints()->mouseDoubleClickDistance();
    if (m_lastClick.isValid() && m_lastClick.elapsed() < QGuiApplication::styleHints()->mouseDoubleClickInterval()
        && (p - m_lastClickPos).manhattanLength() <= dist)
        m_clickCount = m_clickCount % 3 + 1;
    else
        m_clickCount = 1;
    m_lastClick.restart();
    m_lastClickPos = p;

    if (m_clickCount == 1) {
        m_selectMode = 0;
        m_cursor.setPosition(pos, e->modifiers() & Qt::ShiftModifier ? QTextCursor::KeepAnchor
                                                                     : QTextCursor::MoveAnchor);
    } else {
        m_selectMode = m_clickCount == 2 ? 1 : 2;
        m_cursor.setPosition(pos);
        if (m_selectMode == 1) {
            m_cursor.select(QTextCursor::WordUnderCursor);
        } else {
            m_cursor.movePosition(QTextCursor::StartOfBlock);
            m_cursor.movePosition(QTextCursor::NextBlock, QTextCursor::KeepAnchor);
            if (m_cursor.position() == m_cursor.anchor())
                m_cursor.movePosition(QTextCursor::EndOfBlock, QTextCursor::KeepAnchor);
        }
        m_originStart = m_cursor.selectionStart();
        m_originEnd = m_cursor.selectionEnd();
        updatePrimarySelection();
    }
    m_selecting = true;
    cursorMoved();
    e->accept();
}

void EditorView::mouseDoubleClickEvent(QMouseEvent *e)
{
    // Tratado em mousePressEvent (contagem de cliques própria, inclui o triplo)
    mousePressEvent(e);
}

void EditorView::mouseMoveEvent(QMouseEvent *e)
{
    if (!m_selecting || !m_text) return;
    m_lastMouse = e->position();
    if (m_lastMouse.y() < 0 || m_lastMouse.y() > height() || m_lastMouse.x() < textLeft() || m_lastMouse.x() > width()) {
        if (!m_autoScroll.isActive()) m_autoScroll.start();
    } else {
        m_autoScroll.stop();
    }
    selectByMode(positionAt(m_lastMouse), true);
    e->accept();
}

void EditorView::mouseReleaseEvent(QMouseEvent *e)
{
    m_selecting = false;
    m_autoScroll.stop();
    if (m_cursor.hasSelection())
        updatePrimarySelection();
    e->accept();
}

void EditorView::wheelEvent(QWheelEvent *e)
{
    if (!m_layout) { e->ignore(); return; }
    if (e->modifiers() & Qt::ControlModifier) {
        const int steps = e->angleDelta().y() > 0 ? 1 : (e->angleDelta().y() < 0 ? -1 : 0);
        if (steps) emit zoomRequested(steps);
        e->accept();
        return;
    }
    const qreal lh = m_layout->lineHeight();
    QPointF delta = !e->pixelDelta().isNull() ? QPointF(e->pixelDelta())
                                              : QPointF(e->angleDelta()) / 120.0 * 3 * lh;
    if (e->modifiers() & Qt::ShiftModifier)
        delta = QPointF(delta.y(), delta.x());
    if (delta.y() != 0) scrollBy(-delta.y());
    if (delta.x() != 0) scrollHorizontallyBy(-delta.x());
    e->accept();
}

void EditorView::hoverMoveEvent(QHoverEvent *e)
{
    setCursor(e->position().x() < gutterWidth() ? Qt::ArrowCursor : Qt::IBeamCursor);
}

void EditorView::focusInEvent(QFocusEvent *e)
{
    QQuickPaintedItem::focusInEvent(e);
    resetBlink();
    update();
}

void EditorView::focusOutEvent(QFocusEvent *e)
{
    QQuickPaintedItem::focusOutEvent(e);
    m_blinkTimer.stop();
    update();
}
