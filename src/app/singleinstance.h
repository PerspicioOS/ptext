// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include <QObject>
#include <QStringList>

class QLocalServer;
class QLocalSocket;

// Uma só janela do PText por usuário: "ptext arquivo.txt" com o PText já aberto manda o
// arquivo para a janela existente (nova aba) em vez de abrir outro programa.
//
// A conversa é por um soquete local em $XDG_RUNTIME_DIR (só o próprio usuário tem acesso).
// Só caminhos de arquivo passam por ele, como texto (JSON); nada é executado.
class SingleInstance : public QObject
{
    Q_OBJECT

public:
    explicit SingleInstance(QObject *parent = nullptr);
    ~SingleInstance() override;

    static QString socketPath();

    // Cliente: entrega os arquivos a um PText aberto. Devolve false se não houver nenhum.
    // Com "wait", só volta quando as abas forem fechadas (para git, sudoedit, crontab -e…).
    static bool sendToRunning(const QStringList &files, bool wait, int line = 0);

    // Servidor: passa a receber pedidos
    bool listen();

signals:
    // "reply" deve ser chamado quando as abas pedidas fecharem (só se wait for true)
    void filesRequested(const QStringList &files, bool wait, int line, QLocalSocket *socket);

private:
    void onConnection();
    QLocalServer *m_server = nullptr;
};
