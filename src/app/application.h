// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include <QObject>
#include <QPointer>
#include <QQmlEngine>
#include <QStringList>
#include <QUrl>
#include <QVariantList>

#include <QQuickWindow>

// Integração do Textus com o sistema e utilidades para a interface. Exposto ao QML como o
// singleton "TextusApp".
class TextusApp : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    Q_PROPERTY(QString version READ version CONSTANT)
    Q_PROPERTY(QString qtVersion READ qtVersion CONSTANT)
    Q_PROPERTY(QString syntaxVersion READ syntaxVersion CONSTANT)
    Q_PROPERTY(QString homePath READ homePath CONSTANT)
    Q_PROPERTY(QString settingsFile READ settingsFile CONSTANT)

public:
    explicit TextusApp(QObject *parent);
    static TextusApp *create(QQmlEngine *qmlEngine, QJSEngine *jsEngine);
    static TextusApp *instance();

    void setEngine(QQmlEngine *engine) { m_engine = engine; }
    void setMainWindow(QQuickWindow *w) { m_window = w; }

    QString version() const;
    QString qtVersion() const;
    QString syntaxVersion() const;
    QString homePath() const;
    QString settingsFile() const;

    // Linguagens do destaque: as principais primeiro, depois todas por seção
    Q_INVOKABLE QVariantList languages() const;          // [{name, label, section, priority}]
    Q_INVOKABLE QVariantList encodings() const;          // [{name, label, priority}]
    Q_INVOKABLE QStringList monospaceFamilies() const;
    Q_INVOKABLE QString systemMonospaceFamily() const;

    Q_INVOKABLE QString urlToPath(const QUrl &url) const;
    Q_INVOKABLE QUrl pathToUrl(const QString &path) const;
    Q_INVOKABLE QUrl folderUrl(const QString &filePath) const;   // pasta de um arquivo (diálogos)
    Q_INVOKABLE QString displayPath(const QString &path) const;  // /home/ana/x -> ~/x
    Q_INVOKABLE bool fileExists(const QString &path) const;
    Q_INVOKABLE QString formatSize(qint64 bytes) const;

    Q_INVOKABLE void openSettings();                     // uma só janela de configurações
    Q_INVOKABLE void raiseMainWindow();
    // Torna o Textus o editor padrão de texto (só quando o usuário pede, nas configurações)
    Q_INVOKABLE bool setAsDefaultEditor();
    Q_INVOKABLE bool isDefaultEditor() const;
    Q_INVOKABLE int clearRecoveryData();

signals:
    void notify(const QString &message);                 // aviso para a janela principal

private:
    QQmlEngine *m_engine = nullptr;
    QPointer<QQuickWindow> m_window;
    QPointer<QQuickWindow> m_settingsWindow;
};
