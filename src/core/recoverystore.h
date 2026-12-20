// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include <QJsonObject>
#include <QList>
#include <QString>

// Cópias de recuperação dos documentos não salvos.
//
// Ficam em $XDG_STATE_HOME/textus/recovery (normalmente ~/.local/state/textus/recovery), numa
// pasta por sessão do Textus, só com permissão do próprio usuário (pasta 0700, arquivos 0600).
// O arquivo original nunca é tocado. Quando o Textus fecha normalmente, a pasta da sessão é
// apagada; se ela continuar lá na próxima abertura (e o processo dono não existir mais), houve
// uma falha, e os documentos podem ser recuperados.
class RecoveryStore
{
public:
    struct Entry {
        QString sessionDir;
        QString id;
        QJsonObject meta;       // path, title, encoding, bom, eol, language, cursor, savedAt, disk…
        QString contentPath;
    };

    explicit RecoveryStore(const QString &root = defaultRoot());

    static QString defaultRoot();
    QString root() const { return m_root; }
    QString sessionDir() const { return m_session; }

    bool beginSession();                // cria a pasta desta sessão com o arquivo de trava
    void endSession();                  // fechamento normal: apaga a pasta da sessão

    bool write(const QString &id, const QJsonObject &meta, const QString &content);
    void remove(const QString &id);

    // Sessões que terminaram sem fechar (o processo não existe mais)
    QList<Entry> orphans() const;
    static QString readContent(const Entry &entry);
    static void discardSession(const QString &sessionDir);
    // Apaga tudo (menos a sessão atual)
    int clearAll();
    qint64 diskUsage() const;

    // Para testes: identidade do processo gravada na trava
    static QJsonObject processIdentity(qint64 pid);
    static bool isAlive(const QJsonObject &lock);

private:
    QString m_root;
    QString m_session;
};
