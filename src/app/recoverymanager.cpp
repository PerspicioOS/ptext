// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "recoverymanager.h"

#include "document.h"
#include "documentmanager.h"
#include "settings.h"

#include <QDateTime>
#include <QFileInfo>
#include <QJsonObject>
#include <QSet>

namespace {
RecoveryManager *g_instance = nullptr;
}

RecoveryManager::RecoveryManager(QObject *parent)
    : QObject(parent)
{
    g_instance = this;
    connect(&m_timer, &QTimer::timeout, this, &RecoveryManager::tick);
}

RecoveryManager *RecoveryManager::instance()
{
    return g_instance;
}

RecoveryManager *RecoveryManager::create(QQmlEngine *, QJSEngine *)
{
    QJSEngine::setObjectOwnership(g_instance, QJSEngine::CppOwnership);
    return g_instance;
}

void RecoveryManager::start()
{
    if (Settings *s = Settings::instance())
        connect(s, &Settings::changed, this, &RecoveryManager::applySettings);
    m_pending = m_store.orphans();
    emit pendingChanged();
    applySettings();
}

void RecoveryManager::applySettings()
{
    Settings *s = Settings::instance();
    const bool enabled = s ? s->recovery() : true;
    if (enabled && !m_started) {
        m_started = m_store.beginSession();
    } else if (!enabled && m_started) {
        // Desligada: nada fica guardado
        m_store.endSession();
        m_started = false;
        m_savedRevision.clear();
        m_hasSnapshot.clear();
    }
    m_enabled = enabled && m_started;
    if (m_enabled) {
        const int interval = (s ? s->recoveryInterval() : 30) * 1000;
        if (m_timer.interval() != interval || !m_timer.isActive())
            m_timer.start(interval);
    } else {
        m_timer.stop();
    }
}

QString RecoveryManager::idFor(Document *doc) const
{
    return QStringLiteral("doc-%1").arg(doc->uid());
}

void RecoveryManager::tick()
{
    if (!m_enabled)
        return;
    DocumentManager *dm = DocumentManager::instance();
    if (!dm)
        return;
    QSet<int> alive;
    const QList<Document *> docs = dm->documents();
    for (Document *d : docs) {
        alive.insert(d->uid());
        const QString id = idFor(d);
        if (!d->modified() || d->state() != QLatin1String("ready") || !d->textDocument()) {
            if (m_hasSnapshot.value(d->uid())) {
                m_store.remove(id);
                m_hasSnapshot.remove(d->uid());
                m_savedRevision.remove(d->uid());
            }
            continue;
        }
        if (m_savedRevision.value(d->uid(), -1) == d->revision() && m_hasSnapshot.value(d->uid()))
            continue;
        if (d->characterCount() > Document::kRecoveryLimit)
            continue;
        QJsonObject meta;
        meta.insert(QStringLiteral("path"), d->filePath());
        meta.insert(QStringLiteral("title"), d->fileName());
        meta.insert(QStringLiteral("encoding"), d->encoding());
        meta.insert(QStringLiteral("bom"), d->bom());
        meta.insert(QStringLiteral("eol"), d->lineEnding());
        meta.insert(QStringLiteral("language"), d->languageAutomatic() ? QString()
                                                  : (d->language().isEmpty() ? QStringLiteral("None") : d->language()));
        meta.insert(QStringLiteral("cursor"), d->viewState().position);
        meta.insert(QStringLiteral("savedAt"), QDateTime::currentDateTime().toString(Qt::ISODate));
        const FileIO::DiskState disk = d->diskState();
        meta.insert(QStringLiteral("diskExists"), disk.exists);
        meta.insert(QStringLiteral("diskSize"), disk.size);
        meta.insert(QStringLiteral("diskMtime"), disk.mtimeMs);
        meta.insert(QStringLiteral("diskInode"), QString::number(disk.inode));
        meta.insert(QStringLiteral("diskHash"), QString::fromLatin1(disk.hash.toHex()));
        // Gravação direta (alguns milissegundos): na ordem certa em relação a remove()
        if (m_store.write(id, meta, d->contentForRecovery())) {
            m_savedRevision.insert(d->uid(), d->revision());
            m_hasSnapshot.insert(d->uid(), true);
        }
    }
    // Documentos fechados
    const QList<int> uids = m_hasSnapshot.keys();
    for (int uid : uids) {
        if (!alive.contains(uid)) {
            m_store.remove(QStringLiteral("doc-%1").arg(uid));
            m_hasSnapshot.remove(uid);
            m_savedRevision.remove(uid);
        }
    }
}

void RecoveryManager::snapshotNow()
{
    tick();
}

void RecoveryManager::forget(Document *doc)
{
    if (m_hasSnapshot.value(doc->uid())) {
        m_store.remove(idFor(doc));
        m_hasSnapshot.remove(doc->uid());
        m_savedRevision.remove(doc->uid());
    }
}

void RecoveryManager::emergencySnapshot()
{
    if (!m_enabled)
        return;
    tick();
    m_keep = !m_hasSnapshot.isEmpty();
}

void RecoveryManager::shutdown()
{
    m_timer.stop();
    if (m_keep)
        return;                         // há cópias a recuperar na próxima vez
    m_store.endSession();
    m_started = false;
}

QVariantList RecoveryManager::pending() const
{
    QVariantList list;
    for (const RecoveryStore::Entry &e : m_pending) {
        QVariantMap m;
        m.insert(QStringLiteral("title"), e.meta.value(QStringLiteral("title")).toString());
        m.insert(QStringLiteral("path"), e.meta.value(QStringLiteral("path")).toString());
        m.insert(QStringLiteral("savedAt"), QDateTime::fromString(e.meta.value(QStringLiteral("savedAt")).toString(),
                                                                   Qt::ISODate));
        list.append(m);
    }
    return list;
}

void RecoveryManager::restorePending()
{
    DocumentManager *dm = DocumentManager::instance();
    QSet<QString> sessions;
    for (const RecoveryStore::Entry &e : std::as_const(m_pending)) {
        sessions.insert(e.sessionDir);
        const QString content = RecoveryStore::readContent(e);
        Document *doc = dm->createDetached();
        FileIO::DiskState disk;
        disk.exists = e.meta.value(QStringLiteral("diskExists")).toBool();
        disk.size = e.meta.value(QStringLiteral("diskSize")).toInteger();
        disk.mtimeMs = e.meta.value(QStringLiteral("diskMtime")).toInteger();
        disk.inode = e.meta.value(QStringLiteral("diskInode")).toString().toULongLong();
        disk.hash = QByteArray::fromHex(e.meta.value(QStringLiteral("diskHash")).toString().toLatin1());
        const QString path = e.meta.value(QStringLiteral("path")).toString();
        doc->restoreFromRecovery(path, e.meta.value(QStringLiteral("title")).toString(), content,
                                 e.meta.value(QStringLiteral("encoding")).toString(),
                                 e.meta.value(QStringLiteral("bom")).toBool(),
                                 e.meta.value(QStringLiteral("eol")).toString(),
                                 e.meta.value(QStringLiteral("language")).toString(), disk);
        Document::ViewState v;
        v.anchor = v.position = e.meta.value(QStringLiteral("cursor")).toInt();
        doc->setViewState(v);
        dm->adoptRecovered(doc);
    }
    for (const QString &s : std::as_const(sessions))
        RecoveryStore::discardSession(s);
    m_pending.clear();
    emit pendingChanged();
    tick();                             // as cópias passam para a sessão atual
}

void RecoveryManager::discardPending()
{
    QSet<QString> sessions;
    for (const RecoveryStore::Entry &e : std::as_const(m_pending))
        sessions.insert(e.sessionDir);
    for (const QString &s : std::as_const(sessions))
        RecoveryStore::discardSession(s);
    m_pending.clear();
    emit pendingChanged();
}

int RecoveryManager::clearData()
{
    const int n = m_store.clearAll();
    m_savedRevision.clear();
    m_hasSnapshot.clear();
    m_pending.clear();
    emit pendingChanged();
    return n;
}
