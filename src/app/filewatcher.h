// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include <QFileSystemWatcher>
#include <QHash>
#include <QObject>
#include <QPointer>
#include <QSet>
#include <QTimer>

class Document;

// Observa os arquivos abertos (QFileSystemWatcher, inotify no Linux) e avisa cada documento
// quando o arquivo dele muda, some ou volta. Também observa a pasta: muitos programas salvam
// trocando o arquivo por outro (renomeação), e aí o aviso do arquivo antigo se perde.
class FileWatcher : public QObject
{
    Q_OBJECT

public:
    explicit FileWatcher(QObject *parent = nullptr);

    void watch(Document *doc);
    void unwatch(Document *doc);
    void refresh();                         // confere todos (ex.: janela voltou a ficar ativa)

private:
    void onPathChanged(const QString &path);
    void flush();
    void rebuild();

    QFileSystemWatcher m_watcher;
    QList<QPointer<Document>> m_docs;
    QSet<QString> m_pendingPaths;
    QTimer m_debounce;
};
