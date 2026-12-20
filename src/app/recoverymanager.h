// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include "core/recoverystore.h"

#include <QHash>
#include <QObject>
#include <QPointer>
#include <QQmlEngine>
#include <QTimer>
#include <QVariantList>

class Document;

// Recuperação automática: de tempos em tempos (30 s por padrão) guarda uma cópia de cada
// documento com alterações não salvas. Não é salvamento automático: o arquivo original nunca é
// tocado. Exposto ao QML como o singleton "Recovery".
class RecoveryManager : public QObject
{
    Q_OBJECT
    QML_NAMED_ELEMENT(Recovery)
    QML_SINGLETON

    Q_PROPERTY(QVariantList pending READ pending NOTIFY pendingChanged)   // de uma falha anterior
    Q_PROPERTY(QString location READ location CONSTANT)

public:
    explicit RecoveryManager(QObject *parent);
    static RecoveryManager *instance();
    static RecoveryManager *create(QQmlEngine *, QJSEngine *);

    void start();                       // começa a sessão e procura sobras de falhas
    void shutdown();                    // fechamento normal: apaga as cópias desta sessão
    // Encerrado pelo sistema (SIGTERM ao desligar, SIGHUP): copia na hora o que não foi salvo
    // e mantém as cópias para a próxima abertura
    void emergencySnapshot();

    QVariantList pending() const;
    QString location() const { return m_store.root(); }

    Q_INVOKABLE void restorePending();  // abre as cópias encontradas como abas
    Q_INVOKABLE void discardPending();
    Q_INVOKABLE int clearData();        // "Limpar dados de recuperação"
    Q_INVOKABLE void snapshotNow();

    void forget(Document *doc);

signals:
    void pendingChanged();

private:
    void applySettings();
    void tick();
    QString idFor(Document *doc) const;

    RecoveryStore m_store;
    QTimer m_timer;
    bool m_started = false;
    bool m_enabled = false;
    bool m_keep = false;
    QList<RecoveryStore::Entry> m_pending;
    QHash<int, int> m_savedRevision;    // uid -> revisão já copiada
    QHash<int, bool> m_hasSnapshot;
};
