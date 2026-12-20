// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "core/blockdata.h"
#include "core/highlighter.h"
#include "core/plainlayout.h"

#include <QElapsedTimer>
#include <QSignalSpy>
#include <QTextBlock>
#include <QTextCursor>
#include <QTextDocument>
#include <QtTest>

#include <KSyntaxHighlighting/Definition>
#include <KSyntaxHighlighting/Repository>
#include <KSyntaxHighlighting/Theme>

class TestHighlighter : public QObject
{
    Q_OBJECT

    KSyntaxHighlighting::Repository m_repo;

    Highlighter *make(QTextDocument *doc, const QString &lang)
    {
        // Como no aplicativo: o documento tem o PlainLayout (sem layout, o QTextDocument nem
        // avisa das mudanças com contentsChange)
        doc->setDocumentLayout(new PlainLayout(doc));
        auto *h = new Highlighter(doc, &m_repo, doc);
        h->setTheme(m_repo.defaultTheme(KSyntaxHighlighting::Repository::LightTheme));
        h->setDefinition(m_repo.definitionForName(lang));
        return h;
    }
    static void finish(Highlighter *h)
    {
        for (int i = 0; i < 100000 && !h->isIdle(); ++i)
            h->process(50);
    }

private slots:
    void colorsCode()
    {
        QTextDocument doc(QStringLiteral("int main() {\n    return 0; // fim\n}\n"));
        Highlighter *h = make(&doc, QStringLiteral("C++"));
        finish(h);
        QList<QTextLayout::FormatRange> f;
        h->formatsFor(doc.findBlockByNumber(1), f);
        QVERIFY(!f.isEmpty());
    }
    void incrementalInSlices()
    {
        // Documento grande: cada fatia respeita o tempo pedido (a interface não trava)
        QString text;
        for (int i = 0; i < 40000; ++i)
            text += QStringLiteral("x = %1  # comentário\n").arg(i);
        QTextDocument doc(text);
        Highlighter *h = make(&doc, QStringLiteral("Python"));
        QElapsedTimer t;
        t.start();
        h->process(5);
        QVERIFY2(t.elapsed() < 60, qPrintable(QString::number(t.elapsed())));
        QVERIFY(!h->isIdle());
        finish(h);
        QVERIFY(h->isIdle());
    }
    void editRehighlightsOnlyWhatChanged()
    {
        QString text;
        for (int i = 0; i < 2000; ++i)
            text += QStringLiteral("int v%1 = %1;\n").arg(i);
        QTextDocument doc(text);
        Highlighter *h = make(&doc, QStringLiteral("C++"));
        finish(h);
        QSignalSpy spy(h, &Highlighter::blocksHighlighted);
        QTextCursor c(doc.findBlockByNumber(1000));
        c.insertText(QStringLiteral("long "));
        finish(h);
        QVERIFY(!spy.isEmpty());
        const int first = spy.first().at(0).toInt(), last = spy.last().at(1).toInt();
        QVERIFY2(first == 1000 && last <= 1001, qPrintable(QStringLiteral("%1-%2").arg(first).arg(last)));
    }
    void commentPropagatesAndStops()
    {
        QTextDocument doc(QStringLiteral("a;\nb;\nc;\nd;\n"));
        Highlighter *h = make(&doc, QStringLiteral("C++"));
        finish(h);
        QSignalSpy spy(h, &Highlighter::blocksHighlighted);
        QTextCursor c(doc.findBlockByNumber(0));
        c.insertText(QStringLiteral("/*"));                 // abre comentário: tudo abaixo muda
        finish(h);
        QVERIFY(spy.last().at(1).toInt() >= doc.blockCount() - 2);   // a última linha é vazia
        spy.clear();
        QTextCursor c2(doc.findBlockByNumber(1));
        c2.movePosition(QTextCursor::EndOfBlock);
        c2.insertText(QStringLiteral("*/"));                // fecha: só até convergir
        finish(h);
        QVERIFY(!spy.isEmpty());
    }
    void interruptedWorkIsNotLost()
    {
        // Regressão: trabalho interrompido antes de convergir (comentário aberto) não pode ser
        // esquecido quando o usuário edita mais acima
        QString text;
        for (int i = 0; i < 3000; ++i) text += QStringLiteral("int v%1;\n").arg(i);
        QTextDocument doc(text);
        Highlighter *h = make(&doc, QStringLiteral("C++"));
        finish(h);
        QTextCursor(doc.findBlockByNumber(100)).insertText(QStringLiteral("/*"));
        h->ensureHighlighted(150);                       // só a tela; o resto fica pendente
        QTextCursor(doc.findBlockByNumber(10)).insertText(QStringLiteral("x"));
        finish(h);
        QList<QTextLayout::FormatRange> commentFmt, deep;
        h->formatsFor(doc.findBlockByNumber(101), commentFmt);
        h->formatsFor(doc.findBlockByNumber(2900), deep);
        QVERIFY(!deep.isEmpty());
        QCOMPARE(deep.first().format.foreground(), commentFmt.first().format.foreground());
    }
    void themeChangeKeepsColors()
    {
        // Regressão: trocar o tema (claro/escuro) apagava as cores já calculadas
        QTextDocument doc(QStringLiteral("int x = 1;\n"));
        Highlighter *h = make(&doc, QStringLiteral("C++"));
        finish(h);
        h->setNormalTextColor(Qt::white);
        h->setTheme(m_repo.defaultTheme(KSyntaxHighlighting::Repository::DarkTheme));
        QList<QTextLayout::FormatRange> f;
        h->formatsFor(doc.firstBlock(), f);
        QVERIFY(!f.isEmpty());
    }
    void disabledAndPlain()
    {
        QTextDocument doc(QStringLiteral("int x;\n"));
        Highlighter *h = make(&doc, QStringLiteral("C++"));
        h->setEnabled(false);
        QVERIFY(!h->isActive());
        QList<QTextLayout::FormatRange> f;
        h->formatsFor(doc.firstBlock(), f);
        QVERIFY(f.isEmpty());
        h->setEnabled(true);
        h->setDefinition(KSyntaxHighlighting::Definition());
        QVERIFY(!h->isActive());
    }
    void ensureHighlightedSync()
    {
        QString text;
        for (int i = 0; i < 5000; ++i) text += QStringLiteral("int a%1;\n").arg(i);
        QTextDocument doc(text);
        Highlighter *h = make(&doc, QStringLiteral("C++"));
        QVERIFY(!h->ensureHighlighted(4999, 100));         // longe demais: deixa para depois
        QVERIFY(h->ensureHighlighted(50));
        QVERIFY(BlockData::get(doc.findBlockByNumber(50)) != nullptr);
        QVERIFY(BlockData::get(doc.findBlockByNumber(60)) == nullptr);   // não passou do pedido
        QVERIFY(!h->isIdle());
    }
};

QTEST_MAIN(TestHighlighter)
#include "tst_highlighter.moc"
