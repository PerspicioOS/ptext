// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include <QAbstractTextDocumentLayout>
#include <QFont>
#include <QFontMetricsF>
#include <QTextLayout>

#include <functional>

// Layout de texto simples, linha por linha, no lugar do layout padrão do QTextDocument.
//
// O layout padrão (usado pelo TextEdit do Qt Quick) monta molduras e mede o documento inteiro:
// com 1 MB de código ele gastava ~140 MB e ~370 ms por tecla. Este layout segue a ideia do
// QPlainTextDocumentLayout: cada linha do arquivo (bloco) só é medida quando aparece na tela
// ou quando o cursor passa por ela, e cada linha visual tem a mesma altura. Assim o custo não
// depende do tamanho do arquivo.
class PlainLayout : public QAbstractTextDocumentLayout
{
    Q_OBJECT

public:
    using FormatProvider = std::function<void(const QTextBlock &, QList<QTextLayout::FormatRange> &)>;

    explicit PlainLayout(QTextDocument *doc);

    // Parâmetros (mudar qualquer um invalida os layouts já feitos)
    void setFont(const QFont &font);
    QFont font() const { return m_font; }
    void setTabWidth(int columns);
    int tabWidth() const { return m_tabWidth; }
    void setWrapWidth(qreal width);            // <= 0 = sem quebra de linha
    qreal wrapWidth() const { return m_wrapWidth; }
    void setShowWhitespace(bool on);
    void setLineSpacing(qreal factor);         // 1.0 = normal
    void setFormatProvider(FormatProvider provider) { m_formatProvider = std::move(provider); }

    // Pré-edição do método de entrada (acentos compostos, CJK): fica no bloco do cursor
    void setPreedit(int blockNumber, int position, const QString &text,
                    const QList<QTextLayout::FormatRange> &formats);
    int preeditBlock() const { return m_preeditBlock; }

    qreal lineHeight() const { return m_lineHeight; }
    qreal ascent() const { return m_ascent; }
    qreal charWidth() const { return m_charWidth; }
    int generation() const { return m_generation; }
    void invalidateAll();                      // ex.: cores do destaque mudaram

    // Garante o layout do bloco e devolve o número de linhas visuais
    int layoutBlock(const QTextBlock &block);
    // Linhas visuais: exato se já tem layout; senão uma estimativa (sem medir)
    int lineCount(const QTextBlock &block) const;
    qreal blockHeight(const QTextBlock &block) const { return lineCount(block) * m_lineHeight; }
    void invalidateBlock(const QTextBlock &block);

    // QAbstractTextDocumentLayout
    void draw(QPainter *, const PaintContext &) override {}
    int hitTest(const QPointF &, Qt::HitTestAccuracy) const override { return -1; }
    int pageCount() const override { return 1; }
    QSizeF documentSize() const override;
    QRectF frameBoundingRect(QTextFrame *) const override;
    QRectF blockBoundingRect(const QTextBlock &block) const override;

signals:
    // Algum bloco mudou (texto, destaque ou parâmetros): a vista precisa redesenhar
    void layoutInvalidated();

protected:
    void documentChanged(int from, int charsRemoved, int charsAdded) override;

private:
    void updateMetrics();

    QFont m_font;
    QFontMetricsF m_metrics;
    int m_tabWidth = 4;
    qreal m_wrapWidth = 0;
    bool m_showWhitespace = false;
    qreal m_lineSpacing = 1.0;
    qreal m_lineHeight = 16;
    qreal m_ascent = 12;
    qreal m_lineOffset = 0;             // espaço extra acima do texto (espaçamento entre linhas)
    qreal m_charWidth = 8;
    int m_generation = 0;
    FormatProvider m_formatProvider;

    int m_preeditBlock = -1;
    int m_preeditPos = 0;
    QString m_preeditText;
    QList<QTextLayout::FormatRange> m_preeditFormats;
};
