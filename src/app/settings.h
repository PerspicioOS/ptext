// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include <QObject>
#include <QQmlEngine>
#include <QSettings>
#include <QString>

// Preferências do Textus, guardadas em ~/.config/Perspicio/Textus.conf ($XDG_CONFIG_HOME
// respeitado), fora da pasta do programa: sobrevivem a atualizações e à desinstalação.
// Histórico (arquivos recentes, sessão) fica separado, em ~/.local/state/textus.
class Settings : public QObject
{
    Q_OBJECT
    QML_ELEMENT
    QML_SINGLETON

    // Aparência
    Q_PROPERTY(QString theme READ theme WRITE setTheme NOTIFY changed)                  // system, light, dark
    Q_PROPERTY(int opacity READ opacity WRITE setOpacity NOTIFY changed)               // 74..100 (%)
    Q_PROPERTY(bool blur READ blur WRITE setBlur NOTIFY changed)
    Q_PROPERTY(QString fontFamily READ fontFamily WRITE setFontFamily NOTIFY changed)   // vazio = fonte fixa do sistema
    Q_PROPERTY(qreal fontSize READ fontSize WRITE setFontSize NOTIFY changed)
    Q_PROPERTY(qreal defaultFontSize READ defaultFontSize CONSTANT)
    Q_PROPERTY(int lineSpacing READ lineSpacing WRITE setLineSpacing NOTIFY changed)   // 100..200 (%)

    // Editor
    Q_PROPERTY(bool lineNumbers READ lineNumbers WRITE setLineNumbers NOTIFY changed)
    Q_PROPERTY(bool wordWrap READ wordWrap WRITE setWordWrap NOTIFY changed)
    Q_PROPERTY(bool highlightCurrentLine READ highlightCurrentLine WRITE setHighlightCurrentLine NOTIFY changed)
    Q_PROPERTY(bool syntaxHighlighting READ syntaxHighlighting WRITE setSyntaxHighlighting NOTIFY changed)
    Q_PROPERTY(bool autoIndent READ autoIndent WRITE setAutoIndent NOTIFY changed)
    Q_PROPERTY(int tabWidth READ tabWidth WRITE setTabWidth NOTIFY changed)
    Q_PROPERTY(bool insertSpaces READ insertSpaces WRITE setInsertSpaces NOTIFY changed)
    Q_PROPERTY(bool showWhitespace READ showWhitespace WRITE setShowWhitespace NOTIFY changed)

    // Comportamento
    Q_PROPERTY(QString defaultEncoding READ defaultEncoding WRITE setDefaultEncoding NOTIFY changed)
    Q_PROPERTY(QString defaultLineEnding READ defaultLineEnding WRITE setDefaultLineEnding NOTIFY changed)   // LF, CRLF, CR
    Q_PROPERTY(bool restoreSession READ restoreSession WRITE setRestoreSession NOTIFY changed)
    Q_PROPERTY(bool recovery READ recovery WRITE setRecovery NOTIFY changed)
    Q_PROPERTY(int recoveryInterval READ recoveryInterval WRITE setRecoveryInterval NOTIFY changed)   // segundos
    Q_PROPERTY(int recentLimit READ recentLimit WRITE setRecentLimit NOTIFY changed)   // 0 = não guardar

public:
    explicit Settings(QObject *parent = nullptr);
    // Para testes: arquivo de configuração explícito
    explicit Settings(const QString &file, QObject *parent = nullptr);

    static Settings *instance();
    static Settings *create(QQmlEngine *, QJSEngine *);

    QString theme() const;
    void setTheme(const QString &v);
    int opacity() const;
    void setOpacity(int v);
    bool blur() const;
    void setBlur(bool v);
    QString fontFamily() const;
    void setFontFamily(const QString &v);
    qreal fontSize() const;
    void setFontSize(qreal v);
    qreal defaultFontSize() const;
    int lineSpacing() const;
    void setLineSpacing(int v);

    bool lineNumbers() const;
    void setLineNumbers(bool v);
    bool wordWrap() const;
    void setWordWrap(bool v);
    bool highlightCurrentLine() const;
    void setHighlightCurrentLine(bool v);
    bool syntaxHighlighting() const;
    void setSyntaxHighlighting(bool v);
    bool autoIndent() const;
    void setAutoIndent(bool v);
    int tabWidth() const;
    void setTabWidth(int v);
    bool insertSpaces() const;
    void setInsertSpaces(bool v);
    bool showWhitespace() const;
    void setShowWhitespace(bool v);

    QString defaultEncoding() const;
    void setDefaultEncoding(const QString &v);
    QString defaultLineEnding() const;
    void setDefaultLineEnding(const QString &v);
    bool restoreSession() const;
    void setRestoreSession(bool v);
    bool recovery() const;
    void setRecovery(bool v);
    int recoveryInterval() const;
    void setRecoveryInterval(int v);
    int recentLimit() const;
    void setRecentLimit(int v);

    QString fileName() const { return m_s.fileName(); }

    static constexpr int kMinOpacity = 74;      // PHIG: o vidro nunca abaixo de 74%
    static constexpr qreal kMinFontSize = 6;
    static constexpr qreal kMaxFontSize = 48;

signals:
    void changed();

private:
    void set(const char *key, const QVariant &value);
    QSettings m_s;
};
