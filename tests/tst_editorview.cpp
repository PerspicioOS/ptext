// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "app/document.h"
#include "app/documentmanager.h"
#include "app/settings.h"
#include "core/plainlayout.h"
#include "ui/editorview.h"

#include <QClipboard>
#include <QElapsedTimer>
#include <QInputMethodEvent>
#include <QQuickWindow>
#include <QTemporaryDir>
#include <QTextCursor>
#include <QTextDocument>
#include <QtTest>

// A vista do editor de verdade, numa janela sem tela: teclado, método de entrada, seleção,
// desfazer, rolagem e desenho.
class TestEditorView : public QObject
{
    Q_OBJECT

    QTemporaryDir m_dir;
    Settings *m_settings = nullptr;
    DocumentManager *m_manager = nullptr;
    QQuickWindow *m_window = nullptr;
    EditorView *m_view = nullptr;
    Document *m_doc = nullptr;

    QString text() const { return m_doc->contentForRecovery(); }
    void type(const QString &s)
    {
        // Um evento de tecla por caractere, com o texto (como um teclado com acentos)
        for (QChar c : s) {
            QKeyEvent press(QEvent::KeyPress, 0, Qt::NoModifier, QString(c));
            QKeyEvent release(QEvent::KeyRelease, 0, Qt::NoModifier, QString(c));
            QCoreApplication::sendEvent(m_window, &press);
            QCoreApplication::sendEvent(m_window, &release);
        }
    }
    void key(Qt::Key k, Qt::KeyboardModifiers m = Qt::NoModifier) { QTest::keyClick(m_window, k, m); }
    void reset(const QString &content)
    {
        m_doc = m_manager->newDocument();
        if (!content.isEmpty())
            QTextCursor(m_doc->textDocument()).insertText(content);
        m_view->setDocument(m_doc);
        m_view->select(0, 0);
        m_view->forceActiveFocus();
    }

private slots:
    void initTestCase()
    {
        qputenv("XDG_STATE_HOME", m_dir.filePath(QStringLiteral("state")).toLocal8Bit());
        qputenv("XDG_CONFIG_HOME", m_dir.filePath(QStringLiteral("config")).toLocal8Bit());
        m_settings = new Settings(this);
        m_manager = new DocumentManager(this);
        m_window = new QQuickWindow;
        m_window->resize(800, 500);
        m_view = new EditorView(m_window->contentItem());
        m_view->setSize(QSizeF(800, 500));
        m_view->setFontPointSize(10);
        m_window->show();
        QVERIFY(QTest::qWaitForWindowExposed(m_window));
    }
    void cleanupTestCase() { delete m_window; }

    void typingAndUnicode()
    {
        reset(QString());
        type(QStringLiteral("Olá, ação"));
        QCOMPARE(text(), QStringLiteral("Olá, ação"));
        QCOMPARE(m_view->column(), 10);
        m_view->insertText(QStringLiteral(" 日本語 😀"));
        QCOMPARE(text(), QStringLiteral("Olá, ação 日本語 😀"));
        key(Qt::Key_Backspace);                         // apaga o emoji inteiro (par substituto)
        QCOMPARE(text(), QStringLiteral("Olá, ação 日本語 "));
    }
    void inputMethodComposition()
    {
        reset(QString());
        // Tecla morta: primeiro a pré-edição (não entra no texto), depois o caractere composto
        QInputMethodEvent pre(QStringLiteral("~"), {});
        QCoreApplication::sendEvent(m_view, &pre);
        QCOMPARE(text(), QString());
        QInputMethodEvent commit;
        commit.setCommitString(QStringLiteral("ã"));
        QCoreApplication::sendEvent(m_view, &commit);
        QCOMPARE(text(), QStringLiteral("ã"));
        QVERIFY(m_view->inputMethodQuery(Qt::ImEnabled).toBool());
        QCOMPARE(m_view->inputMethodQuery(Qt::ImSurroundingText).toString(), QStringLiteral("ã"));
        QVERIFY(m_view->inputMethodQuery(Qt::ImCursorRectangle).toRectF().height() > 0);
    }
    void enterKeepsIndentation()
    {
        reset(QStringLiteral("    def f():"));
        key(Qt::Key_End);
        key(Qt::Key_Return);
        type(QStringLiteral("x"));
        QCOMPARE(text(), QStringLiteral("    def f():\n    x"));
        m_view->setProperty("autoIndent", false);
        key(Qt::Key_Return);
        type(QStringLiteral("y"));
        QCOMPARE(text(), QStringLiteral("    def f():\n    x\ny"));
        m_view->setProperty("autoIndent", true);
    }
    void tabAndSmartBackspace()
    {
        reset(QStringLiteral("ab"));
        key(Qt::Key_End);
        key(Qt::Key_Tab);                                // até a próxima parada (coluna 4)
        QCOMPARE(text(), QStringLiteral("ab  "));
        reset(QString());
        key(Qt::Key_Tab);
        key(Qt::Key_Tab);
        QCOMPARE(text(), QStringLiteral("        "));
        key(Qt::Key_Backspace);                          // volta uma parada inteira
        QCOMPARE(text(), QStringLiteral("    "));
        m_view->setProperty("insertSpaces", false);
        reset(QString());
        key(Qt::Key_Tab);
        QCOMPARE(text(), QStringLiteral("\t"));
        m_view->setProperty("insertSpaces", true);
    }
    void tabIndentsSelectedLines()
    {
        reset(QStringLiteral("a\nb"));
        m_view->selectAll();
        key(Qt::Key_Tab);
        QCOMPARE(text(), QStringLiteral("    a\n    b"));
        key(Qt::Key_Backtab, Qt::ShiftModifier);
        QCOMPARE(text(), QStringLiteral("a\nb"));
    }
    void smartHome()
    {
        reset(QStringLiteral("    código"));
        key(Qt::Key_End);
        key(Qt::Key_Home);
        QCOMPARE(m_view->column(), 5);                   // primeiro caractere visível
        key(Qt::Key_Home);
        QCOMPARE(m_view->column(), 1);                   // depois a coluna 1
    }
    void selectionUndoRedo()
    {
        reset(QStringLiteral("um dois"));
        key(Qt::Key_End);
        key(Qt::Key_Left, Qt::ShiftModifier | Qt::ControlModifier);
        QCOMPARE(m_view->selectedText(), QStringLiteral("dois"));
        type(QStringLiteral("três"));
        QCOMPARE(text(), QStringLiteral("um três"));
        key(Qt::Key_Z, Qt::ControlModifier);
        QCOMPARE(text(), QStringLiteral("um dois"));
        key(Qt::Key_Y, Qt::ControlModifier);
        QCOMPARE(text(), QStringLiteral("um três"));
        key(Qt::Key_Z, Qt::ControlModifier | Qt::ShiftModifier);    // Ctrl+Shift+Z também refaz
        QCOMPARE(text(), QStringLiteral("um três"));
    }
    void clipboard()
    {
        reset(QStringLiteral("linha 1\nlinha 2"));
        m_view->selectAll();
        m_view->copy();
        QCOMPARE(QGuiApplication::clipboard()->text(), QStringLiteral("linha 1\nlinha 2"));
        QGuiApplication::clipboard()->setText(QStringLiteral("a\r\nb"));    // do Windows
        key(Qt::Key_End, Qt::ControlModifier);
        m_view->paste();
        QCOMPARE(text(), QStringLiteral("linha 1\nlinha 2a\nb"));          // CRLF vira uma quebra só
        QCOMPARE(m_doc->textDocument()->blockCount(), 3);
    }
    void lineOperationsThroughView()
    {
        reset(QStringLiteral("1\n2\n3"));
        m_view->goToLine(2);
        QCOMPARE(m_view->line(), 2);
        m_view->duplicateLines();
        QCOMPARE(text(), QStringLiteral("1\n2\n2\n3"));
        m_view->moveLines(true);
        m_view->deleteLines();
        QCOMPARE(m_doc->textDocument()->blockCount(), 3);
        m_view->changeCase(true);
    }
    void verticalMovementKeepsColumn()
    {
        reset(QStringLiteral("abcdef\nab\nabcdef"));
        m_view->select(5, 5);
        key(Qt::Key_Down);
        QCOMPARE(m_view->line(), 2);
        QCOMPARE(m_view->column(), 3);                   // fim da linha curta
        key(Qt::Key_Down);
        QCOMPARE(m_view->line(), 3);
        QCOMPARE(m_view->column(), 6);                   // volta para a coluna desejada
    }
    void positionAndCursorRectAgree()
    {
        QString t;
        for (int i = 0; i < 300; ++i) t += QStringLiteral("linha número %1\n").arg(i);
        reset(t);
        m_view->goToLine(150, 4);
        const QRectF r = m_view->cursorRect();
        QVERIFY(r.top() >= 0 && r.bottom() <= m_view->height());
        const int pos = m_view->positionAt(r.center() + QPointF(1, 0));
        QCOMPARE(pos, m_view->cursorPosition());
    }
    void scrollingAndPainting()
    {
        QString t;
        for (int i = 0; i < 5000; ++i) t += QStringLiteral("int x%1 = %1; // uma linha razoavelmente comprida para testar a quebra automática\n").arg(i);
        reset(t);
        for (bool wrap : {true, false}) {
            m_view->setWordWrap(wrap);
            m_view->setVerticalPosition(0.5);
            QVERIFY(m_view->verticalPosition() > 0.4 && m_view->verticalPosition() < 0.6);
            const QImage img = m_window->grabWindow();
            QVERIFY(!img.isNull());
            m_view->setVerticalPosition(1.0);
            m_window->grabWindow();
            m_view->setVerticalPosition(0);
            QCOMPARE(m_view->firstVisibleBlock(), 0);
        }
        // Ctrl+End e voltar: o cursor sempre fica visível
        key(Qt::Key_End, Qt::ControlModifier);
        QVERIFY(m_view->cursorRect().bottom() <= m_view->height());
        key(Qt::Key_Home, Qt::ControlModifier);
        QCOMPARE(m_view->firstVisibleBlock(), 0);
    }
    void typingStaysFastInLargeDocument()
    {
        QString t;
        t.reserve(2000000);
        for (int i = 0; i < 40000; ++i) t += QStringLiteral("linha %1 com texto qualquer para encher\n").arg(i);
        reset(t);
        m_view->goToLine(20000);
        QElapsedTimer timer;
        timer.start();
        for (int i = 0; i < 50; ++i) {
            m_view->insertText(QStringLiteral("x"));
            m_window->grabWindow();                      // um quadro por tecla
        }
        const qint64 perKey = timer.elapsed() / 50;
        qInfo("Tempo por tecla (com desenho) num documento de %lld KB: %lld ms",
              qint64(t.size() / 1024), perKey);
        QVERIFY2(perKey < 50, qPrintable(QString::number(perKey)));
    }
    void lineSpacingAndThemeDoNotTouchUndo()
    {
        reset(QStringLiteral("abc"));
        QVERIFY(m_doc->textDocument()->isUndoAvailable());
        m_doc->textDocument()->clearUndoRedoStacks();
        m_doc->textDocument()->setModified(false);
        m_view->setLineSpacing(1.5);
        m_view->setDarkTheme(true);
        m_view->setFontPointSize(14);
        QVERIFY(!m_doc->textDocument()->isUndoAvailable());
        QVERIFY(!m_doc->modified());
        m_view->setLineSpacing(1.0);
        m_view->setDarkTheme(false);
        m_view->setFontPointSize(10);
    }
    void switchingDocumentsRestoresState()
    {
        reset(QStringLiteral("primeiro\ndocumento"));
        Document *first = m_doc;
        m_view->goToLine(2, 4);
        reset(QStringLiteral("segundo"));
        QCOMPARE(m_view->line(), 1);
        m_view->setDocument(first);
        QCOMPARE(m_view->line(), 2);
        QCOMPARE(m_view->column(), 4);
    }
};

QTEST_MAIN(TestEditorView)
#include "tst_editorview.moc"
