// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "settings.h"

#include "core/encoding.h"

#include <QFontDatabase>

namespace {

Settings *g_instance = nullptr;

QString pick(const QString &v, std::initializer_list<const char *> allowed, const char *fallback)
{
    for (const char *a : allowed)
        if (v == QLatin1String(a))
            return v;
    return QString::fromLatin1(fallback);
}

}   // namespace

Settings::Settings(QObject *parent)
    : QObject(parent)
    , m_s(QStringLiteral("Perspicio"), QStringLiteral("Textus"))
{
    if (!g_instance)
        g_instance = this;
}

Settings::Settings(const QString &file, QObject *parent)
    : QObject(parent)
    , m_s(file, QSettings::IniFormat)
{
}

Settings *Settings::instance()
{
    return g_instance;
}

Settings *Settings::create(QQmlEngine *, QJSEngine *)
{
    if (!g_instance)
        g_instance = new Settings;
    QJSEngine::setObjectOwnership(g_instance, QJSEngine::CppOwnership);
    return g_instance;
}

void Settings::set(const char *key, const QVariant &value)
{
    const QString k = QString::fromLatin1(key);
    if (m_s.value(k) == value)
        return;
    m_s.setValue(k, value);
    emit changed();
}

// ---------- Aparência ----------

QString Settings::theme() const
{
    return pick(m_s.value(QStringLiteral("appearance/theme")).toString(), {"system", "light", "dark"}, "system");
}
void Settings::setTheme(const QString &v) { set("appearance/theme", pick(v, {"system", "light", "dark"}, "system")); }

int Settings::opacity() const
{
    return qBound(kMinOpacity, m_s.value(QStringLiteral("appearance/opacity"), 86).toInt(), 100);
}
void Settings::setOpacity(int v) { set("appearance/opacity", qBound(kMinOpacity, v, 100)); }

bool Settings::blur() const { return m_s.value(QStringLiteral("appearance/blur"), true).toBool(); }
void Settings::setBlur(bool v) { set("appearance/blur", v); }

QString Settings::fontFamily() const { return m_s.value(QStringLiteral("appearance/fontFamily")).toString(); }
void Settings::setFontFamily(const QString &v) { set("appearance/fontFamily", v.trimmed()); }

qreal Settings::defaultFontSize() const
{
    const QFont f = QFontDatabase::systemFont(QFontDatabase::FixedFont);
    return f.pointSizeF() > 0 ? f.pointSizeF() : 10.0;
}

qreal Settings::fontSize() const
{
    return qBound(kMinFontSize, m_s.value(QStringLiteral("appearance/fontSize"), defaultFontSize()).toReal(), kMaxFontSize);
}
void Settings::setFontSize(qreal v) { set("appearance/fontSize", qBound(kMinFontSize, qRound(v * 2) / 2.0, kMaxFontSize)); }

int Settings::lineSpacing() const
{
    return qBound(100, m_s.value(QStringLiteral("appearance/lineSpacing"), 100).toInt(), 200);
}
void Settings::setLineSpacing(int v) { set("appearance/lineSpacing", qBound(100, v, 200)); }

// ---------- Editor ----------

bool Settings::lineNumbers() const { return m_s.value(QStringLiteral("editor/lineNumbers"), true).toBool(); }
void Settings::setLineNumbers(bool v) { set("editor/lineNumbers", v); }

bool Settings::wordWrap() const { return m_s.value(QStringLiteral("editor/wordWrap"), true).toBool(); }
void Settings::setWordWrap(bool v) { set("editor/wordWrap", v); }

bool Settings::highlightCurrentLine() const { return m_s.value(QStringLiteral("editor/highlightCurrentLine"), true).toBool(); }
void Settings::setHighlightCurrentLine(bool v) { set("editor/highlightCurrentLine", v); }

bool Settings::syntaxHighlighting() const { return m_s.value(QStringLiteral("editor/syntaxHighlighting"), true).toBool(); }
void Settings::setSyntaxHighlighting(bool v) { set("editor/syntaxHighlighting", v); }

bool Settings::autoIndent() const { return m_s.value(QStringLiteral("editor/autoIndent"), true).toBool(); }
void Settings::setAutoIndent(bool v) { set("editor/autoIndent", v); }

int Settings::tabWidth() const { return qBound(1, m_s.value(QStringLiteral("editor/tabWidth"), 4).toInt(), 16); }
void Settings::setTabWidth(int v) { set("editor/tabWidth", qBound(1, v, 16)); }

bool Settings::insertSpaces() const { return m_s.value(QStringLiteral("editor/insertSpaces"), true).toBool(); }
void Settings::setInsertSpaces(bool v) { set("editor/insertSpaces", v); }

bool Settings::showWhitespace() const { return m_s.value(QStringLiteral("editor/showWhitespace"), false).toBool(); }
void Settings::setShowWhitespace(bool v) { set("editor/showWhitespace", v); }

// ---------- Comportamento ----------

QString Settings::defaultEncoding() const
{
    const QString v = Encoding::canonicalName(m_s.value(QStringLiteral("behavior/defaultEncoding"),
                                                       QString::fromLatin1(Encoding::Utf8)).toString());
    return Encoding::isSupported(v) ? v : QString::fromLatin1(Encoding::Utf8);
}
void Settings::setDefaultEncoding(const QString &v)
{
    const QString c = Encoding::canonicalName(v);
    set("behavior/defaultEncoding", Encoding::isSupported(c) ? c : QString::fromLatin1(Encoding::Utf8));
}

QString Settings::defaultLineEnding() const
{
    return pick(m_s.value(QStringLiteral("behavior/defaultLineEnding")).toString(), {"LF", "CRLF", "CR"}, "LF");
}
void Settings::setDefaultLineEnding(const QString &v) { set("behavior/defaultLineEnding", pick(v, {"LF", "CRLF", "CR"}, "LF")); }

bool Settings::restoreSession() const { return m_s.value(QStringLiteral("behavior/restoreSession"), false).toBool(); }
void Settings::setRestoreSession(bool v) { set("behavior/restoreSession", v); }

bool Settings::recovery() const { return m_s.value(QStringLiteral("behavior/recovery"), true).toBool(); }
void Settings::setRecovery(bool v) { set("behavior/recovery", v); }

int Settings::recoveryInterval() const
{
    return qBound(5, m_s.value(QStringLiteral("behavior/recoveryInterval"), 30).toInt(), 600);
}
void Settings::setRecoveryInterval(int v) { set("behavior/recoveryInterval", qBound(5, v, 600)); }

int Settings::recentLimit() const { return qBound(0, m_s.value(QStringLiteral("behavior/recentLimit"), 10).toInt(), 50); }
void Settings::setRecentLimit(int v) { set("behavior/recentLimit", qBound(0, v, 50)); }
