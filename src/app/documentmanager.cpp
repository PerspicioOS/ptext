// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "documentmanager.h"

#include "document.h"
#include "filewatcher.h"
#include "settings.h"

#include <utility>

#include <QDir>
#include <QFileInfo>
#include <QTextDocument>
#include <QUrl>

namespace {
DocumentManager *g_instance = nullptr;
constexpr int kClosedHistory = 20;
}

QString DocumentManager::statePath()
{
    QString state = qEnvironmentVariable("XDG_STATE_HOME");
    if (state.isEmpty() || !QDir::isAbsolutePath(state))
        state = QDir::homePath() + QStringLiteral("/.local/state");
    return state + QStringLiteral("/ptext");
}

DocumentManager::DocumentManager(QObject *parent)
    : QObject(parent)
    , m_state(statePath() + QStringLiteral("/history.ini"), QSettings::IniFormat)
    , m_watcher(new FileWatcher(this))
{
    g_instance = this;
    m_recent = m_state.value(QStringLiteral("recent/files")).toStringList();
    applyRecentLimit();
    if (Settings *s = Settings::instance())
        connect(s, &Settings::changed, this, &DocumentManager::applyRecentLimit);
}

DocumentManager *DocumentManager::instance()
{
    return g_instance;
}

DocumentManager *DocumentManager::create(QQmlEngine *, QJSEngine *)
{
    QJSEngine::setObjectOwnership(g_instance, QJSEngine::CppOwnership);
    return g_instance;
}

Document *DocumentManager::current() const
{
    return m_docs.value(m_current);
}

void DocumentManager::setCurrentIndex(int index)
{
    if (m_docs.isEmpty())
        index = -1;
    else
        index = qBound(0, index, int(m_docs.size()) - 1);
    if (index == m_current)
        return;
    m_current = index;
    emit currentChanged();
}

int DocumentManager::nextUntitledNumber() const
{
    // O menor número livre: "Sem título", "Sem título 2"…
    for (int n = 1;; ++n) {
        bool used = false;
        for (Document *d : m_docs)
            if (d->untitled() && d->untitledNumber() == n) { used = true; break; }
        if (!used)
            return n;
    }
}

Document *DocumentManager::createDocument()
{
    auto *doc = new Document(m_nextUid++, this);
    QJSEngine::setObjectOwnership(doc, QJSEngine::CppOwnership);
    return doc;
}

void DocumentManager::attach(Document *doc)
{
    connect(doc, &Document::saved, this, [this, doc](const QString &path) {
        addRecent(path);
        m_watcher->watch(doc);           // caminho pode ter mudado (Salvar como)
    });
    connect(doc, &Document::fileChanged, this, [this, doc] { m_watcher->watch(doc); });
    if (!doc->filePath().isEmpty())
        m_watcher->watch(doc);
}

Document *DocumentManager::newDocument()
{
    Settings *s = Settings::instance();
    Document *doc = createDocument();
    doc->initUntitled(nextUntitledNumber(),
                      s ? s->defaultEncoding() : QStringLiteral("UTF-8"),
                      Encoding::lineEndingFromName(s ? s->defaultLineEnding() : QStringLiteral("LF")));
    attach(doc);
    m_docs.append(doc);
    emit documentsChanged();
    setCurrentIndex(int(m_docs.size()) - 1);
    emit documentOpened(doc);
    return doc;
}

QString DocumentManager::normalize(const QString &pathOrUrl) const
{
    QString path = pathOrUrl;
    if (path.startsWith(QLatin1String("file:")))
        path = QUrl(pathOrUrl).toLocalFile();
    if (path.isEmpty())
        return QString();
    return QDir::cleanPath(QFileInfo(path).absoluteFilePath());
}

Document *DocumentManager::documentForPath(const QString &path) const
{
    const QString p = normalize(path);
    const QString canonical = QFileInfo(p).canonicalFilePath();
    for (Document *d : m_docs) {
        if (d->filePath().isEmpty())
            continue;
        if (d->filePath() == p)
            return d;
        // Mesmo arquivo por outro caminho (link simbólico)
        if (!canonical.isEmpty() && QFileInfo(d->filePath()).canonicalFilePath() == canonical)
            return d;
    }
    return nullptr;
}

Document *DocumentManager::openFile(const QString &pathOrUrl, const QString &encoding)
{
    const QString path = normalize(pathOrUrl);
    if (path.isEmpty())
        return nullptr;
    if (Document *existing = documentForPath(path)) {
        setCurrentIndex(indexOf(existing));
        return existing;
    }
    Document *doc = createDocument();
    // Arquivo que ainda não existe: vira um documento novo com esse nome (criado ao salvar)
    if (!QFileInfo::exists(path)) {
        Settings *s = Settings::instance();
        doc->initUntitled(0, s ? s->defaultEncoding() : QStringLiteral("UTF-8"),
                          Encoding::lineEndingFromName(s ? s->defaultLineEnding() : QStringLiteral("LF")));
        doc->setNewFilePath(path);      // nada é gravado até o usuário salvar
    } else {
        doc->open(path, encoding);
    }
    attach(doc);

    // A aba vazia "Sem título" do começo dá lugar ao arquivo aberto
    int replaceIndex = -1;
    if (m_docs.size() == 1 && m_docs.first()->isEmptyUntitled())
        replaceIndex = 0;
    if (replaceIndex >= 0) {
        Document *old = m_docs.takeAt(replaceIndex);
        m_docs.insert(replaceIndex, doc);
        m_current = -1;
        emit documentsChanged();
        setCurrentIndex(replaceIndex);
        emit documentClosing(old);
        old->deleteLater();
    } else {
        m_docs.append(doc);
        emit documentsChanged();
        setCurrentIndex(int(m_docs.size()) - 1);
    }
    connect(doc, &Document::loaded, this, [this, doc] {
        if (!doc->filePath().isEmpty())
            addRecent(doc->filePath());
    }, Qt::SingleShotConnection);
    emit documentOpened(doc);
    return doc;
}

void DocumentManager::requestLine(Document *doc, int line)
{
    m_lineDocument = doc;
    m_line = doc ? line : 0;
    if (m_line > 0)
        emit lineRequested();
}

int DocumentManager::takeLine(Document *doc)
{
    if (!doc || doc != m_lineDocument)
        return 0;
    m_lineDocument.clear();
    return std::exchange(m_line, 0);
}

void DocumentManager::openFiles(const QStringList &pathsOrUrls)
{
    for (const QString &p : pathsOrUrls)
        openFile(p);
}

void DocumentManager::closeDocument(Document *doc)
{
    const int index = indexOf(doc);
    if (index < 0)
        return;
    emit documentClosing(doc);
    if (!doc->filePath().isEmpty() && QFileInfo::exists(doc->filePath())) {
        m_closed.prepend(Closed{doc->filePath(), doc->viewState().position});
        while (m_closed.size() > kClosedHistory)
            m_closed.removeLast();
        emit closedChanged();
    }
    m_watcher->unwatch(doc);
    m_docs.removeAt(index);
    // A aba que fica ativa: a da direita (ou a da esquerda, se era a última)
    int next = m_current;
    if (index < m_current || m_current >= m_docs.size())
        next = m_current - 1;
    m_current = -2;                      // força o aviso de troca
    emit documentsChanged();
    if (m_docs.isEmpty())
        newDocument();                   // sempre há um documento para escrever
    else
        setCurrentIndex(qMax(0, next));

    // Avisos de "ptext --wait"
    for (int i = m_closeWatches.size() - 1; i >= 0; --i) {
        m_closeWatches[i].docs.removeAll(doc);
        if (m_closeWatches[i].docs.isEmpty()) {
            auto cb = m_closeWatches[i].callback;
            m_closeWatches.removeAt(i);
            if (cb) cb();
        }
    }
    doc->deleteLater();
}

void DocumentManager::moveDocument(int from, int to)
{
    if (from < 0 || from >= m_docs.size() || to < 0 || to >= m_docs.size() || from == to)
        return;
    Document *cur = current();
    m_docs.move(from, to);
    m_current = int(m_docs.indexOf(cur));
    emit documentsChanged();
    emit currentChanged();
}

void DocumentManager::reopenClosed()
{
    while (!m_closed.isEmpty()) {
        const Closed c = m_closed.takeFirst();
        emit closedChanged();
        if (!QFileInfo::exists(c.path))
            continue;
        Document *doc = openFile(c.path);
        if (doc) {
            Document::ViewState v;
            v.anchor = v.position = c.position;
            doc->setViewState(v);
        }
        return;
    }
}

QList<Document *> DocumentManager::modifiedDocuments() const
{
    QList<Document *> out;
    for (Document *d : m_docs)
        if (d->modified())
            out.append(d);
    return out;
}

void DocumentManager::addRecent(const QString &path)
{
    Settings *s = Settings::instance();
    const int limit = s ? s->recentLimit() : 10;
    if (limit <= 0 || path.isEmpty())
        return;
    m_recent.removeAll(path);
    m_recent.prepend(path);
    while (m_recent.size() > limit)
        m_recent.removeLast();
    m_state.setValue(QStringLiteral("recent/files"), m_recent);
    emit recentChanged();
}

void DocumentManager::applyRecentLimit()
{
    Settings *s = Settings::instance();
    const int limit = s ? s->recentLimit() : 10;
    if (m_recent.size() <= limit)
        return;
    while (m_recent.size() > limit)
        m_recent.removeLast();
    if (m_recent.isEmpty())
        m_state.remove(QStringLiteral("recent"));
    else
        m_state.setValue(QStringLiteral("recent/files"), m_recent);
    emit recentChanged();
}

void DocumentManager::removeRecent(const QString &path)
{
    if (!m_recent.removeAll(path))
        return;
    m_state.setValue(QStringLiteral("recent/files"), m_recent);
    emit recentChanged();
}

void DocumentManager::clearRecentFiles()
{
    m_recent.clear();
    m_state.remove(QStringLiteral("recent"));
    m_state.sync();
    emit recentChanged();
}

void DocumentManager::checkAllOnDisk()
{
    m_watcher->refresh();
}

void DocumentManager::saveSession()
{
    Settings *s = Settings::instance();
    m_state.remove(QStringLiteral("session"));
    if (!s || !s->restoreSession()) {
        m_state.sync();
        return;
    }
    QStringList files;
    QVariantList positions;
    int current = 0;
    for (Document *d : m_docs) {
        if (d->filePath().isEmpty() || !QFileInfo::exists(d->filePath()))
            continue;
        if (d == this->current())
            current = int(files.size());
        files << d->filePath();
        positions << d->viewState().position;
    }
    m_state.setValue(QStringLiteral("session/files"), files);
    m_state.setValue(QStringLiteral("session/positions"), positions);
    m_state.setValue(QStringLiteral("session/current"), current);
    m_state.sync();
}

QStringList DocumentManager::restoreSession()
{
    const QStringList files = m_state.value(QStringLiteral("session/files")).toStringList();
    const QVariantList positions = m_state.value(QStringLiteral("session/positions")).toList();
    const int current = m_state.value(QStringLiteral("session/current")).toInt();
    QStringList opened;
    Document *active = nullptr;
    for (int i = 0; i < files.size(); ++i) {
        if (!QFileInfo::exists(files[i]))
            continue;
        Document *d = openFile(files[i]);
        if (!d)
            continue;
        Document::ViewState v;
        v.anchor = v.position = positions.value(i).toInt();
        d->setViewState(v);
        opened << files[i];
        if (i == current)
            active = d;
    }
    if (active)
        setCurrentIndex(indexOf(active));
    return opened;
}

Document *DocumentManager::adoptRecovered(Document *doc)
{
    doc->setParent(this);
    attach(doc);
    if (m_docs.size() == 1 && m_docs.first()->isEmptyUntitled()) {
        Document *old = m_docs.takeFirst();
        emit documentClosing(old);
        old->deleteLater();
    }
    m_docs.append(doc);
    m_current = -1;
    emit documentsChanged();
    setCurrentIndex(int(m_docs.size()) - 1);
    emit documentOpened(doc);
    return doc;
}

void DocumentManager::watchForClose(const QList<Document *> &docs, std::function<void()> callback)
{
    QList<Document *> list;
    for (Document *d : docs)
        if (d && m_docs.contains(d))
            list.append(d);
    if (list.isEmpty()) {
        if (callback) callback();
        return;
    }
    m_closeWatches.append(CloseWatch{list, std::move(callback)});
}

