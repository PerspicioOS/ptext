// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "core/encoding.h"
#include "core/linefileindex.h"
#include "core/searchengine.h"

#include <QTemporaryDir>
#include <QtTest>

class TestLineFileIndex : public QObject
{
    Q_OBJECT

    QTemporaryDir m_dir;
    QString write(const QString &name, const QByteArray &data)
    {
        const QString p = m_dir.filePath(name);
        QFile f(p);
        f.open(QIODevice::WriteOnly);
        f.write(data);
        return p;
    }

private slots:
    void lineEndings_data()
    {
        QTest::addColumn<QByteArray>("data");
        QTest::addColumn<int>("lines");
        QTest::addColumn<QString>("eol");
        QTest::newRow("lf") << QByteArray("a\nbb\nccc\n") << 4 << "LF";
        QTest::newRow("crlf") << QByteArray("a\r\nbb\r\nccc") << 3 << "CRLF";
        QTest::newRow("cr") << QByteArray("a\rbb\rccc\r") << 4 << "CR";
        QTest::newRow("empty") << QByteArray() << 1 << "LF";
    }
    void lineEndings()
    {
        QFETCH(QByteArray, data);
        QFETCH(int, lines);
        QFETCH(QString, eol);
        LineFileIndex idx;
        QVERIFY(idx.build(write(QStringLiteral("f-%1").arg(QString::fromLatin1(QTest::currentDataTag())), data), QStringLiteral("UTF-8"), false));
        QCOMPARE(idx.lineCount(), lines);
        QCOMPARE(idx.eolName(), eol);
        if (lines >= 3) {
            QCOMPARE(idx.line(0), QStringLiteral("a"));
            QCOMPARE(idx.line(1), QStringLiteral("bb"));
            QCOMPARE(idx.line(2), QStringLiteral("ccc"));
        }
    }
    void crlfAcrossChunkBoundary()
    {
        // O índice lê em blocos de 4 MB: um CRLF partido entre dois blocos conta uma vez só
        QByteArray data(4 * 1024 * 1024 - 1, 'x');
        data += "\r\nfim\r\n";
        LineFileIndex idx;
        QVERIFY(idx.build(write(QStringLiteral("grande.txt"), data), QStringLiteral("UTF-8"), false));
        QCOMPARE(idx.lineCount(), 3);
        QCOMPARE(idx.line(1), QStringLiteral("fim"));
        QCOMPARE(idx.longestLineBytes(), 4 * 1024 * 1024 - 1);
    }
    void encodings()
    {
        QByteArray u16;
        QVERIFY(Encoding::encode(QStringLiteral("ação\nlinha 2\n"), QStringLiteral("UTF-16LE"), true, &u16));
        LineFileIndex idx;
        QVERIFY(idx.build(write(QStringLiteral("u16.txt"), u16), QStringLiteral("UTF-16LE"), true));
        QCOMPARE(idx.lineCount(), 3);
        QCOMPARE(idx.line(0), QStringLiteral("ação"));
        QCOMPARE(idx.line(1), QStringLiteral("linha 2"));

        LineFileIndex cp;
        QVERIFY(cp.build(write(QStringLiteral("cp.txt"), QByteArray("\x93oi\x94\n")), QStringLiteral("windows-1252"), false));
        QCOMPARE(cp.line(0), QStringLiteral("“oi”"));

        LineFileIndex bom;
        QVERIFY(bom.build(write(QStringLiteral("bom.txt"), QByteArray("\xEF\xBB\xBFprimeira\n")), QStringLiteral("UTF-8"), true));
        QCOMPARE(bom.line(0), QStringLiteral("primeira"));
    }
    void longLinesAreTruncated()
    {
        LineFileIndex idx;
        QVERIFY(idx.build(write(QStringLiteral("longa.txt"), QByteArray(100000, 'z') + "\nb"), QStringLiteral("UTF-8"), false));
        bool truncated = false;
        const QString s = idx.line(0, 1000, &truncated);
        QVERIFY(truncated);
        QCOMPARE(s.size(), 1000);
        QCOMPARE(idx.line(1), QStringLiteral("b"));
    }
    void searchAndCopy()
    {
        LineFileIndex idx;
        QVERIFY(idx.build(write(QStringLiteral("busca.txt"), "erro aqui\nok\noutro erro e erro\n"), QStringLiteral("UTF-8"), false));
        const auto r = idx.search(Search::build({QStringLiteral("erro"), false, false, false}), nullptr);
        QCOMPARE(r.total, 3);
        QCOMPARE(r.hits.at(1).line, 2);
        QCOMPARE(r.hits.at(1).column, 6);
        QCOMPARE(idx.lines(0, 1), QStringLiteral("erro aqui\nok"));
    }
    void fileShrinkingIsSafe()
    {
        // Outro programa encurta o arquivo depois do índice: ler não pode derrubar o Textus
        const QString p = write(QStringLiteral("encolhe.txt"), QByteArray("1\n2\n3\n4\n5\n"));
        LineFileIndex idx;
        QVERIFY(idx.build(p, QStringLiteral("UTF-8"), false));
        QFile f(p);
        f.open(QIODevice::WriteOnly | QIODevice::Truncate);
        f.close();
        QCOMPARE(idx.line(4), QString());
    }
};

QTEST_GUILESS_MAIN(TestLineFileIndex)
#include "tst_linefileindex.moc"
