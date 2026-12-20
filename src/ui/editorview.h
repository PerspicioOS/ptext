// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include <QColor>
#include <QElapsedTimer>
#include <QPointer>
#include <QQuickPaintedItem>
#include <QTextCursor>
#include <QTimer>

class Document;
class PlainLayout;
class QTextDocument;
class QTextBlock;
class QTextLayout;

// A área de edição: desenha só as linhas visíveis do documento atual (numeração, destaque da
// linha atual, seleção, ocorrências da pesquisa, cursor) e trata teclado, mouse e métodos de
// entrada. Uma só vista para todas as abas: trocar de aba troca o documento e restaura cursor e
// rolagem, sem recriar nada.
//
// Mesma abordagem do TerminalView do Vox (QQuickPaintedItem): leve no Intel UHD 620 e
// igual com ou sem aceleração gráfica.
class EditorView : public QQuickPaintedItem
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(Document *document READ document WRITE setDocument NOTIFY documentChanged)

    // Aparência e comportamento
    Q_PROPERTY(QString fontFamily READ fontFamily WRITE setFontFamily NOTIFY appearanceChanged)
    Q_PROPERTY(qreal fontPointSize READ fontPointSize WRITE setFontPointSize NOTIFY appearanceChanged)
    Q_PROPERTY(qreal lineSpacing READ lineSpacing WRITE setLineSpacing NOTIFY appearanceChanged)
    Q_PROPERTY(int tabWidth READ tabWidth WRITE setTabWidth NOTIFY appearanceChanged)
    Q_PROPERTY(bool insertSpaces MEMBER m_insertSpaces NOTIFY appearanceChanged)
    Q_PROPERTY(bool wordWrap READ wordWrap WRITE setWordWrap NOTIFY appearanceChanged)
    Q_PROPERTY(bool showLineNumbers READ showLineNumbers WRITE setShowLineNumbers NOTIFY appearanceChanged)
    Q_PROPERTY(bool highlightCurrentLine READ highlightCurrentLine WRITE setHighlightCurrentLine NOTIFY appearanceChanged)
    Q_PROPERTY(bool showWhitespace READ showWhitespace WRITE setShowWhitespace NOTIFY appearanceChanged)
    Q_PROPERTY(bool autoIndent MEMBER m_autoIndent NOTIFY appearanceChanged)
    Q_PROPERTY(bool cursorBlink READ cursorBlink WRITE setCursorBlink NOTIFY appearanceChanged)
    Q_PROPERTY(bool syntaxHighlighting READ syntaxHighlighting WRITE setSyntaxHighlighting NOTIFY appearanceChanged)
    Q_PROPERTY(bool darkTheme READ darkTheme WRITE setDarkTheme NOTIFY appearanceChanged)
    Q_PROPERTY(QColor textColor READ textColor WRITE setTextColor NOTIFY appearanceChanged)
    Q_PROPERTY(QColor selectionColor READ selectionColor WRITE setSelectionColor NOTIFY appearanceChanged)
    Q_PROPERTY(QColor currentLineColor READ currentLineColor WRITE setCurrentLineColor NOTIFY appearanceChanged)
    Q_PROPERTY(QColor gutterColor READ gutterColor WRITE setGutterColor NOTIFY appearanceChanged)
    Q_PROPERTY(QColor cursorColor READ cursorColor WRITE setCursorColor NOTIFY appearanceChanged)
    Q_PROPERTY(QColor searchColor READ searchColor WRITE setSearchColor NOTIFY appearanceChanged)

    // Estado
    Q_PROPERTY(int cursorPosition READ cursorPosition NOTIFY cursorChanged)
    Q_PROPERTY(int line READ line NOTIFY cursorChanged)                    // 1 = primeira
    Q_PROPERTY(int column READ column NOTIFY cursorChanged)                // 1 = primeira
    Q_PROPERTY(int selectionLength READ selectionLength NOTIFY cursorChanged)
    Q_PROPERTY(bool hasSelection READ hasSelection NOTIFY cursorChanged)
    Q_PROPERTY(bool canUndo READ canUndo NOTIFY undoChanged)
    Q_PROPERTY(bool canRedo READ canRedo NOTIFY undoChanged)
    Q_PROPERTY(bool readOnly READ readOnly NOTIFY documentChanged)

    // Rolagem (0 a 1), para os indicadores do QML
    Q_PROPERTY(qreal verticalPosition READ verticalPosition WRITE setVerticalPosition NOTIFY scrollChanged)
    Q_PROPERTY(qreal verticalSize READ verticalSize NOTIFY scrollChanged)
    Q_PROPERTY(qreal horizontalPosition READ horizontalPosition WRITE setHorizontalPosition NOTIFY scrollChanged)
    Q_PROPERTY(qreal horizontalSize READ horizontalSize NOTIFY scrollChanged)

public:
    explicit EditorView(QQuickItem *parent = nullptr);
    ~EditorView() override;

    Document *document() const { return m_doc; }
    void setDocument(Document *doc);

    QString fontFamily() const { return m_fontFamily; }
    void setFontFamily(const QString &f);
    qreal fontPointSize() const { return m_fontPointSize; }
    void setFontPointSize(qreal s);
    qreal lineSpacing() const { return m_lineSpacing; }
    void setLineSpacing(qreal f);
    int tabWidth() const { return m_tabWidth; }
    void setTabWidth(int w);
    bool wordWrap() const { return m_wordWrap; }
    void setWordWrap(bool on);
    bool showLineNumbers() const { return m_lineNumbers; }
    void setShowLineNumbers(bool on);
    bool highlightCurrentLine() const { return m_highlightLine; }
    void setHighlightCurrentLine(bool on);
    bool showWhitespace() const { return m_showWhitespace; }
    void setShowWhitespace(bool on);
    bool cursorBlink() const { return m_blink; }
    void setCursorBlink(bool on);
    bool syntaxHighlighting() const { return m_syntax; }
    void setSyntaxHighlighting(bool on);
    bool darkTheme() const { return m_dark; }
    void setDarkTheme(bool on);
    QColor textColor() const { return m_textColor; }
    void setTextColor(const QColor &c);
    QColor selectionColor() const { return m_selectionColor; }
    void setSelectionColor(const QColor &c);
    QColor currentLineColor() const { return m_currentLineColor; }
    void setCurrentLineColor(const QColor &c);
    QColor gutterColor() const { return m_gutterColor; }
    void setGutterColor(const QColor &c);
    QColor cursorColor() const { return m_cursorColor; }
    void setCursorColor(const QColor &c);
    QColor searchColor() const { return m_searchColor; }
    void setSearchColor(const QColor &c);

    int cursorPosition() const;
    int line() const;
    int column() const;
    int selectionLength() const;
    bool hasSelection() const;
    bool canUndo() const;
    bool canRedo() const;
    bool readOnly() const;

    qreal verticalPosition() const;
    void setVerticalPosition(qreal f);
    qreal verticalSize() const;
    qreal horizontalPosition() const;
    void setHorizontalPosition(qreal f);
    qreal horizontalSize() const;

    // Edição (para menus e atalhos do QML)
    Q_INVOKABLE void undo();
    Q_INVOKABLE void redo();
    Q_INVOKABLE void cut();
    Q_INVOKABLE void copy();
    Q_INVOKABLE void paste();
    Q_INVOKABLE void selectAll();
    Q_INVOKABLE void select(int start, int end);
    Q_INVOKABLE QString selectedText() const;
    Q_INVOKABLE void insertText(const QString &text);
    Q_INVOKABLE void goToLine(int line, int column = 1);
    Q_INVOKABLE void duplicateLines();
    Q_INVOKABLE void deleteLines();
    Q_INVOKABLE void moveLines(bool up);
    Q_INVOKABLE void indent();
    Q_INVOKABLE void unindent();
    Q_INVOKABLE void changeCase(bool upper);
    Q_INVOKABLE int trimTrailingWhitespace();
    Q_INVOKABLE int tabsToSpaces();
    Q_INVOKABLE void findNext(bool backward);
    Q_INVOKABLE bool replaceCurrent(const QString &replacement);
    Q_INVOKABLE void centerCursor();
    Q_INVOKABLE void saveViewState();

    // Para testes e para o bench
    int positionAt(const QPointF &point);
    QRectF cursorRect();
    int firstVisibleBlock() const { return m_topBlock; }

    void paint(QPainter *painter) override;
    QVariant inputMethodQuery(Qt::InputMethodQuery query) const override;

signals:
    void documentChanged();
    void appearanceChanged();
    void cursorChanged();
    void undoChanged();
    void scrollChanged();
    void contextMenuRequested(qreal x, qreal y);
    void zoomRequested(int steps);
    void searchWrapped(bool backward);
    void searchNotFound();

protected:
    void geometryChange(const QRectF &newGeometry, const QRectF &oldGeometry) override;
    bool event(QEvent *e) override;
    void keyPressEvent(QKeyEvent *e) override;
    void inputMethodEvent(QInputMethodEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void mouseReleaseEvent(QMouseEvent *e) override;
    void mouseDoubleClickEvent(QMouseEvent *e) override;
    void wheelEvent(QWheelEvent *e) override;
    void focusInEvent(QFocusEvent *e) override;
    void focusOutEvent(QFocusEvent *e) override;
    void hoverMoveEvent(QHoverEvent *e) override;

private:
    struct VisibleBlock { int number; int position; int length; qreal y; qreal height; };

    void rebind();
    void applyLayoutParams();
    void applyDocumentAppearance();
    qreal gutterWidth() const;
    qreal textLeft() const { return gutterWidth() + (m_lineNumbers ? 0 : kPadLeft); }
    qreal textAreaWidth() const;
    qreal contentWidth() const;
    void collectVisible(QVector<VisibleBlock> *out);
    void scrollBy(qreal dy);
    void scrollHorizontallyBy(qreal dx);
    void clampScroll();
    void computeMaxTop() const;
    qreal blockHeight(const QTextBlock &b) const;
    void ensureCursorVisible(bool center = false);
    void cursorMoved(bool ensureVisible = true);
    void resetBlink();
    void updatePrimarySelection();
    void moveCursor(QTextCursor::MoveOperation op, bool select, int n = 1);
    void smartHome(bool select);
    void insertNewline();
    void insertTab();
    void smartBackspace();
    void applySelection(int anchor, int position);
    void selectByMode(int pos, bool extend);
    int visibleLineCount() const;
    void scheduleUpdate();

    static constexpr qreal kPadLeft = 14;       // igual ao Vox (horizontalPadding)
    static constexpr qreal kPadTop = 8;         // igual ao Vox (verticalPadding)
    static constexpr qreal kPadRight = 14;
    static constexpr qreal kGutterGap = 14;

    QPointer<Document> m_doc;
    QPointer<QTextDocument> m_text;
    PlainLayout *m_layout = nullptr;
    QTextCursor m_cursor;
    QList<QMetaObject::Connection> m_connections;

    QString m_fontFamily;
    qreal m_fontPointSize = 10;
    qreal m_lineSpacing = 1.0;
    int m_tabWidth = 4;
    bool m_insertSpaces = true;
    bool m_wordWrap = true;
    bool m_lineNumbers = true;
    bool m_highlightLine = true;
    bool m_showWhitespace = false;
    bool m_autoIndent = true;
    bool m_blink = true;
    bool m_syntax = true;
    bool m_dark = false;
    QColor m_textColor = Qt::black;
    QColor m_selectionColor = QColor(0, 120, 215, 60);
    QColor m_currentLineColor = QColor(0, 0, 0, 15);
    QColor m_gutterColor = Qt::gray;
    QColor m_cursorColor = Qt::black;
    QColor m_searchColor = QColor(255, 200, 0, 90);

    int m_topBlock = 0;
    qreal m_topOffset = 0;
    qreal m_hScroll = 0;
    qreal m_maxSeenWidth = 0;
    mutable bool m_maxTopValid = false;
    mutable int m_maxTopBlock = 0;
    mutable qreal m_maxTopOffset = 0;
    int m_visibleBlocks = 1;

    QTimer m_blinkTimer;
    bool m_cursorOn = true;
    QTimer m_autoScroll;
    QPointF m_lastMouse;
    bool m_selecting = false;
    int m_clickCount = 0;
    QElapsedTimer m_lastClick;
    QPointF m_lastClickPos;
    int m_selectMode = 0;                        // 0 caractere, 1 palavra, 2 linha
    int m_originStart = 0, m_originEnd = 0;      // palavra/linha do clique inicial
    QString m_preedit;
    int m_preeditCursor = 0;
    bool m_updatePending = false;
};
