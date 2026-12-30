// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "app/singleinstance.h"

#include <QLocalSocket>
#include <QSignalSpy>
#include <QTemporaryDir>
#include <QtTest>

#include <thread>

class TestSingleInstance : public QObject
{
    Q_OBJECT
    QTemporaryDir m_dir;

private slots:
    void initTestCase()
    {
        QVERIFY(m_dir.isValid());
        qputenv("XDG_RUNTIME_DIR", m_dir.path().toUtf8());
        qRegisterMetaType<QLocalSocket *>();
    }

    void line()
    {
        const QStringList files{QStringLiteral("/a/nota com espaço.txt")};
        QVERIFY(!SingleInstance::sendToRunning(files, false, 51));    // nenhum aberto
        SingleInstance instance;
        QVERIFY(instance.listen());
        QSignalSpy requested(&instance, &SingleInstance::filesRequested);
        bool sent = false;
        std::thread other([&] { sent = SingleInstance::sendToRunning(files, false, 51); });
        QTRY_COMPARE(requested.size(), 1);
        other.join();
        QVERIFY(sent);
        QCOMPARE(requested.at(0).at(0).toStringList(), files);
        QCOMPARE(requested.at(0).at(1).toBool(), false);
        QCOMPARE(requested.at(0).at(2).toInt(), 51);
    }

    void olderOrStrangeClient_data()
    {
        QTest::addColumn<QByteArray>("message");
        // Um PText anterior não envia "line"
        QTest::newRow("sem linha") << QByteArray(R"({"files":["/a/b.txt"],"wait":false})");
        QTest::newRow("texto") << QByteArray(R"({"files":["/a/b.txt"],"wait":false,"line":"51"})");
        QTest::newRow("fração") << QByteArray(R"({"files":["/a/b.txt"],"wait":false,"line":1.5})");
    }
    void olderOrStrangeClient()
    {
        QFETCH(QByteArray, message);
        SingleInstance instance;
        QVERIFY(instance.listen());
        QSignalSpy requested(&instance, &SingleInstance::filesRequested);
        QLocalSocket client;
        client.connectToServer(SingleInstance::socketPath());
        QVERIFY(client.waitForConnected(2000));
        client.write(message + '\n');
        QTRY_COMPARE(requested.size(), 1);
        QCOMPARE(requested.at(0).at(0).toStringList(), QStringList{QStringLiteral("/a/b.txt")});
        QCOMPARE(requested.at(0).at(2).toInt(), 0);
    }
};

QTEST_GUILESS_MAIN(TestSingleInstance)
#include "tst_singleinstance.moc"
