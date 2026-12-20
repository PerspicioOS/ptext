// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "core/recoverystore.h"

#include <QJsonDocument>
#include <QTemporaryDir>
#include <QtTest>

#include <sys/stat.h>

class TestRecovery : public QObject
{
    Q_OBJECT

    QTemporaryDir m_dir;
    static int mode(const QString &p)
    {
        struct ::stat st;
        ::stat(QFile::encodeName(p).constData(), &st);
        return int(st.st_mode & 0777);
    }

private slots:
    void sessionIsPrivate()
    {
        RecoveryStore s(m_dir.filePath(QStringLiteral("r1")));
        QVERIFY(s.beginSession());
        QCOMPARE(mode(s.root()), 0700);
        QCOMPARE(mode(s.sessionDir()), 0700);
        QVERIFY(s.write(QStringLiteral("doc-1"), QJsonObject{{QStringLiteral("title"), QStringLiteral("x")}},
                        QStringLiteral("conteúdo secreto")));
        QCOMPARE(mode(s.sessionDir() + QStringLiteral("/doc-1.txt")), 0600);
        QCOMPARE(mode(s.sessionDir() + QStringLiteral("/doc-1.json")), 0600);
        s.remove(QStringLiteral("doc-1"));
        QVERIFY(!QFile::exists(s.sessionDir() + QStringLiteral("/doc-1.txt")));
        const QString dir = s.sessionDir();
        s.endSession();
        QVERIFY(!QFileInfo::exists(dir));               // fechamento normal: nada sobra
    }
    void crashedSessionIsFound()
    {
        const QString root = m_dir.filePath(QStringLiteral("r2"));
        // Sessão "morta": trava com um processo que não existe mais
        const QString dead = root + QStringLiteral("/morta");
        QDir().mkpath(dead);
        QJsonObject lock = RecoveryStore::processIdentity(QCoreApplication::applicationPid());
        lock.insert(QStringLiteral("start"), QStringLiteral("1"));       // outro início = outro processo
        QFile l(dead + QStringLiteral("/session.lock"));
        l.open(QIODevice::WriteOnly);
        l.write(QJsonDocument(lock).toJson());
        l.close();
        QFile c(dead + QStringLiteral("/doc-7.txt"));
        c.open(QIODevice::WriteOnly);
        c.write("texto recuperado ç");
        c.close();
        QFile m(dead + QStringLiteral("/doc-7.json"));
        m.open(QIODevice::WriteOnly);
        m.write(QJsonDocument(QJsonObject{{QStringLiteral("title"), QStringLiteral("Sem título")},
                                          {QStringLiteral("path"), QString()}}).toJson());
        m.close();

        RecoveryStore s(root);
        QVERIFY(s.beginSession());
        const QList<RecoveryStore::Entry> list = s.orphans();
        QCOMPARE(list.size(), 1);
        QCOMPARE(RecoveryStore::readContent(list.first()), QStringLiteral("texto recuperado ç"));
        RecoveryStore::discardSession(list.first().sessionDir);
        QVERIFY(s.orphans().isEmpty());
        s.endSession();
    }
    void liveSessionIsIgnored()
    {
        const QString root = m_dir.filePath(QStringLiteral("r3"));
        RecoveryStore other(root);
        QVERIFY(other.beginSession());                  // "outro Textus" aberto (este processo)
        QVERIFY(other.write(QStringLiteral("doc-1"), QJsonObject{{QStringLiteral("title"), QStringLiteral("a")}}, QStringLiteral("a")));
        RecoveryStore me(root);
        QVERIFY(me.beginSession());
        QVERIFY(me.orphans().isEmpty());                // não oferece o que é de uma sessão viva
        QCOMPARE(me.clearAll(), 0);                     // nem apaga
        QVERIFY(QFile::exists(other.sessionDir() + QStringLiteral("/doc-1.txt")));
        other.endSession();
        me.endSession();
    }
    void identityDetectsLiveProcess()
    {
        QVERIFY(RecoveryStore::isAlive(RecoveryStore::processIdentity(QCoreApplication::applicationPid())));
        QJsonObject fake = RecoveryStore::processIdentity(QCoreApplication::applicationPid());
        fake.insert(QStringLiteral("boot"), QStringLiteral("outro-boot"));   // computador reiniciado
        QVERIFY(!RecoveryStore::isAlive(fake));
    }
};

QTEST_GUILESS_MAIN(TestRecovery)
#include "tst_recovery.moc"
