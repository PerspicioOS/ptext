// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "legacymigration.h"

#include "core/recoverystore.h"

#include <QDateTime>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QJsonDocument>
#include <QJsonObject>
#include <QSaveFile>
#include <QStandardPaths>

namespace {

constexpr char kOldDesktopId[] = "textus.desktop";
constexpr char kNewDesktopId[] = "ptext.desktop";

void updateMimeappsList(const QString &path)
{
    QFile in(path);
    if (!in.open(QIODevice::ReadOnly))
        return;
    const QByteArray original = in.readAll();
    in.close();
    if (!original.contains(kOldDesktopId))
        return;

    QByteArrayList lines = original.split('\n');
    for (QByteArray &line : lines) {
        const qsizetype eq = line.indexOf('=');
        if (eq < 0 || line.startsWith('#') || !line.contains(kOldDesktopId))
            continue;
        QByteArrayList out;
        for (const QByteArray &id : line.mid(eq + 1).split(';')) {
            const QByteArray t = id.trimmed();
            const QByteArray n = t == kOldDesktopId ? QByteArray(kNewDesktopId) : id;
            if (n.trimmed() != kNewDesktopId || !out.contains(n))
                out << n;                   // o novo aparece uma vez só, na posição mais alta
        }
        line = line.left(eq + 1) + out.join(';');
    }
    const QByteArray updated = lines.join('\n');
    if (updated == original)
        return;
    QSaveFile f(path);                      // gravação atômica: ou troca tudo, ou nada
    if (!f.open(QIODevice::WriteOnly) || f.write(updated) != updated.size() || !f.commit())
        qWarning("PText: não foi possível atualizar %s", qPrintable(path));
}

constexpr auto kOwnerOnlyDir = QFileDevice::ReadOwner | QFileDevice::WriteOwner | QFileDevice::ExeOwner;

// Copia para um nome temporário e só então dá o nome final (que nunca é sobrescrito)
bool copyFile(const QString &from, const QString &to)
{
    if (!QFile::exists(from) || QFile::exists(to))
        return true;
    if (!QDir().mkpath(QFileInfo(to).absolutePath()))
        return false;
    const QString tmp = to + QStringLiteral(".migrando");
    QFile::remove(tmp);
    if (!QFile::copy(from, tmp))
        return false;
    QFile f(tmp);
    if (f.open(QIODevice::ReadWrite))
        f.setFileTime(QFileInfo(from).lastModified(), QFileDevice::FileModificationTime);
    f.close();
    return QFile::rename(tmp, to) || QFile::exists(to);
}

bool copySession(const QString &from, const QString &to)
{
    if (QFile::exists(to))
        return true;
    const QString tmp = QFileInfo(to).absolutePath() + QStringLiteral("/.migrando-") + QFileInfo(to).fileName();
    QDir(tmp).removeRecursively();
    if (!QDir().mkpath(tmp) || !QFile::setPermissions(tmp, kOwnerOnlyDir))
        return false;
    for (const QString &name : QDir(from).entryList(QDir::Files))
        if (!copyFile(from + QLatin1Char('/') + name, tmp + QLatin1Char('/') + name))
            return false;
    return QDir().rename(tmp, to);
}

}   // namespace

namespace LegacyMigration {

void fileAssociations()
{
    const QStringList dirs{
        QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation),
        QStandardPaths::writableLocation(QStandardPaths::GenericDataLocation) + QStringLiteral("/applications"),
    };
    for (const QString &dir : dirs)
        for (const QString &name : QDir(dir).entryList({QStringLiteral("*mimeapps.list")}, QDir::Files))
            updateMimeappsList(dir + QLatin1Char('/') + name);
}

void userData()
{
    const QString newState = QFileInfo(RecoveryStore::defaultRoot()).absolutePath();
    const QString oldState = QFileInfo(newState).absolutePath() + QStringLiteral("/textus");
    const QString config = QStandardPaths::writableLocation(QStandardPaths::GenericConfigLocation)
                           + QStringLiteral("/Perspicio/");
    const QString oldConfig = config + QStringLiteral("Textus.conf");
    if (!QFile::exists(oldState) && !QFile::exists(oldConfig))
        return;

    // O que já foi copiado: assim, apagar ou recuperar um documento no PText não o traz de volta
    QFile marker(newState + QStringLiteral("/migrated-from-textus"));
    const bool firstTime = !marker.exists();
    QByteArrayList done;
    if (marker.open(QIODevice::ReadOnly))
        done = marker.readAll().split('\n');
    marker.close();

    if (!QDir().mkpath(newState))
        return;
    QFile::setPermissions(newState, kOwnerOnlyDir);
    if (firstTime) {
        const bool ok = copyFile(oldConfig, config + QStringLiteral("PText.conf"))
                        && copyFile(oldState + QStringLiteral("/history.ini"), newState + QStringLiteral("/history.ini"));
        if (!ok)
            qWarning("PText: não foi possível copiar todos os dados do Textus; os originais continuam em %s e %s",
                     qPrintable(oldConfig), qPrintable(oldState));
    }

    // Cópias de recuperação, por sessão. A de um Textus ainda aberto fica para depois que ele fechar.
    const QString newRecovery = RecoveryStore::defaultRoot();
    const QDir oldRecovery(oldState + QStringLiteral("/recovery"));
    QByteArrayList added;
    for (const QString &session : oldRecovery.entryList(QDir::Dirs | QDir::NoDotAndDotDot)) {
        if (done.contains(session.toUtf8()))
            continue;
        const QString from = oldRecovery.filePath(session);
        QFile lock(from + QStringLiteral("/session.lock"));
        if (lock.open(QIODevice::ReadOnly)
            && RecoveryStore::isAlive(QJsonDocument::fromJson(lock.readAll()).object()))
            continue;
        if (!QDir().mkpath(newRecovery) || !QFile::setPermissions(newRecovery, kOwnerOnlyDir)
            || !copySession(from, newRecovery + QLatin1Char('/') + session)) {
            qWarning("PText: cópia de recuperação do Textus não migrada; o original continua em %s", qPrintable(from));
            continue;
        }
        added << session.toUtf8();
    }

    if ((firstTime || !added.isEmpty()) && marker.open(QIODevice::WriteOnly | QIODevice::Append)) {
        for (const QByteArray &s : std::as_const(added))
            marker.write(s + '\n');
    }
}

}   // namespace LegacyMigration
