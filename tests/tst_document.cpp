// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "app/document.h"
#include "app/documentmanager.h"
#include "app/searchcontroller.h"
#include "app/settings.h"

#include <QSignalSpy>
#include <QTemporaryDir>
#include <QTextCursor>
#include <QTextDocument>
#include <QtTest>

#include <unistd.h>

class TestDocument : public QObject
{
    Q_OBJECT

    QTemporaryDir m_dir;
    Settings *m_settings = nullptr;
    DocumentManager *m_manager = nullptr;
    int m_uid = 1000;

    QString write(const QString &name, const QByteArray &data)
    {
        const QString p = m_dir.filePath(name);
        QFile f(p);
        f.open(QIODevice::WriteOnly | QIODevice::Truncate);
        f.write(data);
        return p;
    }
    static QByteArray read(const QString &p)
    {
        QFile f(p);
        f.open(QIODevice::ReadOnly);
        return f.readAll();
    }
    Document *openDoc(const QString &path, const QString &enc = QString())
    {
        auto *d = new Document(m_uid++, this);
        d->open(path, enc);
        [&] { QTRY_VERIFY_WITH_TIMEOUT(d->state() != QLatin1String("loading"), 60000); }();
        return d;
    }
    // Salva e devolve o status
    static QString saveAndWait(Document *d, bool force = false, const QString &as = QString())
    {
        QSignalSpy spy(d, &Document::saveFinished);
        if (!as.isEmpty()) d->saveAs(as);
        else if (force) d->forceSave();
        else d->save();
        if (spy.isEmpty() && !spy.wait(10000))
            return QStringLiteral("timeout");
        return spy.first().at(1).toString();
    }
    static QString text(Document *d)
    {
        return d->contentForRecovery();
    }

private slots:
    void initTestCase()
    {
        QVERIFY(m_dir.isValid());
        qputenv("XDG_STATE_HOME", m_dir.filePath(QStringLiteral("state")).toLocal8Bit());
        qputenv("XDG_CONFIG_HOME", m_dir.filePath(QStringLiteral("config")).toLocal8Bit());
        m_settings = new Settings(this);
        m_manager = new DocumentManager(this);
    }

    // Requisito principal: abrir e salvar sem alterar preserva o conteúdo original
    void openSaveUnchanged_data()
    {
        QTest::addColumn<QByteArray>("bytes");
        QTest::newRow("utf8") << QByteArray("Olá\nação\n");
        QTest::newRow("utf8-crlf") << QByteArray("linha\r\noutra\r\n");
        QTest::newRow("utf8-bom-cr") << QByteArray("\xEF\xBB\xBF" "a\rb");
        QTest::newRow("latin1") << QByteArray("caf\xE9\n");
        QTest::newRow("cp1252") << QByteArray("\x93" "x\x94\r\n");
        QTest::newRow("utf16le") << QByteArray("\xFF\xFEo\0i\0\r\0\n\0", 10);
        QTest::newRow("utf16be") << QByteArray("\xFE\xFF\0o\0i", 6);
        QTest::newRow("empty") << QByteArray();
        QTest::newRow("wide-chars") << QByteArray("日本語 한국어 😀\n");
        QTest::newRow("combining") << QByteArray("e\xCC\x81 a\xCC\x83\n");
    }
    void openSaveUnchanged()
    {
        QFETCH(QByteArray, bytes);
        const QString p = write(QStringLiteral("rt-%1.txt").arg(QString::fromLatin1(QTest::currentDataTag())), bytes);
        Document *d = openDoc(p);
        QCOMPARE(d->state(), QStringLiteral("ready"));
        QVERIFY(!d->lossy());
        QVERIFY(!d->modified());
        QCOMPARE(saveAndWait(d), QStringLiteral("ok"));
        QCOMPARE(read(p), bytes);
    }

    void requestedLine()    // "ptext --line": guardado até a janela buscá-lo, uma vez só
    {
        DocumentManager m(nullptr);
        QSignalSpy requested(&m, &DocumentManager::lineRequested);
        Document *first = m.newDocument(), *second = m.newDocument();
        m.requestLine(first, 51);
        QCOMPARE(requested.size(), 1);
        QCOMPARE(m.takeLine(second), 0);
        QCOMPARE(m.takeLine(nullptr), 0);
        QCOMPARE(m.takeLine(first), 51);
        QCOMPARE(m.takeLine(first), 0);
        m.requestLine(nullptr, 9);    // o arquivo não abriu
        QCOMPARE(m.takeLine(nullptr), 0);
        QCOMPARE(requested.size(), 1);
    }
    void editAndSave()
    {
        const QString p = write(QStringLiteral("edit.txt"), "um\r\ndois\r\n");
        Document *d = openDoc(p);
        QCOMPARE(d->lineEnding(), QStringLiteral("CRLF"));
        QTextCursor c(d->textDocument());
        c.movePosition(QTextCursor::End);
        c.insertText(QStringLiteral("três\n"));
        QVERIFY(d->modified());
        QCOMPARE(saveAndWait(d), QStringLiteral("ok"));
        QVERIFY(!d->modified());
        QCOMPARE(read(p), QByteArray("um\r\ndois\r\ntrês\r\n"));       // final de linha original mantido
    }

    void conflictIsNeverSilent()
    {
        const QString p = write(QStringLiteral("conflito.txt"), "original\n");
        Document *d = openDoc(p);
        QTextCursor(d->textDocument()).insertText(QStringLiteral("meu "));
        QTest::qWait(20);
        write(QStringLiteral("conflito.txt"), "do outro programa\n");
        QCOMPARE(saveAndWait(d), QStringLiteral("conflict"));
        QCOMPARE(read(p), QByteArray("do outro programa\n"));           // nada foi sobrescrito
        QCOMPARE(saveAndWait(d, true), QStringLiteral("ok"));          // só com confirmação
        QCOMPARE(read(p), QByteArray("meu original\n"));
    }

    void touchIsNotAConflict()
    {
        const QString p = write(QStringLiteral("touch.txt"), "igual\n");
        Document *d = openDoc(p);
        QTest::qWait(20);
        write(QStringLiteral("touch.txt"), "igual\n");                  // mesma coisa, data nova
        d->checkDisk();
        QCOMPARE(d->externalChange(), QString());
        QCOMPARE(saveAndWait(d), QStringLiteral("ok"));
    }

    void externalChangesAreDetected()
    {
        const QString p = write(QStringLiteral("externo.txt"), "a\n");
        Document *d = openDoc(p);
        QTest::qWait(20);
        write(QStringLiteral("externo.txt"), "b\n");
        d->checkDisk();
        QCOMPARE(d->externalChange(), QStringLiteral("modified"));
        d->reload();
        QTRY_COMPARE(d->state(), QStringLiteral("ready"));
        QCOMPARE(text(d), QStringLiteral("b\n"));
        QCOMPARE(d->externalChange(), QString());
        QFile::remove(p);
        d->checkDisk();
        QCOMPARE(d->externalChange(), QStringLiteral("deleted"));
        QVERIFY(d->modified());                                          // fechar vai perguntar
        QCOMPARE(saveAndWait(d), QStringLiteral("ok"));                  // salva de novo no lugar
        QCOMPARE(read(p), QByteArray("b\n"));
    }

    void keepLocalVersion()
    {
        const QString p = write(QStringLiteral("manter.txt"), "a\n");
        Document *d = openDoc(p);
        QTest::qWait(20);
        write(QStringLiteral("manter.txt"), "b\n");
        d->checkDisk();
        d->keepLocalVersion();
        QCOMPARE(d->externalChange(), QString());
        QVERIFY(d->modified());
        QCOMPARE(saveAndWait(d), QStringLiteral("ok"));
        QCOMPARE(read(p), QByteArray("a\n"));
    }

    void readOnlyFile()
    {
        if (::geteuid() == 0)
            QSKIP("root ignora permissões");
        const QString p = write(QStringLiteral("ro.txt"), "não mexa\n");
        QFile::setPermissions(p, QFileDevice::ReadOwner);
        Document *d = openDoc(p);
        QVERIFY(!d->fileWritable());
        QVERIFY(!d->readOnlyReason().isEmpty());
        QTextCursor(d->textDocument()).insertText(QStringLiteral("x"));
        QCOMPARE(saveAndWait(d), QStringLiteral("readonly"));
        QCOMPARE(read(p), QByteArray("não mexa\n"));
        const QString copy = m_dir.filePath(QStringLiteral("ro-copia.txt"));
        QCOMPARE(saveAndWait(d, false, copy), QStringLiteral("ok"));
        QCOMPARE(read(copy), QByteArray("xnão mexa\n"));
    }

    void lossyFileCannotOverwrite()
    {
        // Bytes Latin-1 abertos à força como UTF-8: salvar por cima perderia "ç" e "ã"
        const QByteArray bytes("a\xE7\xE3o\n");
        const QString p = write(QStringLiteral("lossy.txt"), bytes);
        Document *d = openDoc(p, QStringLiteral("UTF-8"));
        QVERIFY(d->lossy());
        QVERIFY(!d->readOnlyReason().isEmpty());
        QCOMPARE(saveAndWait(d), QStringLiteral("lossy"));
        QCOMPARE(read(p), bytes);
        // Reabrir com a codificação certa resolve
        d->reloadWithEncoding(QStringLiteral("ISO-8859-1"));
        QTRY_COMPARE(d->state(), QStringLiteral("ready"));
        QVERIFY(!d->lossy());
        QCOMPARE(text(d), QStringLiteral("ação\n"));
    }

    void paragraphSeparatorIsProtected()
    {
        const QString p = write(QStringLiteral("u2029.txt"), QByteArray("a\xE2\x80\xA9" "b"));
        Document *d = openDoc(p);
        QVERIFY(d->lossy());
        QCOMPARE(saveAndWait(d), QStringLiteral("lossy"));
    }

    void mixedLineEndingsWarnAndUnify()
    {
        const QString p = write(QStringLiteral("misto.txt"), "a\r\nb\nc\r\n");
        Document *d = openDoc(p);
        QVERIFY(d->mixedLineEndings());
        QCOMPARE(d->lineEnding(), QStringLiteral("CRLF"));
        QTextCursor(d->textDocument()).insertText(QStringLiteral("x"));
        QCOMPARE(saveAndWait(d), QStringLiteral("ok"));
        QCOMPARE(read(p), QByteArray("xa\r\nb\r\nc\r\n"));
    }

    void changeEncodingAndLineEnding()
    {
        Document *d = m_manager->newDocument();
        QTextCursor(d->textDocument()).insertText(QStringLiteral("日本\nok"));
        QVERIFY(!d->setSaveEncoding(QStringLiteral("ISO-8859-1"), false).isEmpty());   // não cabe
        QCOMPARE(d->encoding(), QStringLiteral("UTF-8"));
        QVERIFY(d->setSaveEncoding(QStringLiteral("UTF-16LE"), true).isEmpty());
        d->setLineEndingName(QStringLiteral("CRLF"));
        const QString p = m_dir.filePath(QStringLiteral("convertido.txt"));
        QCOMPARE(saveAndWait(d, false, p), QStringLiteral("ok"));
        QByteArray expected;
        QVERIFY(Encoding::encode(QStringLiteral("日本\r\nok"), QStringLiteral("UTF-16LE"), true, &expected));
        QCOMPARE(read(p), expected);
        QCOMPARE(d->fileName(), QStringLiteral("convertido.txt"));
        m_manager->closeDocument(d);
    }

    void encodingErrorOnSave()
    {
        const QString p = write(QStringLiteral("latin.txt"), "caf\xE9\n");
        Document *d = openDoc(p);
        QCOMPARE(d->encoding(), QStringLiteral("ISO-8859-1"));
        QTextCursor(d->textDocument()).insertText(QStringLiteral("€ "));
        QCOMPARE(saveAndWait(d), QStringLiteral("encoding"));
        QCOMPARE(read(p), QByteArray("caf\xE9\n"));
    }

    void languageDetection()
    {
        Document *py = openDoc(write(QStringLiteral("script.py"), "print('oi')\n"));
        QCOMPARE(py->language(), QStringLiteral("Python"));
        Document *sh = openDoc(write(QStringLiteral("rodar"), "#!/bin/bash\necho oi\n"));
        QCOMPARE(sh->language(), QStringLiteral("Bash"));
        Document *txt = openDoc(write(QStringLiteral("nota.txt"), "texto\n"));
        QCOMPARE(txt->languageLabel(), QStringLiteral("Texto simples"));
        txt->setLanguageName(QStringLiteral("Markdown"));
        QCOMPARE(txt->language(), QStringLiteral("Markdown"));
        QVERIFY(!txt->languageAutomatic());
        txt->setLanguageName(QString());
        QVERIFY(txt->languageAutomatic());
    }

    void binaryFile()
    {
        QByteArray bin(4096, '\0');
        bin.replace(0, 4, "\x7F" "ELF");
        const QString p = write(QStringLiteral("programa"), bin);
        Document *d = openDoc(p);
        QCOMPARE(d->state(), QStringLiteral("binary"));
        QVERIFY(d->readOnly());
        d->openBinaryAnyway();
        QTRY_COMPARE(d->state(), QStringLiteral("viewer"));
        QVERIFY(d->lineIndex() != nullptr);
        QVERIFY(!d->canEditAnyway());
        QCOMPARE(saveAndWait(d), QStringLiteral("error"));               // nunca grava binário
        QCOMPARE(read(p), bin);
    }

    void largeFileOpensInViewer()
    {
        QByteArray line("linha de teste com algumas palavras para o modo de visualização\n");
        QByteArray big;
        big.reserve(Document::kViewerThreshold + line.size() * 2);
        while (big.size() <= Document::kViewerThreshold) big += line;
        const QString p = write(QStringLiteral("grande.log"), big);
        Document *d = openDoc(p);
        QCOMPARE(d->state(), QStringLiteral("viewer"));
        QVERIFY(d->readOnly());
        QVERIFY(d->canEditAnyway());
        QCOMPARE(d->lineCount(), int(big.count('\n')) + 1);
        // Pesquisa no modo de visualização
        QSignalSpy found(d->search(), &SearchController::foundLine);
        d->search()->setActive(true);
        d->search()->setQuery(QStringLiteral("palavras"), false, false, false);
        d->search()->requestFindLine(10, -1, false);
        QVERIFY(found.wait(30000));
        QCOMPARE(found.first().at(0).toInt(), 10);
    }

    void newPathIsCreatedOnlyOnSave()
    {
        const QString p = m_dir.filePath(QStringLiteral("ainda-nao/existe.md")).replace(QStringLiteral("ainda-nao/"), QString());
        Document *d = m_manager->openFile(p);
        QVERIFY(d);
        QVERIFY(!QFile::exists(p));
        QCOMPARE(d->fileName(), QStringLiteral("existe.md"));
        QCOMPARE(d->language(), QStringLiteral("Markdown"));
        QCOMPARE(d->externalChange(), QString());
        d->checkDisk();
        QCOMPARE(d->externalChange(), QString());                        // não é "excluído"
        QTextCursor(d->textDocument()).insertText(QStringLiteral("# Título\n"));
        QCOMPARE(saveAndWait(d), QStringLiteral("ok"));
        QCOMPARE(read(p), QByteArray("# Título\n"));
    }

    void managerTabs()
    {
        // Fechar a última aba cria um "Sem título" vazio: sempre há onde escrever
        for (int guard = 0; guard < 100 && !(m_manager->count() == 1 && m_manager->at(0)->isEmptyUntitled()); ++guard)
            m_manager->closeDocument(m_manager->at(0));
        QCOMPARE(m_manager->count(), 1);
        QVERIFY(m_manager->current()->isEmptyUntitled());
        const QString a = write(QStringLiteral("aba-a.txt"), "a");
        const QString b = write(QStringLiteral("aba-b.txt"), "b");
        Document *da = m_manager->openFile(a);
        QCOMPARE(m_manager->count(), 1);                                  // substituiu o "Sem título" vazio
        Document *db = m_manager->openFile(b);
        QCOMPARE(m_manager->count(), 2);
        QCOMPARE(m_manager->openFile(a), da);                             // já aberto: só ganha o foco
        QCOMPARE(m_manager->currentIndex(), 0);
        const QString link = m_dir.filePath(QStringLiteral("link-para-a.txt"));
        QFile::link(a, link);
        QCOMPARE(m_manager->openFile(link), da);                          // mesmo arquivo por link
        m_manager->moveDocument(0, 1);
        QCOMPARE(m_manager->at(1), da);
        QTRY_COMPARE(db->state(), QStringLiteral("ready"));
        m_manager->closeDocument(db);
        QVERIFY(m_manager->canReopenClosed());
        m_manager->reopenClosed();
        QCOMPARE(m_manager->count(), 2);
        QVERIFY(m_manager->recentFiles().contains(b));
        m_manager->clearRecentFiles();
        QVERIFY(m_manager->recentFiles().isEmpty());
        Document *u1 = m_manager->newDocument();
        Document *u2 = m_manager->newDocument();
        QCOMPARE(u1->fileName(), QStringLiteral("Sem título"));
        QCOMPARE(u2->fileName(), QStringLiteral("Sem título 2"));
    }

    void recentLimitAndPrivacy()
    {
        m_settings->setRecentLimit(2);
        for (int i = 0; i < 4; ++i)
            m_manager->addRecent(QStringLiteral("/tmp/r%1").arg(i));
        QCOMPARE(m_manager->recentFiles().size(), 2);
        m_settings->setRecentLimit(0);
        QVERIFY(m_manager->recentFiles().isEmpty());
        m_manager->addRecent(QStringLiteral("/tmp/nao-guarda"));
        QVERIFY(m_manager->recentFiles().isEmpty());
        m_settings->setRecentLimit(10);
    }

    void searchAndReplaceAll()
    {
        const QString p = write(QStringLiteral("busca.txt"), "gato pato gato\nGATO\n");
        Document *d = openDoc(p);
        SearchController *s = d->search();
        s->setActive(true);
        QSignalSpy found(s, &SearchController::found);
        s->setQuery(QStringLiteral("gato"), false, false, false);
        s->requestFind(0, 0, false);
        QVERIFY(found.wait(5000));
        QCOMPARE(found.first().at(0).toInt(), 0);
        QCOMPARE(s->count(), 3);
        QSignalSpy replaced(s, &SearchController::replacedAll);
        s->replaceAll(QStringLiteral("cão"));
        if (replaced.isEmpty()) QVERIFY(replaced.wait(5000));
        QCOMPARE(replaced.first().at(0).toInt(), 3);
        QCOMPARE(text(d), QStringLiteral("cão pato cão\ncão\n"));
        d->textDocument()->undo();                                        // um único passo
        QCOMPARE(text(d), QStringLiteral("gato pato gato\nGATO\n"));
        // Expressão regular com grupos
        QSignalSpy replaced2(s, &SearchController::replacedAll);
        s->setQuery(QStringLiteral("(\\w)ato"), true, false, true);
        s->replaceAll(QStringLiteral("\\1ado"));
        if (replaced2.isEmpty()) QVERIFY(replaced2.wait(5000));
        QCOMPARE(text(d), QStringLiteral("gado pado gado\nGATO\n"));
    }

    void statistics()
    {
        Document *d = openDoc(write(QStringLiteral("stats.txt"), "Olá mundo — teste\n😀 fim\n"));
        // "—" e o emoji sozinhos não são palavras (critério de TextStats::countWords)
        QTRY_COMPARE(d->wordCount(), qint64(4));
        QCOMPARE(d->characterCount(), qint64(24));                        // 17 + 1 + 5 (emoji = 1) + 1
        QCOMPARE(d->lineCount(), 3);
    }
};

QTEST_MAIN(TestDocument)
#include "tst_document.moc"
