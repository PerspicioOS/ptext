// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include <QColor>
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QTextCharFormat>
#include <QTextLayout>
#include <QTimer>

#include <KSyntaxHighlighting/AbstractHighlighter>
#include <KSyntaxHighlighting/Definition>
#include <KSyntaxHighlighting/Format>
#include <KSyntaxHighlighting/Theme>

#include "blockdata.h"

class QTextDocument;
namespace KSyntaxHighlighting { class Repository; }

// Destaque de sintaxe incremental com o KSyntaxHighlighting.
//
// O QSyntaxHighlighter padrão colore o documento inteiro de uma vez ao abrir (segundos num
// arquivo grande, com a interface parada). Aqui o trabalho é feito aos poucos, em fatias de
// poucos milissegundos quando o aplicativo está ocioso, começando pelo que está na tela. Ao
// digitar, só a linha alterada é refeita, e as seguintes apenas enquanto o estado mudar (fechar
// um comentário, por exemplo). As cores ficam guardadas em cada linha (BlockData) e só viram
// formatação quando a linha aparece na tela.
class Highlighter : public QObject, public KSyntaxHighlighting::AbstractHighlighter
{
    Q_OBJECT
    Q_INTERFACES(KSyntaxHighlighting::AbstractHighlighter)

public:
    Highlighter(QTextDocument *doc, KSyntaxHighlighting::Repository *repository, QObject *parent = nullptr);

    void setDefinition(const KSyntaxHighlighting::Definition &def) override;
    void setTheme(const KSyntaxHighlighting::Theme &theme) override;
    void setEnabled(bool on);
    bool isEnabled() const { return m_enabled; }
    bool isActive() const;          // ligado e com uma linguagem que colore algo
    bool isIdle() const { return m_dirty == INT_MAX || !isActive(); }

    // Cor do texto normal (a do tema do Perspicio): cores iguais à do texto normal do tema do
    // KSyntaxHighlighting são omitidas, para o texto comum seguir o tema claro/escuro do sistema.
    void setNormalTextColor(const QColor &c);

    // Trechos coloridos do bloco, prontos para o QTextLayout
    void formatsFor(const QTextBlock &block, QList<QTextLayout::FormatRange> &out);

    // Colore sincronamente até o bloco indicado, se o que falta for pouco (até maxBlocks).
    // Devolve true se o bloco ficou pronto.
    bool ensureHighlighted(int blockNumber, int maxBlocks = 4000);

    // Processa por no máximo "budgetMs", parando depois de "stopAfter" (temporizador e testes)
    void process(int budgetMs, int stopAfter = INT_MAX);

signals:
    // Blocos que ganharam cores novas (a vista redesenha se estiverem visíveis)
    void blocksHighlighted(int firstBlock, int lastBlock);

protected:
    void applyFormat(int offset, int length, const KSyntaxHighlighting::Format &format) override;

private:
    void onContentsChange(int position, int removed, int added);
    void invalidateAll();
    void schedule();
    bool isValid(const QTextBlock &block) const;

    QPointer<QTextDocument> m_doc;
    KSyntaxHighlighting::Repository *m_repository;
    QTimer m_timer;
    bool m_enabled = true;
    int m_generation = 0;
    int m_dirty = INT_MAX;              // primeiro bloco possivelmente desatualizado
    QVector<FormatRun> m_current;       // trechos da linha sendo processada
    QHash<int, KSyntaxHighlighting::Format> m_formats;     // id -> formato da definição
    QHash<int, QTextCharFormat> m_formatCache;             // id -> formatação no tema atual
    const QTextCharFormat &charFormat(int id);
    QColor m_normalColor;
};
