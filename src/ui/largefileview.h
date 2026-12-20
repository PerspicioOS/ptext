// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include <QColor>
#include <QFont>
#include <QPointer>
#include <QQuickPaintedItem>

#include <memory>

class Document;
class LineFileIndex;

// Vista do modo de visualização (arquivos muito grandes e binários): só leitura, linha por
// linha, sem quebra automática. Lê do disco apenas as linhas visíveis. Permite rolar, ir para
// uma linha, pesquisar, selecionar linhas inteiras e copiá-las.
class LargeFileView : public QQuickPaintedItem
{
    Q_OBJECT
    QML_ELEMENT

    Q_PROPERTY(Document *document READ document WRITE setDocument NOTIFY documentChanged)
    Q_PROPERTY(QString fontFamily READ fontFamily WRITE setFontFamily NOTIFY appearanceChanged)
    Q_PROPERTY(qreal fontPointSize READ fontPointSize WRITE setFontPointSize NOTIFY appearanceChanged)
    Q_PROPERTY(int tabWidth MEMBER m_tabWidth NOTIFY appearanceChanged)
    Q_PROPERTY(bool showLineNumbers MEMBER m_lineNumbers NOTIFY appearanceChanged)
    Q_PROPERTY(QColor textColor MEMBER m_textColor NOTIFY appearanceChanged)
    Q_PROPERTY(QColor gutterColor MEMBER m_gutterColor NOTIFY appearanceChanged)
    Q_PROPERTY(QColor selectionColor MEMBER m_selectionColor NOTIFY appearanceChanged)
    Q_PROPERTY(QColor currentLineColor MEMBER m_currentLineColor NOTIFY appearanceChanged)
    Q_PROPERTY(QColor searchColor MEMBER m_searchColor NOTIFY appearanceChanged)

    Q_PROPERTY(int line READ line NOTIFY cursorChanged)
    Q_PROPERTY(int selectedLines READ selectedLines NOTIFY cursorChanged)
    Q_PROPERTY(qreal verticalPosition READ verticalPosition WRITE setVerticalPosition NOTIFY scrollChanged)
    Q_PROPERTY(qreal verticalSize READ verticalSize NOTIFY scrollChanged)
    Q_PROPERTY(qreal horizontalPosition READ horizontalPosition WRITE setHorizontalPosition NOTIFY scrollChanged)
    Q_PROPERTY(qreal horizontalSize READ horizontalSize NOTIFY scrollChanged)

public:
    explicit LargeFileView(QQuickItem *parent = nullptr);

    Document *document() const { return m_doc; }
    void setDocument(Document *doc);
    QString fontFamily() const { return m_fontFamily; }
    void setFontFamily(const QString &f);
    qreal fontPointSize() const { return m_fontPointSize; }
    void setFontPointSize(qreal s);

    int line() const { return m_cursorLine + 1; }
    int selectedLines() const;
    qreal verticalPosition() const;
    void setVerticalPosition(qreal f);
    qreal verticalSize() const;
    qreal horizontalPosition() const;
    void setHorizontalPosition(qreal f);
    qreal horizontalSize() const;

    Q_INVOKABLE void goToLine(int line);
    Q_INVOKABLE void copy();
    Q_INVOKABLE void selectAll();
    Q_INVOKABLE void findNext(bool backward);

    void paint(QPainter *p) override;

signals:
    void documentChanged();
    void appearanceChanged();
    void cursorChanged();
    void scrollChanged();
    void contextMenuRequested(qreal x, qreal y);
    void zoomRequested(int steps);
    void searchWrapped(bool backward);
    void searchNotFound();
    void copyTruncated();

protected:
    void keyPressEvent(QKeyEvent *e) override;
    void mousePressEvent(QMouseEvent *e) override;
    void mouseMoveEvent(QMouseEvent *e) override;
    void wheelEvent(QWheelEvent *e) override;
    void geometryChange(const QRectF &n, const QRectF &o) override;
    void focusInEvent(QFocusEvent *e) override;
    void focusOutEvent(QFocusEvent *e) override;

private:
    void rebind();
    void updateFont();
    int lineCount() const;
    int visibleLines() const;
    int maxTop() const;
    void setTop(int top);
    void setCursorLine(int line, bool extend);
    void ensureVisible(int line);
    int lineAt(qreal y) const;
    qreal gutterWidth() const;
    QString displayText(const QString &raw, QVector<int> *columnMap) const;

    QPointer<Document> m_doc;
    std::shared_ptr<LineFileIndex> m_index;
    QString m_fontFamily;
    qreal m_fontPointSize = 10;
    QFont m_font;
    qreal m_lineHeight = 16;
    qreal m_ascent = 12;
    qreal m_charWidth = 8;
    int m_tabWidth = 4;
    bool m_lineNumbers = true;
    QColor m_textColor = Qt::black, m_gutterColor = Qt::gray, m_selectionColor = QColor(0, 120, 215, 60);
    QColor m_currentLineColor = QColor(0, 0, 0, 15), m_searchColor = QColor(255, 200, 0, 90);

    int m_top = 0;
    qreal m_hScroll = 0;
    int m_cursorLine = 0;
    int m_anchorLine = 0;
    int m_hitColumn = -1, m_hitLength = 0;   // ocorrência atual da pesquisa
    QList<QMetaObject::Connection> m_connections;
};
