// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "application.h"

#include "document.h"
#include "recoverymanager.h"
#include "settings.h"

#include "core/encoding.h"

#include <QCoreApplication>
#include <QDir>
#include <QFileInfo>
#include <QFontDatabase>
#include <QLocale>
#include <QProcess>
#include <QQmlComponent>
#include <QQuickWindow>
#include <QSet>
#include <QStandardPaths>

#include <KSyntaxHighlighting/Definition>
#include <KSyntaxHighlighting/Repository>
#include <ksyntaxhighlighting_version.h>

#include <algorithm>

namespace {

TextusApp *g_instance = nullptr;

// Linguagens mais usadas, no topo da lista (nomes do KSyntaxHighlighting)
const char *const kPriorityLanguages[] = {
    "Python", "C", "C++", "JavaScript", "TypeScript", "HTML", "CSS", "JSON", "XML", "YAML", "TOML",
    "INI Files", "Bash", "Zsh", "SQL", "Markdown", "CMake", "QML", ".desktop", "systemd unit",
    "Fstab", "Apache Configuration", "Makefile", "Diff",
};

// Tipos de arquivo para "Tornar o Textus o editor padrão"
const char *const kDefaultMimeTypes[] = {
    "text/plain", "text/markdown", "text/x-python", "text/x-csrc", "text/x-chdr", "text/x-c++src",
    "text/x-c++hdr", "application/json", "application/xml", "text/xml", "application/x-yaml",
    "application/toml", "text/x-shellscript", "application/x-shellscript", "text/x-cmake",
    "text/css", "text/javascript", "application/javascript", "text/x-sql", "text/x-qml",
};

}   // namespace

TextusApp::TextusApp(QObject *parent)
    : QObject(parent)
{
    g_instance = this;
}

TextusApp *TextusApp::instance()
{
    return g_instance;
}

TextusApp *TextusApp::create(QQmlEngine *, QJSEngine *)
{
    QJSEngine::setObjectOwnership(g_instance, QJSEngine::CppOwnership);
    return g_instance;
}

QString TextusApp::version() const { return QCoreApplication::applicationVersion(); }
QString TextusApp::qtVersion() const { return QString::fromLatin1(qVersion()); }
QString TextusApp::syntaxVersion() const { return QStringLiteral(KSYNTAXHIGHLIGHTING_VERSION_STRING); }
QString TextusApp::homePath() const { return QDir::homePath(); }
QString TextusApp::settingsFile() const
{
    Settings *s = Settings::instance();
    return s ? displayPath(s->fileName()) : QString();
}

QVariantList TextusApp::languages() const
{
    KSyntaxHighlighting::Repository *repo = Document::repository();
    QVariantList list;
    QVariantMap plain;
    plain.insert(QStringLiteral("name"), QStringLiteral("None"));
    plain.insert(QStringLiteral("label"), QCoreApplication::translate("Document", "Texto simples"));
    plain.insert(QStringLiteral("section"), QString());
    plain.insert(QStringLiteral("priority"), true);
    list.append(plain);
    QSet<QString> used;
    for (const char *n : kPriorityLanguages) {
        const KSyntaxHighlighting::Definition d = repo->definitionForName(QString::fromLatin1(n));
        if (!d.isValid())
            continue;
        used.insert(d.name());
        QVariantMap m;
        m.insert(QStringLiteral("name"), d.name());
        m.insert(QStringLiteral("label"), d.translatedName());
        m.insert(QStringLiteral("section"), d.translatedSection());
        m.insert(QStringLiteral("priority"), true);
        list.append(m);
    }
    QList<KSyntaxHighlighting::Definition> defs = repo->definitions();
    std::sort(defs.begin(), defs.end(), [](const auto &a, const auto &b) {
        return a.translatedName().compare(b.translatedName(), Qt::CaseInsensitive) < 0;
    });
    for (const KSyntaxHighlighting::Definition &d : defs) {
        if (d.isHidden() || used.contains(d.name()))
            continue;
        QVariantMap m;
        m.insert(QStringLiteral("name"), d.name());
        m.insert(QStringLiteral("label"), d.translatedName());
        m.insert(QStringLiteral("section"), d.translatedSection());
        m.insert(QStringLiteral("priority"), false);
        list.append(m);
    }
    return list;
}

QVariantList TextusApp::encodings() const
{
    QVariantList list;
    const QStringList priority = Encoding::priorityEncodings();
    const QStringList all = Encoding::availableEncodings();
    for (const QString &e : all) {
        QVariantMap m;
        m.insert(QStringLiteral("name"), e);
        m.insert(QStringLiteral("label"), Encoding::displayName(e));
        m.insert(QStringLiteral("priority"), priority.contains(e));
        list.append(m);
    }
    return list;
}

QStringList TextusApp::monospaceFamilies() const
{
    QStringList out;
    const QStringList fams = QFontDatabase::families();
    for (const QString &f : fams)
        if (QFontDatabase::isFixedPitch(f) && !QFontDatabase::isPrivateFamily(f))
            out << f;
    return out;
}

QString TextusApp::systemMonospaceFamily() const
{
    return QFontDatabase::systemFont(QFontDatabase::FixedFont).family();
}

QString TextusApp::urlToPath(const QUrl &url) const
{
    return url.isLocalFile() ? url.toLocalFile() : url.toString();
}

QUrl TextusApp::pathToUrl(const QString &path) const
{
    return QUrl::fromLocalFile(path);
}

QUrl TextusApp::folderUrl(const QString &filePath) const
{
    if (filePath.isEmpty())
        return QUrl::fromLocalFile(QStandardPaths::writableLocation(QStandardPaths::DocumentsLocation));
    return QUrl::fromLocalFile(QFileInfo(filePath).absolutePath());
}

QString TextusApp::displayPath(const QString &path) const
{
    const QString home = QDir::homePath();
    if (path == home)
        return QStringLiteral("~");
    if (path.startsWith(home + QLatin1Char('/')))
        return QStringLiteral("~/") + path.mid(home.size() + 1);
    return path;
}

bool TextusApp::fileExists(const QString &path) const
{
    return QFileInfo::exists(path);
}

QString TextusApp::formatSize(qint64 bytes) const
{
    return QLocale().formattedDataSize(bytes, 1, QLocale::DataSizeTraditionalFormat);
}

void TextusApp::raiseMainWindow()
{
    if (!m_window)
        return;
    if (m_window->visibility() == QWindow::Minimized)
        m_window->showNormal();
    m_window->raise();
    m_window->requestActivate();
}

void TextusApp::openSettings()
{
    if (m_settingsWindow) {
        m_settingsWindow->show();
        m_settingsWindow->raise();
        m_settingsWindow->requestActivate();
        return;
    }
    if (!m_engine)
        return;
    QQmlComponent component(m_engine, QStringLiteral("Textus"), QStringLiteral("SettingsWindow"));
    auto *window = qobject_cast<QQuickWindow *>(component.create());
    if (!window) {
        qWarning().noquote() << component.errorString();
        return;
    }
    QJSEngine::setObjectOwnership(window, QJSEngine::CppOwnership);
    m_settingsWindow = window;
    // Fechar a janela de configurações libera a memória dela
    connect(window, &QQuickWindow::visibleChanged, window, [window] {
        if (!window->isVisible())
            window->deleteLater();
    });
    window->show();
    window->requestActivate();
}

bool TextusApp::setAsDefaultEditor()
{
    const QString xdgMime = QStandardPaths::findExecutable(QStringLiteral("xdg-mime"));
    if (xdgMime.isEmpty())
        return false;
    QStringList args{QStringLiteral("default"), QStringLiteral("textus.desktop")};
    for (const char *m : kDefaultMimeTypes)
        args << QString::fromLatin1(m);
    // Sem shell: os argumentos vão direto para o programa
    return QProcess::execute(xdgMime, args) == 0;
}

bool TextusApp::isDefaultEditor() const
{
    const QString xdgMime = QStandardPaths::findExecutable(QStringLiteral("xdg-mime"));
    if (xdgMime.isEmpty())
        return false;
    QProcess p;
    p.start(xdgMime, {QStringLiteral("query"), QStringLiteral("default"), QStringLiteral("text/plain")});
    if (!p.waitForFinished(2000))
        return false;
    return p.readAllStandardOutput().trimmed() == "textus.desktop";
}

int TextusApp::clearRecoveryData()
{
    RecoveryManager *r = RecoveryManager::instance();
    return r ? r->clearData() : 0;
}
