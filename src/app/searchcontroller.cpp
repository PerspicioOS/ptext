// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "searchcontroller.h"

#include "document.h"

#include <QCoreApplication>
#include <QPointer>
#include <QTextCursor>
#include <QTextDocument>
#include <QThreadPool>

#include <algorithm>

SearchController::SearchController(Document *doc)
    : QObject(doc)
    , m_doc(doc)
{
    m_timer.setSingleShot(true);
    connect(&m_timer, &QTimer::timeout, this, &SearchController::run);
}

SearchController::~SearchController()
{
    if (m_cancel)
        m_cancel->store(true);
}

void SearchController::setBusy(bool b)
{
    if (b == m_busy)
        return;
    m_busy = b;
    emit busyChanged();
}

void SearchController::setActive(bool on)
{
    if (on == m_active)
        return;
    m_active = on;
    emit activeChanged();
    if (on && !m_fresh && !m_options.text.isEmpty())
        schedule(0);
}

void SearchController::setQuery(const QString &text, bool caseSensitive, bool wholeWords, bool regex)
{
    Search::Options o{text, caseSensitive, wholeWords, regex};
    if (o == m_options && (m_fresh || m_busy))
        return;
    m_options = o;
    m_re = Search::build(o, &m_error);
    m_fresh = false;
    emit queryChanged();
    if (text.isEmpty() || !Search::isUsable(m_re)) {
        if (m_cancel) m_cancel->store(true);
        m_matches.clear();
        m_hits.clear();
        m_total = 0;
        m_current = 0;
        m_partial = false;
        m_fresh = true;
        setBusy(false);
        emit resultsChanged();
        if (m_pending.valid) {
            m_pending.valid = false;
            emit notFound();
        }
        return;
    }
    schedule(text.size() < 3 ? 150 : 60);
}

void SearchController::documentReplaced()
{
    disconnect(m_docConnection);
    if (QTextDocument *t = m_doc->textDocument())
        m_docConnection = connect(t, &QTextDocument::contentsChange, this, &SearchController::onContentsChange);
    m_matches.clear();
    m_hits.clear();
    m_total = 0;
    m_current = 0;
    m_fresh = m_options.text.isEmpty();
    emit resultsChanged();
    if (!m_options.text.isEmpty())
        schedule(0);
}

void SearchController::schedule(int ms)
{
    m_timer.start(ms);
}

void SearchController::onContentsChange(int position, int removed, int added)
{
    if (m_options.text.isEmpty())
        return;
    // Desloca as ocorrências já conhecidas (o desenho continua certo até o recálculo)
    const int delta = added - removed;
    QVector<Search::Match> kept;
    kept.reserve(m_matches.size());
    for (const Search::Match &m : std::as_const(m_matches)) {
        if (m.start + m.length <= position)
            kept.append(m);
        else if (m.start >= position + removed)
            kept.append(Search::Match{m.start + delta, m.length});
    }
    m_matches = kept;
    m_fresh = false;
    if (m_active)
        schedule(m_doc->largeFile() ? 800 : 250);
}

void SearchController::run()
{
    if (m_options.text.isEmpty() || !Search::isUsable(m_re))
        return;
    if (m_cancel)
        m_cancel->store(true);
    auto cancel = std::make_shared<std::atomic_bool>(false);
    m_cancel = cancel;
    const int gen = ++m_generation;
    const QRegularExpression re = m_re;
    setBusy(true);
    QPointer<SearchController> self(this);

    if (m_doc->state() == QLatin1String("viewer")) {
        std::shared_ptr<LineFileIndex> index = m_doc->lineIndex();
        if (!index) { setBusy(false); return; }
        QThreadPool::globalInstance()->start([self, cancel, gen, re, index] {
            auto r = std::make_shared<LineFileIndex::SearchResult>(index->search(re, cancel.get()));
            if (cancel->load()) return;
            QMetaObject::invokeMethod(qApp, [self, gen, r] {
                if (!self || gen != self->m_generation) return;
                self->m_hits = r->hits;
                self->m_matches.clear();
                self->m_total = r->total;
                self->m_partial = r->status != Search::Status::Done || r->total > r->hits.size();
                self->m_fresh = true;
                self->m_current = 0;
                self->setBusy(false);
                emit self->resultsChanged();
                self->execPendingFind();
            }, Qt::QueuedConnection);
        });
        return;
    }

    QTextDocument *t = m_doc->textDocument();
    if (!t) { setBusy(false); return; }
    // Cópia do texto: as quebras de linha viram \n (mesmo comprimento, mesmas posições)
    QString snapshot = t->toRawText();
    snapshot.replace(QChar::ParagraphSeparator, QLatin1Char('\n'));
    QThreadPool::globalInstance()->start([self, cancel, gen, re, snapshot] {
        auto r = std::make_shared<Search::Result>(Search::findAll(snapshot, re, cancel.get()));
        if (cancel->load()) return;
        QMetaObject::invokeMethod(qApp, [self, gen, r] {
            if (!self || gen != self->m_generation) return;
            self->m_matches = r->matches;
            self->m_hits.clear();
            self->m_total = r->total;
            self->m_partial = r->status != Search::Status::Done || r->total > r->matches.size();
            if (r->status == Search::Status::TimedOut)
                self->m_error = QCoreApplication::translate("Search",
                    "A pesquisa demorou demais e foi interrompida. Simplifique a expressão.");
            else
                self->m_error.clear();
            self->m_fresh = true;
            self->setBusy(false);
            emit self->resultsChanged();
            self->execPendingFind();
            if (self->m_hasPendingReplaceAll) {
                self->m_hasPendingReplaceAll = false;
                self->replaceAll(self->m_pendingReplaceAll);
            }
        }, Qt::QueuedConnection);
    });
}

void SearchController::execPendingFind()
{
    if (!m_pending.valid)
        return;
    const PendingFind p = m_pending;
    m_pending.valid = false;
    if (p.line)
        requestFindLine(p.start, p.end, p.backward);
    else
        requestFind(p.start, p.end, p.backward);
}

void SearchController::requestFind(int selectionStart, int selectionEnd, bool backward)
{
    if (m_options.text.isEmpty() || !Search::isUsable(m_re)) {
        emit notFound();
        return;
    }
    if (!m_fresh) {
        m_pending = PendingFind{true, selectionStart, selectionEnd, backward, false};
        if (!m_busy && !m_timer.isActive())
            schedule(0);
        return;
    }
    if (m_matches.isEmpty()) {
        emit notFound();
        return;
    }
    int index;
    bool wrapped = false;
    if (!backward) {
        auto it = std::lower_bound(m_matches.cbegin(), m_matches.cend(), selectionEnd,
                                   [](const Search::Match &m, int pos) { return m.start < pos; });
        index = int(it - m_matches.cbegin());
        if (index >= m_matches.size()) { index = 0; wrapped = true; }
    } else {
        auto it = std::lower_bound(m_matches.cbegin(), m_matches.cend(), selectionStart,
                                   [](const Search::Match &m, int pos) { return m.start < pos; });
        index = int(it - m_matches.cbegin()) - 1;
        if (index < 0) { index = int(m_matches.size()) - 1; wrapped = true; }
    }
    const Search::Match m = m_matches.at(index);
    m_current = index + 1;
    emit resultsChanged();
    emit found(m.start, m.length, wrapped);
}

void SearchController::requestFindLine(int line, int column, bool backward)
{
    if (m_options.text.isEmpty() || !Search::isUsable(m_re)) {
        emit notFound();
        return;
    }
    if (!m_fresh) {
        m_pending = PendingFind{true, line, column, backward, true};
        if (!m_busy && !m_timer.isActive())
            schedule(0);
        return;
    }
    if (m_hits.isEmpty()) {
        emit notFound();
        return;
    }
    auto less = [](const LineFileIndex::Hit &h, const QPair<int, int> &p) {
        return h.line < p.first || (h.line == p.first && h.column < p.second);
    };
    int index;
    bool wrapped = false;
    if (!backward) {
        auto it = std::lower_bound(m_hits.cbegin(), m_hits.cend(), qMakePair(line, column + 1), less);
        index = int(it - m_hits.cbegin());
        if (index >= m_hits.size()) { index = 0; wrapped = true; }
    } else {
        auto it = std::lower_bound(m_hits.cbegin(), m_hits.cend(), qMakePair(line, column), less);
        index = int(it - m_hits.cbegin()) - 1;
        if (index < 0) { index = int(m_hits.size()) - 1; wrapped = true; }
    }
    const LineFileIndex::Hit h = m_hits.at(index);
    m_current = index + 1;
    emit resultsChanged();
    emit foundLine(h.line, h.column, h.length, wrapped);
}

void SearchController::selectionChanged(int start, int end)
{
    if (m_matches.isEmpty())
        return;
    auto it = std::lower_bound(m_matches.cbegin(), m_matches.cend(), start,
                               [](const Search::Match &m, int pos) { return m.start < pos; });
    int cur = 0;
    if (it != m_matches.cend() && it->start == start && it->start + it->length == end)
        cur = int(it - m_matches.cbegin()) + 1;
    if (cur != m_current) {
        m_current = cur;
        emit resultsChanged();
    }
}

QVector<Search::Match> SearchController::matchesBetween(int from, int to) const
{
    QVector<Search::Match> out;
    if (!m_active || m_matches.isEmpty())
        return out;
    auto it = std::lower_bound(m_matches.cbegin(), m_matches.cend(), from,
                               [](const Search::Match &m, int pos) { return m.start + m.length <= pos; });
    for (; it != m_matches.cend() && it->start < to; ++it) {
        out.append(*it);
        if (out.size() > 4000) break;
    }
    return out;
}

QVector<LineFileIndex::Hit> SearchController::hitsBetween(int firstLine, int lastLine) const
{
    QVector<LineFileIndex::Hit> out;
    if (!m_active || m_hits.isEmpty())
        return out;
    auto it = std::lower_bound(m_hits.cbegin(), m_hits.cend(), firstLine,
                               [](const LineFileIndex::Hit &h, int line) { return h.line < line; });
    for (; it != m_hits.cend() && it->line <= lastLine; ++it) {
        out.append(*it);
        if (out.size() > 4000) break;
    }
    return out;
}

void SearchController::replaceAll(const QString &replacement)
{
    QTextDocument *t = m_doc->textDocument();
    if (!t || m_doc->readOnly() || m_options.text.isEmpty() || !Search::isUsable(m_re)) {
        emit replacedAll(0);
        return;
    }
    if (!m_fresh) {
        m_pendingReplaceAll = replacement;
        m_hasPendingReplaceAll = true;
        if (!m_busy && !m_timer.isActive())
            schedule(0);
        return;
    }
    if (m_matches.isEmpty()) {
        emit replacedAll(0);
        return;
    }
    // Do fim para o começo, num único passo de "Desfazer". Com expressões regulares, cada
    // ocorrência é casada de novo para expandir \1, \2…
    QString snapshot = t->toRawText();
    snapshot.replace(QChar::ParagraphSeparator, QLatin1Char('\n'));
    QTextCursor c(t);
    c.beginEditBlock();
    int count = 0;
    for (int i = int(m_matches.size()) - 1; i >= 0; --i) {
        const Search::Match m = m_matches.at(i);
        QString text = replacement;
        if (m_options.regex) {
            const QRegularExpressionMatch rm = m_re.match(snapshot, m.start, QRegularExpression::NormalMatch,
                                                          QRegularExpression::AnchorAtOffsetMatchOption);
            if (!rm.hasMatch() || rm.capturedLength(0) != m.length)
                continue;
            text = Search::expandReplacement(replacement, rm, true);
        }
        c.setPosition(m.start);
        c.setPosition(m.start + m.length, QTextCursor::KeepAnchor);
        c.insertText(text);
        ++count;
    }
    c.endEditBlock();
    emit replacedAll(count);
}
