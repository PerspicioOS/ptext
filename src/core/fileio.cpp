// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "fileio.h"

#include <QCoreApplication>
#include <QCryptographicHash>
#include <QDir>
#include <QFile>
#include <QFileInfo>
#include <QSaveFile>

#include <cerrno>
#include <sys/stat.h>

namespace FileIO {

namespace {
QString tr(const char *s) { return QCoreApplication::translate("FileIO", s); }
}

bool DiskState::sameAs(const DiskState &o) const
{
    if (exists != o.exists)
        return false;
    if (!exists)
        return true;
    if (!hash.isEmpty() && !o.hash.isEmpty())
        return hash == o.hash;
    return size == o.size && mtimeMs == o.mtimeMs && inode == o.inode;
}

QByteArray hashBytes(const QByteArray &data)
{
    return QCryptographicHash::hash(data, QCryptographicHash::Sha1);
}

DiskState stat(const QString &path, bool withHash)
{
    DiskState s;
    struct ::stat st;
    const QByteArray native = QFile::encodeName(path);
    if (::stat(native.constData(), &st) != 0 || !S_ISREG(st.st_mode))
        return s;
    s.exists = true;
    s.size = qint64(st.st_size);
    s.mtimeMs = qint64(st.st_mtim.tv_sec) * 1000 + st.st_mtim.tv_nsec / 1000000;
    s.inode = quint64(st.st_ino);
    if (withHash) {
        QFile f(path);
        if (f.open(QIODevice::ReadOnly)) {
            QCryptographicHash h(QCryptographicHash::Sha1);
            h.addData(&f);
            s.hash = h.result();
        }
    }
    return s;
}

QString errorMessage(Error e, const QString &path)
{
    const QString name = QFileInfo(path).fileName();
    switch (e) {
    case Error::None: return QString();
    case Error::NotFound: return tr("O arquivo «%1» não foi encontrado.").arg(name);
    case Error::IsDirectory: return tr("«%1» é uma pasta, não um arquivo.").arg(name);
    case Error::NotRegular: return tr("«%1» não é um arquivo comum (pode ser um dispositivo ou um canal do sistema).").arg(name);
    case Error::PermissionDenied: return tr("Sem permissão para abrir «%1».").arg(name);
    case Error::ReadFailed: return tr("Não foi possível ler «%1».").arg(name);
    case Error::ReadOnly: return tr("«%1» é somente leitura. Use «Salvar como…» para guardar uma cópia.").arg(name);
    case Error::WriteFailed: return tr("Não foi possível salvar «%1».").arg(name);
    case Error::NoSpace: return tr("Não há espaço livre no disco para salvar «%1».").arg(name);
    }
    return QString();
}

LoadResult load(const QString &path, const QString &forcedEncoding, qint64 maxBytes)
{
    LoadResult r;
    const QFileInfo fi(path);
    if (!fi.exists()) {
        r.error = Error::NotFound;
    } else if (fi.isDir()) {
        r.error = Error::IsDirectory;
    } else if (!fi.isFile()) {
        r.error = Error::NotRegular;
    } else if (!fi.isReadable()) {
        r.error = Error::PermissionDenied;
    }
    if (r.error != Error::None) {
        r.errorText = errorMessage(r.error, path);
        return r;
    }
    r.size = fi.size();
    r.writable = fi.isWritable();
    if (r.size > maxBytes) {
        r.tooLarge = true;
        r.disk = stat(path, false);
        return r;
    }
    QFile f(path);
    if (!f.open(QIODevice::ReadOnly)) {
        r.error = f.error() == QFileDevice::PermissionsError ? Error::PermissionDenied : Error::ReadFailed;
        r.errorText = errorMessage(r.error, path);
        return r;
    }
    const QByteArray bytes = f.readAll();
    if (f.error() != QFileDevice::NoError) {
        r.error = Error::ReadFailed;
        r.errorText = errorMessage(r.error, path);
        return r;
    }
    r.disk = stat(path, false);
    r.disk.hash = hashBytes(bytes);
    r.size = bytes.size();
    if (r.size > maxBytes) {             // cresceu entre o stat e a leitura
        r.tooLarge = true;
        return r;
    }

    Encoding::Decoded d = Encoding::decode(bytes, forcedEncoding);
    r.detection = d.detection;
    r.lossless = d.lossless;
    r.lines = Encoding::analyzeLineEndings(d.text);
    r.unsafeCharacters = Encoding::hasDocumentUnsafeCharacters(d.text);
    r.text = Encoding::normalizeToLF(d.text);
    return r;
}

QString writeTarget(const QString &path)
{
    QFileInfo fi(path);
    if (!fi.isSymLink())
        return fi.absoluteFilePath();
    const QString canonical = fi.canonicalFilePath();
    if (!canonical.isEmpty())
        return canonical;
    // Link quebrado: grava onde ele aponta (resolvendo cadeias de links, sem laços infinitos)
    QString target = fi.symLinkTarget();
    for (int i = 0; i < 16 && QFileInfo(target).isSymLink(); ++i)
        target = QFileInfo(target).symLinkTarget();
    return target.isEmpty() ? fi.absoluteFilePath() : target;
}

SaveResult save(const QString &path, const QByteArray &bytes)
{
    SaveResult r;
    const QString target = writeTarget(path);
    const QFileInfo fi(target);
    if (fi.exists()) {
        if (fi.isDir()) {
            r.error = Error::IsDirectory;
        } else if (!fi.isFile()) {
            r.error = Error::NotRegular;
        } else if (!fi.isWritable()) {
            r.error = Error::ReadOnly;
        }
        if (r.error != Error::None) {
            r.errorText = errorMessage(r.error, path);
            return r;
        }
    }

    QSaveFile f(target);
    // Pasta sem permissão de escrita mas arquivo gravável (raro): grava direto no arquivo
    f.setDirectWriteFallback(true);
    if (!f.open(QIODevice::WriteOnly)) {
        r.error = f.error() == QFileDevice::PermissionsError ? Error::PermissionDenied : Error::WriteFailed;
        r.errorText = errorMessage(r.error == Error::PermissionDenied ? Error::ReadOnly : r.error, path);
        if (r.error == Error::PermissionDenied)
            r.errorText = tr("Sem permissão para salvar em «%1».").arg(QDir::toNativeSeparators(fi.absolutePath()));
        return r;
    }
    errno = 0;
    const qint64 written = f.write(bytes);
    const int writeErrno = errno;
    if (written != bytes.size() || !f.commit()) {
        const int err = writeErrno ? writeErrno : errno;
        f.cancelWriting();
        r.error = err == ENOSPC || err == EDQUOT ? Error::NoSpace : Error::WriteFailed;
        r.errorText = errorMessage(r.error, path);
        if (r.error == Error::WriteFailed && !f.errorString().isEmpty())
            r.errorText += QLatin1Char('\n') + f.errorString();
        return r;
    }
    r.disk = stat(path, false);
    r.disk.hash = hashBytes(bytes);
    return r;
}

}   // namespace FileIO
