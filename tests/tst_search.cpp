// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "core/searchengine.h"

#include <QElapsedTimer>
#include <QtTest>
#include <thread>

using namespace Search;

class TestSearch : public QObject
{
    Q_OBJECT

    static qint64 count(const QString &text, const Options &o)
    {
        return findAll(text, build(o), nullptr).total;
    }

private slots:
    void plainAndCase()
    {
        const QString t = QStringLiteral("Ação ação AÇÃO acao");
        QCOMPARE(count(t, {QStringLiteral("ação"), false, false, false}), 3);
        QCOMPARE(count(t, {QStringLiteral("ação"), true, false, false}), 1);
        QCOMPARE(count(t, {QStringLiteral("a.c"), false, false, false}), 0);   // ponto é literal
    }
    void wholeWordsWithAccents()
    {
        const QString t = QStringLiteral("pão pãozinho repão pão.");
        QCOMPARE(count(t, {QStringLiteral("pão"), false, true, false}), 2);
    }
    void regex()
    {
        const QString t = QStringLiteral("x=1\ny=22\nz=333");
        QCOMPARE(count(t, {QStringLiteral("\\d+"), false, false, true}), 3);
        QCOMPARE(count(t, {QStringLiteral("^\\w"), false, false, true}), 3);     // ^ em cada linha
        QCOMPARE(count(t, {QStringLiteral("1\\ny"), false, false, true}), 1);    // casa entre linhas
        const Result r = findAll(t, build({QStringLiteral("\\d+"), false, false, true}), nullptr);
        QCOMPARE(r.matches.at(1).start, 6);
        QCOMPARE(r.matches.at(1).length, 2);
    }
    void emptyPatternIsNotUsable()
    {
        QVERIFY(!isUsable(build({QString(), false, false, false})));
    }
    void zeroLengthIgnored()
    {
        QCOMPARE(count(QStringLiteral("abc"), {QStringLiteral("x*"), false, false, true}), 0);
        QCOMPARE(count(QStringLiteral("a\nb"), {QStringLiteral("^"), false, false, true}), 0);
    }
    void invalidRegex()
    {
        QString err;
        const QRegularExpression re = build({QStringLiteral("(abc"), false, false, true}, &err);
        QVERIFY(!isUsable(re));
        QVERIFY(err.contains(QStringLiteral("inválida")));
        QCOMPARE(findAll(QStringLiteral("abc"), re, nullptr).total, 0);
    }
    void catastrophicRegexDoesNotHang()
    {
        // (a+)+b em "aaaa…c" é exponencial; o PCRE2 desiste e a pesquisa volta logo
        const QString t = QString(30, QLatin1Char('a')) + QLatin1Char('c');
        const QRegularExpression re = build({QStringLiteral("(a+)+b"), false, false, true});
        QElapsedTimer timer;
        timer.start();
        const Result r = findAll(t.repeated(200), re, nullptr, 1000, 2000);
        QVERIFY(timer.elapsed() < 6000);
        QCOMPARE(r.total, 0);
    }
    void cancelStopsQuickly()
    {
        const QString big = QStringLiteral("palavra ").repeated(500000);
        std::atomic_bool cancel{false};
        Result r;
        std::thread worker([&] { r = findAll(big, build({QStringLiteral("palavra"), false, false, false}), &cancel); });
        QThread::msleep(2);
        cancel = true;
        worker.join();
        QVERIFY(r.status == Status::Canceled || r.total == 500000);
    }
    void timeout()
    {
        const QString big = QStringLiteral("x").repeated(3000000);
        const Result r = findAll(big, build({QStringLiteral("x"), false, false, false}), nullptr, 10, 0);
        QVERIFY(r.status == Status::TimedOut);
    }
    void capKeepsTotal()
    {
        const Result r = findAll(QStringLiteral("ab").repeated(100), build({QStringLiteral("a"), false, false, false}),
                                 nullptr, 10);
        QCOMPARE(r.matches.size(), 10);
        QCOMPARE(r.total, 100);
    }
    void replacement()
    {
        const QRegularExpression re = build({QStringLiteral("(\\w+)@(\\w+)"), false, false, true});
        const QRegularExpressionMatch m = re.match(QStringLiteral("ana@casa"));
        QCOMPARE(expandReplacement(QStringLiteral("\\2:\\1\\n\\t\\\\"), m, true), QStringLiteral("casa:ana\n\t\\"));
        QCOMPARE(expandReplacement(QStringLiteral("\\1"), m, false), QStringLiteral("\\1"));   // sem regex: literal
    }
    void exactMatch()
    {
        const QRegularExpression re = build({QStringLiteral("a+"), false, false, true});
        QVERIFY(matchExactly(re, QStringLiteral("aaa")).hasMatch());
        QVERIFY(!matchExactly(re, QStringLiteral("aab")).hasMatch());
    }
};

QTEST_GUILESS_MAIN(TestSearch)
#include "tst_search.moc"
