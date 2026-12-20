// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "textoperations.h"

#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>

namespace TextOps {

namespace {

// Primeiro e último bloco tocados pela seleção. Uma seleção que termina no começo de uma
// linha não inclui essa linha (como em todo editor).
void lineRange(QTextDocument *doc, Selection sel, QTextBlock *first, QTextBlock *last)
{
    *first = doc->findBlock(sel.start());
    *last = doc->findBlock(sel.end());
    if (sel.end() > sel.start() && last->position() == sel.end() && *last != *first)
        *last = last->previous();
}

int clampPos(QTextDocument *doc, int p)
{
    return qBound(0, p, doc->characterCount() - 1);
}

}   // namespace

QString leadingWhitespace(const QString &line)
{
    qsizetype i = 0;
    while (i < line.size() && (line[i] == u' ' || line[i] == u'\t'))
        ++i;
    return line.left(i);
}

int visualColumn(const QString &line, int position, int tabWidth)
{
    int col = 0;
    for (int i = 0; i < position && i < line.size(); ++i)
        col = line[i] == u'\t' ? (col / tabWidth + 1) * tabWidth : col + 1;
    return col;
}

QString indentUnit(Indentation ind, int column)
{
    if (!ind.useSpaces)
        return QStringLiteral("\t");
    const int n = ind.tabWidth - (column % ind.tabWidth);
    return QString(n, QLatin1Char(' '));
}

Selection duplicateLines(QTextDocument *doc, Selection sel)
{
    QTextBlock first, last;
    lineRange(doc, sel, &first, &last);
    const int start = first.position();
    const int end = last.position() + last.length() - 1;      // sem o separador final
    QTextCursor c(doc);
    c.setPosition(start);
    c.setPosition(end, QTextCursor::KeepAnchor);
    const QString text = c.selectedText();                    // separadores = U+2029
    c.beginEditBlock();
    c.setPosition(end);
    c.insertText(QStringLiteral("\n") + QString(text).replace(QChar::ParagraphSeparator, QLatin1Char('\n')));
    c.endEditBlock();
    const int shift = end - start + 1;
    return Selection{sel.anchor + shift, sel.position + shift};
}

Selection deleteLines(QTextDocument *doc, Selection sel)
{
    QTextBlock first, last;
    lineRange(doc, sel, &first, &last);
    const int column = sel.position - doc->findBlock(sel.position).position();
    QTextCursor c(doc);
    c.beginEditBlock();
    int start = first.position();
    int end = last.position() + last.length();                // inclui a quebra de linha
    if (!last.next().isValid()) {
        end = last.position() + last.length() - 1;            // última linha: não há quebra depois
        if (first.previous().isValid())
            start = first.position() - 1;                     // apaga a quebra de antes
    }
    c.setPosition(start);
    c.setPosition(end, QTextCursor::KeepAnchor);
    c.removeSelectedText();
    c.endEditBlock();
    QTextBlock b = doc->findBlock(clampPos(doc, start == first.position() ? start : start + 1));
    const int p = b.position() + qMin(column, b.length() - 1);
    return Selection{p, p};
}

Selection moveLines(QTextDocument *doc, Selection sel, bool up)
{
    QTextBlock first, last;
    lineRange(doc, sel, &first, &last);
    if (up && !first.previous().isValid())
        return sel;
    if (!up && !last.next().isValid())
        return sel;

    const int start = first.position();
    const int end = last.position() + last.length() - 1;
    QTextCursor c(doc);
    c.setPosition(start);
    c.setPosition(end, QTextCursor::KeepAnchor);
    const QString moving = c.selectedText().replace(QChar::ParagraphSeparator, QLatin1Char('\n'));

    c.beginEditBlock();
    int shift;
    if (up) {
        const QTextBlock prev = first.previous();
        const QString prevText = prev.text();
        c.setPosition(prev.position());
        c.setPosition(end, QTextCursor::KeepAnchor);
        c.insertText(moving + QLatin1Char('\n') + prevText);
        shift = -(int(prevText.size()) + 1);
    } else {
        const QTextBlock next = last.next();
        const QString nextText = next.text();
        c.setPosition(start);
        c.setPosition(next.position() + next.length() - 1, QTextCursor::KeepAnchor);
        c.insertText(nextText + QLatin1Char('\n') + moving);
        shift = int(nextText.size()) + 1;
    }
    c.endEditBlock();
    return Selection{sel.anchor + shift, sel.position + shift};
}

Selection indentLines(QTextDocument *doc, Selection sel, Indentation ind)
{
    QTextBlock first, last;
    lineRange(doc, sel, &first, &last);
    const QString unit = ind.useSpaces ? QString(ind.tabWidth, QLatin1Char(' ')) : QStringLiteral("\t");
    QTextCursor c(doc);
    c.beginEditBlock();
    int added = 0, addedBeforeAnchor = 0, addedBeforePos = 0;
    for (QTextBlock b = first; b.isValid(); b = b.next()) {
        if (b.length() > 1 || first == last) {               // linhas vazias ficam vazias
            const int at = b.position();
            c.setPosition(at);
            c.insertText(unit);
            if (at - added <= sel.anchor) addedBeforeAnchor += int(unit.size());
            if (at - added <= sel.position) addedBeforePos += int(unit.size());
            added += int(unit.size());
        }
        if (b == last) break;
    }
    c.endEditBlock();
    return Selection{sel.anchor + addedBeforeAnchor, sel.position + addedBeforePos};
}

Selection unindentLines(QTextDocument *doc, Selection sel, Indentation ind)
{
    QTextBlock first, last;
    lineRange(doc, sel, &first, &last);
    QTextCursor c(doc);
    c.beginEditBlock();
    Selection out = sel;
    for (QTextBlock b = first; b.isValid(); b = b.next()) {
        const QString t = b.text();
        int remove = 0;
        if (!t.isEmpty() && t[0] == u'\t') {
            remove = 1;
        } else {
            while (remove < ind.tabWidth && remove < t.size() && t[remove] == u' ')
                ++remove;
        }
        if (remove > 0) {
            const int at = b.position();
            c.setPosition(at);
            c.setPosition(at + remove, QTextCursor::KeepAnchor);
            c.removeSelectedText();
            auto adjust = [&](int &p) {
                if (p > at + remove) p -= remove;
                else if (p > at) p = at;
            };
            adjust(out.anchor);
            adjust(out.position);
        }
        if (b == last) break;
    }
    c.endEditBlock();
    return out;
}

Selection changeCase(QTextDocument *doc, Selection sel, bool upper)
{
    QTextCursor c(doc);
    if (sel.anchor == sel.position) {
        c.setPosition(sel.position);
        c.select(QTextCursor::WordUnderCursor);
        if (!c.hasSelection())
            return sel;
    } else {
        c.setPosition(sel.anchor);
        c.setPosition(sel.position, QTextCursor::KeepAnchor);
    }
    const QString text = c.selectedText();
    QString changed = upper ? text.toUpper() : text.toLower();
    if (changed == text)
        return sel;
    const int a = c.anchor(), p = c.position();
    const bool sameLength = changed.size() == text.size();      // ex.: "ß" -> "SS" muda o tamanho
    c.beginEditBlock();
    c.insertText(changed.replace(QChar::ParagraphSeparator, QLatin1Char('\n')));
    c.endEditBlock();
    if (sel.anchor == sel.position)
        return sel;
    if (sameLength)
        return Selection{a, p};
    const int s = qMin(a, p);
    return Selection{s, s + int(changed.size())};
}

Selection trimTrailingWhitespace(QTextDocument *doc, Selection sel, bool onlySelection, int *changedLines)
{
    QTextBlock first = doc->begin(), last = doc->lastBlock();
    if (onlySelection)
        lineRange(doc, sel, &first, &last);
    QTextCursor c(doc);
    int changed = 0;
    Selection out = sel;
    c.beginEditBlock();
    for (QTextBlock b = first; b.isValid(); b = b.next()) {
        const QString t = b.text();
        int end = int(t.size());
        while (end > 0 && (t[end - 1] == u' ' || t[end - 1] == u'\t'))
            --end;
        if (end < t.size()) {
            const int at = b.position() + end;
            const int n = int(t.size()) - end;
            c.setPosition(at);
            c.setPosition(at + n, QTextCursor::KeepAnchor);
            c.removeSelectedText();
            auto adjust = [&](int &p) {
                if (p >= at + n) p -= n;
                else if (p > at) p = at;
            };
            adjust(out.anchor);
            adjust(out.position);
            ++changed;
        }
        if (b == last) break;
    }
    c.endEditBlock();
    if (changedLines) *changedLines = changed;
    return out;
}

Selection tabsToSpaces(QTextDocument *doc, Selection sel, int tabWidth, bool onlySelection, int *changedCount)
{
    QTextBlock first = doc->begin(), last = doc->lastBlock();
    if (onlySelection)
        lineRange(doc, sel, &first, &last);
    QTextCursor c(doc);
    int changed = 0;
    Selection out = sel;
    c.beginEditBlock();
    for (QTextBlock b = first; b.isValid(); b = b.next()) {
        const QString t = b.text();
        if (t.contains(QLatin1Char('\t'))) {
            QString expanded;
            int col = 0;
            for (QChar ch : t) {
                if (ch == u'\t') {
                    const int n = tabWidth - (col % tabWidth);
                    expanded += QString(n, QLatin1Char(' '));
                    col += n;
                } else {
                    expanded += ch;
                    ++col;
                }
            }
            const int at = b.position();
            const int oldLen = int(t.size());
            c.setPosition(at);
            c.setPosition(at + oldLen, QTextCursor::KeepAnchor);
            c.insertText(expanded);
            const int delta = int(expanded.size()) - oldLen;
            auto adjust = [&](int &p) {
                if (p >= at + oldLen) p += delta;
                else if (p > at) {
                    const int col = visualColumn(t, p - at, tabWidth);
                    p = at + col;
                }
            };
            adjust(out.anchor);
            adjust(out.position);
            ++changed;
        }
        if (b == last) break;
    }
    c.endEditBlock();
    if (changedCount) *changedCount = changed;
    return out;
}

}   // namespace TextOps
