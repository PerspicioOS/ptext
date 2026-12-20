// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "filewatcher.h"

#include "document.h"

#include <QDir>
#include <QFileInfo>

FileWatcher::FileWatcher(QObject *parent)
    : QObject(parent)
{
    m_debounce.setSingleShot(true);
    m_debounce.setInterval(250);         // espera o outro programa terminar de gravar
    connect(&m_debounce, &QTimer::timeout, this, &FileWatcher::flush);
    connect(&m_watcher, &QFileSystemWatcher::fileChanged, this, &FileWatcher::onPathChanged);
    connect(&m_watcher, &QFileSystemWatcher::directoryChanged, this, &FileWatcher::onPathChanged);
}

void FileWatcher::watch(Document *doc)
{
    if (!m_docs.contains(doc))
        m_docs.append(doc);
    rebuild();
}

void FileWatcher::unwatch(Document *doc)
{
    m_docs.removeAll(doc);
    rebuild();
}

void FileWatcher::rebuild()
{
    QSet<QString> wanted;
    for (const QPointer<Document> &d : std::as_const(m_docs)) {
        if (!d || d->filePath().isEmpty())
            continue;
        const QFileInfo fi(d->filePath());
        if (fi.exists())
            wanted.insert(fi.absoluteFilePath());
        if (fi.absoluteDir().exists())
            wanted.insert(fi.absolutePath());
    }
    const QStringList current = m_watcher.files() + m_watcher.directories();
    for (const QString &p : current)
        if (!wanted.contains(p))
            m_watcher.removePath(p);
    const QSet<QString> have(current.begin(), current.end());
    for (const QString &p : std::as_const(wanted))
        if (!have.contains(p))
            m_watcher.addPath(p);
}

void FileWatcher::onPathChanged(const QString &path)
{
    m_pendingPaths.insert(path);
    m_debounce.start();
}

void FileWatcher::flush()
{
    const QSet<QString> paths = m_pendingPaths;
    m_pendingPaths.clear();
    for (const QPointer<Document> &d : std::as_const(m_docs)) {
        if (!d || d->filePath().isEmpty())
            continue;
        const QFileInfo fi(d->filePath());
        if (paths.contains(fi.absoluteFilePath()) || paths.contains(fi.absolutePath()))
            d->checkDisk();
    }
    rebuild();      // arquivos trocados por renomeação precisam ser observados de novo
}

void FileWatcher::refresh()
{
    for (const QPointer<Document> &d : std::as_const(m_docs))
        if (d)
            d->checkDisk();
    rebuild();
}
