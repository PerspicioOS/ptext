// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include <QList>
#include <QObject>
#include <QPointer>
#include <QQmlEngine>
#include <QSettings>
#include <QStringList>

class Document;
class FileWatcher;

// As abas abertas: criar, abrir, fechar, reordenar, reabrir a última fechada, arquivos recentes
// e sessão. Exposto ao QML como o singleton "Documents".
//
// Fechar com alterações não salvas é decidido pela janela (ela pergunta); aqui o fechamento é
// sempre definitivo.
class DocumentManager : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Documents)
    QML_SINGLETON

    Q_PROPERTY(QList<Document *> documents READ documents NOTIFY documentsChanged)
    Q_PROPERTY(int count READ count NOTIFY documentsChanged)
    Q_PROPERTY(int currentIndex READ currentIndex WRITE setCurrentIndex NOTIFY currentChanged)
    Q_PROPERTY(Document *current READ current NOTIFY currentChanged)
    Q_PROPERTY(bool canReopenClosed READ canReopenClosed NOTIFY closedChanged)
    Q_PROPERTY(QStringList recentFiles READ recentFiles NOTIFY recentChanged)

public:
    explicit DocumentManager(QObject *parent);
    static DocumentManager *instance();
    static DocumentManager *create(QQmlEngine *, QJSEngine *);

    QList<Document *> documents() const { return m_docs; }
    int count() const { return int(m_docs.size()); }
    int currentIndex() const { return m_current; }
    void setCurrentIndex(int index);
    Document *current() const;
    bool canReopenClosed() const { return !m_closed.isEmpty(); }
    QStringList recentFiles() const { return m_recent; }

    Q_INVOKABLE Document *newDocument();
    // Abre caminhos ou URLs (file://). Arquivos já abertos só ganham o foco.
    Q_INVOKABLE void openFiles(const QStringList &pathsOrUrls);
    Q_INVOKABLE Document *openFile(const QString &path, const QString &encoding = QString());
    Q_INVOKABLE void closeDocument(Document *doc);
    Q_INVOKABLE void moveDocument(int from, int to);
    Q_INVOKABLE void reopenClosed();
    Q_INVOKABLE int indexOf(Document *doc) const { return int(m_docs.indexOf(doc)); }
    Q_INVOKABLE Document *at(int index) const { return m_docs.value(index); }
    Q_INVOKABLE QList<Document *> modifiedDocuments() const;
    Q_INVOKABLE void clearRecentFiles();
    Q_INVOKABLE void removeRecent(const QString &path);
    Q_INVOKABLE void checkAllOnDisk();

    // "ptext --line": o arquivo pode ainda estar sendo lido, então o pedido espera a janela buscá-lo
    void requestLine(Document *doc, int line);
    Q_INVOKABLE int takeLine(Document *doc);    // 0 = nenhum pedido

    Document *documentForPath(const QString &path) const;
    void addRecent(const QString &path);
    void applyRecentLimit();

    // Sessão (só arquivos salvos e a posição do cursor)
    void saveSession();
    QStringList restoreSession();         // devolve os caminhos reabertos

    // Recuperação: documento já preenchido, entra como aba nova
    Document *createDetached() { return createDocument(); }
    Document *adoptRecovered(Document *doc);

    // Avisado quando as abas pedidas por "ptext --wait" forem todas fechadas
    void watchForClose(const QList<Document *> &docs, std::function<void()> callback);

    static QString statePath();             // ~/.local/state/ptext

signals:
    void documentsChanged();
    void currentChanged();
    void closedChanged();
    void recentChanged();
    void documentOpened(Document *doc);
    void lineRequested();
    void documentClosing(Document *doc);

private:
    Document *createDocument();
    void attach(Document *doc);
    int nextUntitledNumber() const;
    QString normalize(const QString &pathOrUrl) const;

    QList<Document *> m_docs;
    int m_current = -1;
    int m_nextUid = 1;
    QPointer<Document> m_lineDocument;
    int m_line = 0;
    struct Closed { QString path; int position; };
    QList<Closed> m_closed;
    QStringList m_recent;
    QSettings m_state;
    FileWatcher *m_watcher;
    struct CloseWatch { QList<Document *> docs; std::function<void()> callback; };
    QList<CloseWatch> m_closeWatches;
};
