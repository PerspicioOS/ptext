// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "core/textoperations.h"

#include <QtTest>
#include <QTextDocument>

using namespace TextOps;

class TestTextOps : public QObject
{
    Q_OBJECT

    static QString text(QTextDocument &d)
    {
        QString t = d.toRawText();
        t.replace(QChar::ParagraphSeparator, QLatin1Char('\n'));
        return t;
    }
    // Cada operação é um único passo de "Desfazer"
    static void checkUndo(QTextDocument &d, const QString &original)
    {
        d.undo();
        QCOMPARE(text(d), original);
    }

private slots:
    void duplicate()
    {
        QTextDocument d(QStringLiteral("a\nbb\nc"));
        const Selection s = duplicateLines(&d, {3, 3});               // cursor em "bb"
        QCOMPARE(text(d), QStringLiteral("a\nbb\nbb\nc"));
        QCOMPARE(s.position, 6);                                      // na cópia
        checkUndo(d, QStringLiteral("a\nbb\nc"));
        // Várias linhas selecionadas
        duplicateLines(&d, {0, 4});
        QCOMPARE(text(d), QStringLiteral("a\nbb\na\nbb\nc"));
    }
    void deleteLine()
    {
        QTextDocument d(QStringLiteral("um\ndois\ntrês"));
        deleteLines(&d, {4, 4});
        QCOMPARE(text(d), QStringLiteral("um\ntrês"));
        checkUndo(d, QStringLiteral("um\ndois\ntrês"));
        deleteLines(&d, {9, 9});                                      // última linha
        QCOMPARE(text(d), QStringLiteral("um\ndois"));
        QTextDocument single(QStringLiteral("só uma"));
        deleteLines(&single, {2, 2});
        QCOMPARE(text(single), QString());
    }
    void move()
    {
        QTextDocument d(QStringLiteral("1\n2\n3"));
        Selection s = moveLines(&d, {2, 2}, true);                    // "2" sobe
        QCOMPARE(text(d), QStringLiteral("2\n1\n3"));
        QCOMPARE(s.position, 0);
        s = moveLines(&d, {0, 0}, true);                              // já está no topo
        QCOMPARE(text(d), QStringLiteral("2\n1\n3"));
        s = moveLines(&d, {0, 0}, false);
        QCOMPARE(text(d), QStringLiteral("1\n2\n3"));
        checkUndo(d, QStringLiteral("2\n1\n3"));
    }
    void indentAndUnindent()
    {
        QTextDocument d(QStringLiteral("a\n\nb"));
        Selection s = indentLines(&d, {0, 4}, {4, true});
        QCOMPARE(text(d), QStringLiteral("    a\n\n    b"));          // linha vazia fica vazia
        s = unindentLines(&d, s, {4, true});
        QCOMPARE(text(d), QStringLiteral("a\n\nb"));
        indentLines(&d, {0, 0}, {4, false});
        QCOMPARE(text(d), QStringLiteral("\ta\n\nb"));
        unindentLines(&d, {0, 0}, {4, false});
        QCOMPARE(text(d), QStringLiteral("a\n\nb"));
        QTextDocument partial(QStringLiteral("  x"));
        unindentLines(&partial, {0, 0}, {4, true});                   // menos que uma parada
        QCOMPARE(text(partial), QStringLiteral("x"));
    }
    void caseConversion()
    {
        QTextDocument d(QStringLiteral("olá mundo"));
        changeCase(&d, {0, 3}, true);
        QCOMPARE(text(d), QStringLiteral("OLÁ mundo"));
        changeCase(&d, {6, 6}, true);                                 // sem seleção: a palavra
        QCOMPARE(text(d), QStringLiteral("OLÁ MUNDO"));
        changeCase(&d, {0, 9}, false);
        QCOMPARE(text(d), QStringLiteral("olá mundo"));
        QTextDocument eszett(QStringLiteral("straße"));
        const Selection s = changeCase(&eszett, {0, 6}, true);        // ß -> SS muda o tamanho
        QCOMPARE(text(eszett), QStringLiteral("STRASSE"));
        QCOMPARE(s.end(), 7);
    }
    void trimTrailing()
    {
        QTextDocument d(QStringLiteral("a  \nb\t\n  \nc"));
        int n = 0;
        trimTrailingWhitespace(&d, {0, 0}, false, &n);
        QCOMPARE(text(d), QStringLiteral("a\nb\n\nc"));
        QCOMPARE(n, 3);
        checkUndo(d, QStringLiteral("a  \nb\t\n  \nc"));
    }
    void tabs()
    {
        QTextDocument d(QStringLiteral("\tx\nab\ty"));
        int n = 0;
        tabsToSpaces(&d, {0, 0}, 4, false, &n);
        QCOMPARE(text(d), QStringLiteral("    x\nab  y"));               // respeita as colunas
        QCOMPARE(n, 2);
    }
    void helpers()
    {
        QCOMPARE(leadingWhitespace(QStringLiteral("  \tcode  ")), QStringLiteral("  \t"));
        QCOMPARE(visualColumn(QStringLiteral("a\tb"), 2, 4), 4);
        QCOMPARE(indentUnit({4, true}, 1), QStringLiteral("   "));
        QCOMPARE(indentUnit({4, false}, 1), QStringLiteral("\t"));
    }
};

QTEST_MAIN(TestTextOps)
#include "tst_textops.moc"
