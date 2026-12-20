// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "app/settings.h"

#include <QTemporaryDir>
#include <QtTest>

class TestSettings : public QObject
{
    Q_OBJECT
    QTemporaryDir m_dir;

private slots:
    void defaults()
    {
        Settings s(m_dir.filePath(QStringLiteral("a.conf")));
        QCOMPARE(s.theme(), QStringLiteral("system"));
        QVERIFY(s.opacity() >= Settings::kMinOpacity);
        QVERIFY(s.blur());
        QVERIFY(s.lineNumbers());
        QCOMPARE(s.tabWidth(), 4);
        QCOMPARE(s.defaultEncoding(), QStringLiteral("UTF-8"));
        QCOMPARE(s.defaultLineEnding(), QStringLiteral("LF"));
        QVERIFY(s.recovery());
        QCOMPARE(s.recoveryInterval(), 30);
        QVERIFY(!s.restoreSession());
        QCOMPARE(s.recentLimit(), 10);
    }
    void bounds()
    {
        Settings s(m_dir.filePath(QStringLiteral("b.conf")));
        s.setOpacity(10);
        QCOMPARE(s.opacity(), Settings::kMinOpacity);
        s.setTabWidth(99);
        QCOMPARE(s.tabWidth(), 16);
        s.setFontSize(200);
        QCOMPARE(s.fontSize(), Settings::kMaxFontSize);
        s.setTheme(QStringLiteral("roxo"));
        QCOMPARE(s.theme(), QStringLiteral("system"));
        s.setDefaultEncoding(QStringLiteral("nao-existe"));
        QCOMPARE(s.defaultEncoding(), QStringLiteral("UTF-8"));
        s.setDefaultEncoding(QStringLiteral("cp1252"));
        QCOMPARE(s.defaultEncoding(), QStringLiteral("windows-1252"));
        s.setRecoveryInterval(1);
        QCOMPARE(s.recoveryInterval(), 5);
        s.setLineSpacing(500);
        QCOMPARE(s.lineSpacing(), 200);
    }
    void persistence()
    {
        const QString f = m_dir.filePath(QStringLiteral("c.conf"));
        {
            Settings s(f);
            QSignalSpy spy(&s, &Settings::changed);
            s.setWordWrap(false);
            s.setInsertSpaces(false);
            s.setDefaultLineEnding(QStringLiteral("CRLF"));
            QCOMPARE(spy.count(), 3);
            s.setWordWrap(false);                       // igual: não avisa de novo
            QCOMPARE(spy.count(), 3);
        }
        Settings again(f);
        QVERIFY(!again.wordWrap());
        QVERIFY(!again.insertSpaces());
        QCOMPARE(again.defaultLineEnding(), QStringLiteral("CRLF"));
    }
};

QTEST_GUILESS_MAIN(TestSettings)
#include "tst_settings.moc"
