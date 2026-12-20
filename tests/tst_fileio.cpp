// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "core/fileio.h"

#include <QtTest>
#include <QTemporaryDir>

#include <sys/stat.h>
#include <unistd.h>

using namespace FileIO;

class TestFileIO : public QObject
{
    Q_OBJECT

    QTemporaryDir m_dir;

    QString path(const QString &name) const { return m_dir.filePath(name); }
    static void write(const QString &p, const QByteArray &b)
    {
        QFile f(p);
        QVERIFY(f.open(QIODevice::WriteOnly));
        f.write(b);
    }
    static QByteArray read(const QString &p)
    {
        QFile f(p);
        if (!f.open(QIODevice::ReadOnly)) return QByteArray();
        return f.readAll();
    }

private slots:
    void initTestCase() { QVERIFY(m_dir.isValid()); }

    // Abrir e salvar sem alterar devolve exatamente os mesmos bytes
    void openSaveIsByteExact_data()
    {
        QTest::addColumn<QByteArray>("bytes");
        QTest::newRow("utf8-lf") << QByteArray("linha 1\nação\nfim\n");
        QTest::newRow("utf8-crlf") << QByteArray("linha 1\r\nação\r\n");
        QTest::newRow("utf8-cr") << QByteArray("a\rb\r");
        QTest::newRow("utf8-bom") << QByteArray("\xEF\xBB\xBF" "com BOM\n");
        QTest::newRow("no-final-newline") << QByteArray("sem quebra no fim");
        QTest::newRow("empty") << QByteArray();
        QTest::newRow("latin1") << QByteArray("a\xE7\xE3o\n");
        QTest::newRow("cp1252") << QByteArray("\x93" "aspas\x94 \x80\r\n");
        QTest::newRow("utf16le-bom") << QByteArray("\xFF\xFE" "a\0\n\0", 6);
        QTest::newRow("utf16be-bom") << QByteArray("\xFE\xFF\0a\0\n", 6);
        QTest::newRow("tabs-trailing") << QByteArray("\tindentado   \n  \n");
        QTest::newRow("nbsp-and-ls") << QByteArray("a\xC2\xA0" "b\xE2\x80\xA8" "c\n");
    }
    void openSaveIsByteExact()
    {
        QFETCH(QByteArray, bytes);
        const QString p = path(QStringLiteral("roundtrip-%1.txt").arg(QString::fromLatin1(QTest::currentDataTag())));
        write(p, bytes);
        const LoadResult r = load(p, QString(), 1 << 20);
        QCOMPARE(r.error, Error::None);
        QVERIFY(r.lossless);
        QVERIFY(!r.lines.mixed);
        // Simula o que o documento faz ao salvar: texto LF -> final de linha original -> codificação
        QByteArray out;
        QVERIFY(Encoding::encode(Encoding::fromLF(r.text, r.lines.dominant), r.detection.encoding,
                                 r.detection.bom, &out));
        QCOMPARE(out, bytes);
        const SaveResult s = save(p, out);
        QCOMPARE(s.error, Error::None);
        QCOMPARE(read(p), bytes);
    }

    void atomicSaveLeavesNoTempFiles()
    {
        const QString p = path(QStringLiteral("atomic.txt"));
        write(p, "velho");
        QVERIFY(save(p, "novo conteúdo").error == Error::None);
        QCOMPARE(read(p), QByteArray("novo conteúdo"));
        const QStringList leftovers = QDir(m_dir.path()).entryList({QStringLiteral("atomic.txt?*")}, QDir::Files | QDir::Hidden);
        QVERIFY2(leftovers.isEmpty(), qPrintable(leftovers.join(u',')));
    }

    void permissionsArePreserved()
    {
        const QString p = path(QStringLiteral("perm.sh"));
        write(p, "#!/bin/sh\n");
        ::chmod(QFile::encodeName(p).constData(), 0750);
        QVERIFY(save(p, "#!/bin/sh\necho oi\n").error == Error::None);
        struct ::stat st;
        QCOMPARE(::stat(QFile::encodeName(p).constData(), &st), 0);
        QCOMPARE(int(st.st_mode & 0777), 0750);
    }

    void newFileUsesUmask()
    {
        const mode_t old = ::umask(022);
        const QString p = path(QStringLiteral("novo.txt"));
        QVERIFY(save(p, "x").error == Error::None);
        ::umask(old);
        struct ::stat st;
        ::stat(QFile::encodeName(p).constData(), &st);
        // Arquivo novo: legível por todos como os criados por outros editores (0644), nunca 0600 escondido
        QCOMPARE(int(st.st_mode & 0777), 0644);
    }

    void symlinkIsKept()
    {
        const QString target = path(QStringLiteral("alvo.txt"));
        const QString link = path(QStringLiteral("atalho.txt"));
        write(target, "antes");
        QVERIFY(QFile::link(target, link));
        QVERIFY(save(link, "depois").error == Error::None);
        QVERIFY(QFileInfo(link).isSymLink());              // continua sendo link
        QCOMPARE(read(target), QByteArray("depois"));      // o destino foi alterado
    }

    void danglingSymlinkCreatesTarget()
    {
        const QString target = path(QStringLiteral("ainda-nao-existe.txt"));
        const QString link = path(QStringLiteral("link-quebrado.txt"));
        QVERIFY(QFile::link(target, link));
        QVERIFY(save(link, "criado").error == Error::None);
        QVERIFY(QFileInfo(link).isSymLink());
        QCOMPARE(read(target), QByteArray("criado"));
    }

    void readOnlyFileIsRefused()
    {
        if (::geteuid() == 0)
            QSKIP("root ignora permissões");
        const QString p = path(QStringLiteral("somente-leitura.txt"));
        write(p, "original");
        QFile::setPermissions(p, QFileDevice::ReadOwner);
        const SaveResult s = save(p, "novo");
        QCOMPARE(s.error, Error::ReadOnly);
        QVERIFY(!s.errorText.isEmpty());
        QCOMPARE(read(p), QByteArray("original"));
        const LoadResult r = load(p, QString(), 1024);
        QVERIFY(!r.writable);
        QFile::setPermissions(p, QFileDevice::ReadOwner | QFileDevice::WriteOwner);
    }

    void unwritableFolderKeepsOriginal()
    {
        if (::geteuid() == 0)
            QSKIP("root ignora permissões");
        const QString dir = path(QStringLiteral("pasta-trancada"));
        QDir().mkpath(dir);
        const QString p = dir + QStringLiteral("/novo.txt");
        QFile::setPermissions(dir, QFileDevice::ReadOwner | QFileDevice::ExeOwner);
        const SaveResult s = save(p, "x");
        QVERIFY(s.error != Error::None);
        QVERIFY(!QFile::exists(p));
        QFile::setPermissions(dir, QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner);
    }

    void specialPaths()
    {
        const QString p = path(QStringLiteral("Pasta com espaço & 'aspas' $(id) ção 日本.txt"));
        QVERIFY(save(p, "ok").error == Error::None);
        const LoadResult r = load(p, QString(), 1024);
        QCOMPARE(r.error, Error::None);
        QCOMPARE(r.text, QStringLiteral("ok"));
    }

    void loadErrors()
    {
        QCOMPARE(load(path(QStringLiteral("nao-existe")), QString(), 10).error, Error::NotFound);
        QCOMPARE(load(m_dir.path(), QString(), 10).error, Error::IsDirectory);
        const QString fifo = path(QStringLiteral("canal"));
        QCOMPARE(::mkfifo(QFile::encodeName(fifo).constData(), 0600), 0);
        QCOMPARE(load(fifo, QString(), 10).error, Error::NotRegular);
        QVERIFY(!load(fifo, QString(), 10).errorText.isEmpty());
    }

    void tooLargeIsNotRead()
    {
        const QString p = path(QStringLiteral("grande.txt"));
        write(p, QByteArray(5000, 'x'));
        const LoadResult r = load(p, QString(), 4096);
        QVERIFY(r.tooLarge);
        QVERIFY(r.text.isEmpty());
        QCOMPARE(r.size, qint64(5000));
    }

    void diskStateDetectsChanges()
    {
        const QString p = path(QStringLiteral("estado.txt"));
        write(p, "um");
        const DiskState a = stat(p, true);
        QVERIFY(a.exists);
        QVERIFY(a.sameAs(stat(p, true)));
        QTest::qWait(20);
        write(p, "dois");
        QVERIFY(!a.sameAs(stat(p, true)));
        QFile::remove(p);
        QVERIFY(!stat(p).exists);
        QVERIFY(!a.sameAs(stat(p)));
    }

    void mixedLineEndingsAreReported()
    {
        const QString p = path(QStringLiteral("misto.txt"));
        write(p, "a\r\nb\nc\r\n");
        const LoadResult r = load(p, QString(), 1024);
        QVERIFY(r.lines.mixed);
        QVERIFY(r.lines.dominant == Encoding::LineEnding::CRLF);
        QCOMPARE(r.text, QStringLiteral("a\nb\nc\n"));
    }
};

QTEST_GUILESS_MAIN(TestFileIO)
#include "tst_fileio.moc"
