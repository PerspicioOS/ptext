// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "recoverystore.h"

#include <QCoreApplication>
#include <QDateTime>
#include <QDir>
#include <QDirIterator>
#include <QFile>
#include <QJsonDocument>
#include <QSaveFile>
#include <QUuid>

#include <sys/stat.h>
#include <unistd.h>

namespace {

constexpr auto kOwnerOnlyFile = QFileDevice::ReadOwner | QFileDevice::WriteOwner;
constexpr auto kOwnerOnlyDir = QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner;

QByteArray readSmall(const QString &path)
{
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly))
        return QByteArray();
    return f.read(65536);
}

// Hora de início do processo (campo 22 de /proc/<pid>/stat): distingue um processo novo que
// por acaso recebeu o mesmo número.
QByteArray startTime(qint64 pid)
{
    const QByteArray stat = readSmall(QStringLiteral("/proc/%1/stat").arg(pid));
    const int close = stat.lastIndexOf(')');
    if (close < 0)
        return QByteArray();
    const QList<QByteArray> fields = stat.mid(close + 2).split(' ');
    // Depois do ")": campo 3 é o índice 0, então o 22 é o índice 19
    return fields.size() > 19 ? fields.at(19) : QByteArray();
}

bool makePrivateDir(const QString &path)
{
    if (!QDir().mkpath(path))
        return false;
    return QFile::setPermissions(path, kOwnerOnlyDir);
}

bool writePrivate(const QString &path, const QByteArray &data)
{
    QSaveFile f(path);
    if (!f.open(QIODevice::WriteOnly))
        return false;
    f.setPermissions(kOwnerOnlyFile);
    if (f.write(data) != data.size())
        return false;
    return f.commit() && QFile::setPermissions(path, kOwnerOnlyFile);
}

}   // namespace

RecoveryStore::RecoveryStore(const QString &root)
    : m_root(root)
{
}

QString RecoveryStore::defaultRoot()
{
    QString state = qEnvironmentVariable("XDG_STATE_HOME");
    if (state.isEmpty() || !QDir::isAbsolutePath(state))
        state = QDir::homePath() + QStringLiteral("/.local/state");
    return state + QStringLiteral("/textus/recovery");
}

QJsonObject RecoveryStore::processIdentity(qint64 pid)
{
    QJsonObject o;
    o.insert(QStringLiteral("pid"), pid);
    o.insert(QStringLiteral("start"), QString::fromLatin1(startTime(pid)));
    o.insert(QStringLiteral("boot"), QString::fromLatin1(readSmall(QStringLiteral("/proc/sys/kernel/random/boot_id")).trimmed()));
    return o;
}

bool RecoveryStore::isAlive(const QJsonObject &lock)
{
    const qint64 pid = lock.value(QStringLiteral("pid")).toInteger();
    if (pid <= 0)
        return false;
    const QString boot = QString::fromLatin1(readSmall(QStringLiteral("/proc/sys/kernel/random/boot_id")).trimmed());
    if (lock.value(QStringLiteral("boot")).toString() != boot)
        return false;                       // o computador foi reiniciado
    const QByteArray st = startTime(pid);
    return !st.isEmpty() && QString::fromLatin1(st) == lock.value(QStringLiteral("start")).toString();
}

bool RecoveryStore::beginSession()
{
    if (!makePrivateDir(m_root))
        return false;
    // A pasta "textus" acima também só para o usuário
    QFile::setPermissions(QFileInfo(m_root).absolutePath(), kOwnerOnlyDir);
    const QString id = QUuid::createUuid().toString(QUuid::WithoutBraces);
    m_session = m_root + QLatin1Char('/') + id;
    if (!makePrivateDir(m_session)) {
        m_session.clear();
        return false;
    }
    QJsonObject lock = processIdentity(QCoreApplication::applicationPid());
    lock.insert(QStringLiteral("started"), QDateTime::currentDateTimeUtc().toString(Qt::ISODate));
    return writePrivate(m_session + QStringLiteral("/session.lock"), QJsonDocument(lock).toJson());
}

void RecoveryStore::endSession()
{
    if (!m_session.isEmpty())
        QDir(m_session).removeRecursively();
    m_session.clear();
}

bool RecoveryStore::write(const QString &id, const QJsonObject &meta, const QString &content)
{
    if (m_session.isEmpty())
        return false;
    // Conteúdo primeiro: os metadados só existem se o conteúdo estiver completo
    if (!writePrivate(m_session + QLatin1Char('/') + id + QStringLiteral(".txt"), content.toUtf8()))
        return false;
    return writePrivate(m_session + QLatin1Char('/') + id + QStringLiteral(".json"), QJsonDocument(meta).toJson());
}

void RecoveryStore::remove(const QString &id)
{
    if (m_session.isEmpty())
        return;
    QFile::remove(m_session + QLatin1Char('/') + id + QStringLiteral(".json"));
    QFile::remove(m_session + QLatin1Char('/') + id + QStringLiteral(".txt"));
}

QList<RecoveryStore::Entry> RecoveryStore::orphans() const
{
    QList<Entry> out;
    const QDir root(m_root);
    const QStringList sessions = root.entryList(QDir::Dirs | QDir::NoDotAndDotDot, QDir::Time);
    for (const QString &s : sessions) {
        const QString dir = root.filePath(s);
        if (dir == m_session)
            continue;
        const QJsonObject lock = QJsonDocument::fromJson(readSmall(dir + QStringLiteral("/session.lock"))).object();
        if (isAlive(lock))
            continue;                       // outro Textus aberto agora
        const QStringList metas = QDir(dir).entryList({QStringLiteral("*.json")}, QDir::Files, QDir::Time);
        bool any = false;
        for (const QString &m : metas) {
            Entry e;
            e.sessionDir = dir;
            e.id = m.chopped(5);
            e.contentPath = dir + QLatin1Char('/') + e.id + QStringLiteral(".txt");
            QFile mf(dir + QLatin1Char('/') + m);
            if (!mf.open(QIODevice::ReadOnly) || !QFile::exists(e.contentPath))
                continue;
            e.meta = QJsonDocument::fromJson(mf.readAll()).object();
            if (e.meta.isEmpty())
                continue;
            out.append(e);
            any = true;
        }
        if (!any)
            discardSession(dir);            // sessão vazia que sobrou: limpa
    }
    return out;
}

QString RecoveryStore::readContent(const Entry &entry)
{
    QFile f(entry.contentPath);
    if (!f.open(QIODevice::ReadOnly))
        return QString();
    return QString::fromUtf8(f.readAll());
}

void RecoveryStore::discardSession(const QString &sessionDir)
{
    QDir(sessionDir).removeRecursively();
}

int RecoveryStore::clearAll()
{
    int n = 0;
    const QDir root(m_root);
    const QStringList sessions = root.entryList(QDir::Dirs | QDir::NoDotAndDotDot);
    for (const QString &s : sessions) {
        const QString dir = root.filePath(s);
        if (dir == m_session)
            continue;
        const QJsonObject lock = QJsonDocument::fromJson(readSmall(dir + QStringLiteral("/session.lock"))).object();
        if (isAlive(lock))
            continue;
        QDir(dir).removeRecursively();
        ++n;
    }
    // Da sessão atual, só as cópias (a trava fica)
    if (!m_session.isEmpty()) {
        const QStringList files = QDir(m_session).entryList({QStringLiteral("*.json"), QStringLiteral("*.txt")}, QDir::Files);
        for (const QString &f : files)
            QFile::remove(m_session + QLatin1Char('/') + f);
    }
    return n;
}

qint64 RecoveryStore::diskUsage() const
{
    qint64 total = 0;
    QDirIterator it(m_root, QDir::Files, QDirIterator::Subdirectories);
    while (it.hasNext()) {
        it.next();
        total += it.fileInfo().size();
    }
    return total;
}
