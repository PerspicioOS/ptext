// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "core/plainlayout.h"

#include <QElapsedTimer>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QtTest>

class TestLayout : public QObject
{
    Q_OBJECT

    static QFont mono()
    {
        QFont f(QStringLiteral("DejaVu Sans Mono"));
        f.setStyleHint(QFont::Monospace);
        f.setPointSize(10);
        return f;
    }

private slots:
    void noWrapIsOneLinePerBlock()
    {
        QTextDocument doc(QString(500, QLatin1Char('x')) + QStringLiteral("\nb"));
        auto *l = new PlainLayout(&doc);
        doc.setDocumentLayout(l);
        l->setFont(mono());
        QCOMPARE(l->layoutBlock(doc.firstBlock()), 1);
        QCOMPARE(l->lineCount(doc.lastBlock()), 1);
    }
    void wrapSplitsLongLines()
    {
        QTextDocument doc;
        doc.setPlainText(QString(300, QLatin1Char('x')));
        auto *l = new PlainLayout(&doc);
        doc.setDocumentLayout(l);
        l->setFont(mono());
        // Largura de 100 caracteres reais (com a fonte já aplicada ao documento)
        QTextLayout probe(QString(100, QLatin1Char('x')), doc.defaultFont());
        probe.beginLayout(); QTextLine pl = probe.createLine(); pl.setLineWidth(1e6); probe.endLayout();
        l->setWrapWidth(pl.naturalTextWidth() + 1);
        const int estimate = l->lineCount(doc.firstBlock());
        const int exact = l->layoutBlock(doc.firstBlock());
        QCOMPARE(exact, 3);
        QVERIFY(qAbs(estimate - exact) <= 1);
        QCOMPARE(l->lineCount(doc.firstBlock()), 3);          // depois do layout: exato
    }
    void documentFontFollowsLayout()
    {
        // Regressão: o QTextLayout de bloco usa a fonte do documento, não a do layout
        // Mesma ordem do aplicativo: layout instalado, documento marcado como não alterado,
        // depois a vista aplica a fonte (isso não pode contar como alteração)
        QTextDocument doc;
        doc.setPlainText(QStringLiteral("abc"));
        auto *l = new PlainLayout(&doc);
        doc.setDocumentLayout(l);
        doc.setModified(false);
        l->setFont(mono());
        QCOMPARE(doc.defaultFont().family(), mono().family());
        QVERIFY(!doc.isModified());
        QVERIFY(!doc.isUndoAvailable());
    }
    void cursorMovesVerticallyWithLayout()
    {
        QTextDocument doc(QStringLiteral("primeira\nsegunda linha\nterceira"));
        auto *l = new PlainLayout(&doc);
        doc.setDocumentLayout(l);
        l->setFont(mono());
        QTextCursor c(&doc);
        c.setPosition(3);
        QVERIFY(c.movePosition(QTextCursor::Down));
        QCOMPARE(c.blockNumber(), 1);
        QCOMPARE(c.positionInBlock(), 3);
        QVERIFY(c.movePosition(QTextCursor::Down));
        QCOMPARE(c.blockNumber(), 2);
    }
    void editsInvalidateOnlyChangedBlocks()
    {
        QString text;
        for (int i = 0; i < 1000; ++i) text += QStringLiteral("linha %1\n").arg(i);
        QTextDocument doc(text);
        auto *l = new PlainLayout(&doc);
        doc.setDocumentLayout(l);
        l->setFont(mono());
        QSignalSpy spy(l, &PlainLayout::layoutInvalidated);
        QTextCursor c(doc.findBlockByNumber(500));
        c.insertText(QStringLiteral("x"));
        QCOMPARE(spy.count(), 1);
    }
    void lineSpacingChangesHeight()
    {
        QTextDocument doc;
        doc.setPlainText(QStringLiteral("a"));
        auto *l = new PlainLayout(&doc);
        doc.setDocumentLayout(l);
        l->setFont(mono());
        const qreal h1 = l->lineHeight();
        l->setLineSpacing(1.5);
        QVERIFY(l->lineHeight() >= h1 * 1.4);
        QVERIFY(!doc.isUndoAvailable());                   // não mexe no histórico de desfazer
    }
    void largeDocumentIsCheap()
    {
        // 200 000 linhas: carregar e medir só o que é visível tem que ser rápido
        QString text;
        text.reserve(200000 * 12);
        for (int i = 0; i < 200000; ++i) text += QStringLiteral("linha %1\n").arg(i);
        QTextDocument doc;
        auto *l = new PlainLayout(&doc);
        doc.setDocumentLayout(l);
        l->setFont(mono());
        QElapsedTimer t;
        t.start();
        doc.setPlainText(text);
        QTextBlock b = doc.findBlockByNumber(150000);
        for (int i = 0; i < 50; ++i, b = b.next()) l->layoutBlock(b);
        QVERIFY2(t.elapsed() < 5000, qPrintable(QString::number(t.elapsed())));
    }
};

QTEST_MAIN(TestLayout)
#include "tst_layout.moc"
