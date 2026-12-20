// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include "encoding.h"

#include <QByteArray>
#include <QString>

// Leitura e gravação de arquivos. Sem interface; usado em threads de trabalho.
namespace FileIO {

// Retrato do arquivo no disco, para perceber mudanças feitas por outros programas
struct DiskState {
    bool exists = false;
    qint64 size = -1;
    qint64 mtimeMs = 0;
    quint64 inode = 0;
    QByteArray hash;            // SHA-1 do conteúdo (só quando pedido)

    // Mesmo arquivo e mesmo conteúdo? Se os dois têm hash, decide pelo hash.
    bool sameAs(const DiskState &o) const;
};

DiskState stat(const QString &path, bool withHash = false);
QByteArray hashBytes(const QByteArray &data);

enum class Error { None, NotFound, IsDirectory, NotRegular, PermissionDenied, ReadFailed,
                   ReadOnly, WriteFailed, NoSpace };

struct LoadResult {
    Error error = Error::None;
    QString errorText;              // em português, para mostrar ao usuário
    bool tooLarge = false;          // maior que o limite pedido: nada foi lido
    qint64 size = 0;
    QString text;                   // finais de linha já convertidos para LF
    Encoding::Detection detection;
    Encoding::LineInfo lines;
    bool lossless = true;           // decodificação exata (ver Encoding::decode)
    bool unsafeCharacters = false;  // U+2029 e afins (o editor mudaria o texto ao salvar)
    bool writable = true;
    DiskState disk;
};

// Lê e decodifica. "forcedEncoding" vazio = detectar. Arquivos maiores que maxBytes não são lidos.
LoadResult load(const QString &path, const QString &forcedEncoding, qint64 maxBytes);

struct SaveResult {
    Error error = Error::None;
    QString errorText;
    DiskState disk;                 // como ficou no disco (com hash)
};

// Grava de forma atômica (QSaveFile: arquivo temporário + renomeação, com fsync). Segue links
// simbólicos: grava no destino e o link continua sendo link. Preserva as permissões.
SaveResult save(const QString &path, const QByteArray &bytes);

// O caminho final de gravação (resolve links simbólicos, inclusive quebrados)
QString writeTarget(const QString &path);

QString errorMessage(Error e, const QString &path);

}   // namespace FileIO
