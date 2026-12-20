// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include "core/linefileindex.h"
#include "core/searchengine.h"

#include <QObject>
#include <QQmlEngine>
#include <QRegularExpression>
#include <QTimer>

#include <atomic>
#include <memory>

class Document;

// Pesquisa e substituição de um documento.
//
// A contagem e as posições de todas as ocorrências são calculadas numa thread de trabalho,
// sobre uma cópia do texto: a janela continua respondendo mesmo com documentos grandes ou
// expressões regulares caras (há limite de tempo). Enquanto o usuário digita no documento, as
// posições já conhecidas são deslocadas na hora e recalculadas logo depois.
class SearchController : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_UNCREATABLE("Pertence ao Document")

    Q_PROPERTY(QString text READ text NOTIFY queryChanged)
    Q_PROPERTY(bool caseSensitive READ caseSensitive NOTIFY queryChanged)
    Q_PROPERTY(bool wholeWords READ wholeWords NOTIFY queryChanged)
    Q_PROPERTY(bool regex READ regex NOTIFY queryChanged)
    Q_PROPERTY(bool active READ active WRITE setActive NOTIFY activeChanged)
    Q_PROPERTY(qint64 count READ count NOTIFY resultsChanged)
    Q_PROPERTY(int current READ current NOTIFY resultsChanged)          // 1 = primeira; 0 = nenhuma
    Q_PROPERTY(bool busy READ busy NOTIFY busyChanged)
    Q_PROPERTY(bool partial READ partial NOTIFY resultsChanged)         // tempo esgotado ou limite
    Q_PROPERTY(QString error READ error NOTIFY resultsChanged)

public:
    explicit SearchController(Document *doc);
    ~SearchController() override;

    QString text() const { return m_options.text; }
    bool caseSensitive() const { return m_options.caseSensitive; }
    bool wholeWords() const { return m_options.wholeWords; }
    bool regex() const { return m_options.regex; }
    bool active() const { return m_active; }
    void setActive(bool on);
    qint64 count() const { return m_total; }
    int current() const { return m_current; }
    bool busy() const { return m_busy; }
    bool partial() const { return m_partial; }
    QString error() const { return m_error; }

    Q_INVOKABLE void setQuery(const QString &text, bool caseSensitive, bool wholeWords, bool regex);

    // Busca a partir da seleção atual. O resultado chega em found()/notFound() (na hora, se as
    // posições já estão prontas; senão assim que ficarem).
    void requestFind(int selectionStart, int selectionEnd, bool backward);
    // Atualiza "n de N" conforme a seleção
    void selectionChanged(int start, int end);

    // Para o desenho
    QVector<Search::Match> matchesBetween(int from, int to) const;
    QVector<LineFileIndex::Hit> hitsBetween(int firstLine, int lastLine) const;
    void requestFindLine(int line, int column, bool backward);

    QRegularExpression expression() const { return m_re; }
    Q_INVOKABLE void replaceAll(const QString &replacement);

    void documentReplaced();

signals:
    void queryChanged();
    void activeChanged();
    void resultsChanged();
    void busyChanged();
    void found(int start, int length, bool wrapped);
    void foundLine(int line, int column, int length, bool wrapped);
    void notFound();
    void replacedAll(int count);

private:
    void run();
    void schedule(int ms);
    void onContentsChange(int position, int removed, int added);
    void execPendingFind();
    void setBusy(bool b);

    Document *m_doc;
    Search::Options m_options;
    QRegularExpression m_re;
    bool m_active = false;
    QTimer m_timer;
    int m_generation = 0;
    std::shared_ptr<std::atomic_bool> m_cancel;
    bool m_fresh = false;              // posições correspondem ao texto atual
    bool m_busy = false;
    QVector<Search::Match> m_matches;
    QVector<LineFileIndex::Hit> m_hits;    // modo de visualização
    qint64 m_total = 0;
    int m_current = 0;
    bool m_partial = false;
    QString m_error;
    QMetaObject::Connection m_docConnection;

    struct PendingFind { bool valid = false; int start = 0; int end = 0; bool backward = false; bool line = false; };
    PendingFind m_pending;
    QString m_pendingReplaceAll;
    bool m_hasPendingReplaceAll = false;
};
