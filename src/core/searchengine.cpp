// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "searchengine.h"

#include <QCoreApplication>
#include <QElapsedTimer>

namespace Search {

QRegularExpression build(const Options &o, QString *error)
{
    if (o.text.isEmpty()) {
        if (error) error->clear();
        return QRegularExpression();
    }
    QString pattern = o.regex ? o.text : QRegularExpression::escape(o.text);
    if (o.wholeWords)
        pattern = QStringLiteral("(?<![\\w])(?:%1)(?![\\w])").arg(pattern);
    QRegularExpression::PatternOptions opts = QRegularExpression::UseUnicodePropertiesOption
                                              | QRegularExpression::MultilineOption;
    if (!o.caseSensitive)
        opts |= QRegularExpression::CaseInsensitiveOption;
    QRegularExpression re(pattern, opts);
    if (!re.isValid()) {
        if (error) {
            *error = QCoreApplication::translate("Search", "Expressão regular inválida: %1")
                         .arg(re.errorString());
        }
        return QRegularExpression();
    }
    re.optimize();
    if (error) error->clear();
    return re;
}

Result findAll(QStringView text, const QRegularExpression &re, const std::atomic_bool *cancel,
               int cap, qint64 timeoutMs, int baseOffset)
{
    Result r;
    if (!re.isValid() || re.pattern().isEmpty())
        return r;
    QElapsedTimer timer;
    timer.start();
    QRegularExpressionMatchIterator it = re.globalMatchView(text);
    int n = 0;
    while (it.hasNext()) {
        if ((++n & 255) == 0) {
            if (cancel && cancel->load(std::memory_order_relaxed)) {
                r.status = Status::Canceled;
                return r;
            }
            if (timer.elapsed() > timeoutMs) {
                r.status = Status::TimedOut;
                return r;
            }
        }
        const QRegularExpressionMatch m = it.next();
        const int len = int(m.capturedLength(0));
        if (len <= 0)
            continue;
        ++r.total;
        if (r.matches.size() < cap)
            r.matches.append(Match{int(m.capturedStart(0)) + baseOffset, len});
    }
    return r;
}

QString expandReplacement(const QString &replacement, const QRegularExpressionMatch &match, bool regex)
{
    if (!regex)
        return replacement;
    QString out;
    out.reserve(replacement.size());
    for (qsizetype i = 0; i < replacement.size(); ++i) {
        const QChar c = replacement[i];
        if (c == u'\\' && i + 1 < replacement.size()) {
            const QChar n = replacement[i + 1];
            if (n.isDigit()) {
                out += match.captured(n.digitValue());
                ++i;
                continue;
            }
            if (n == u'n') { out += QLatin1Char('\n'); ++i; continue; }
            if (n == u't') { out += QLatin1Char('\t'); ++i; continue; }
            if (n == u'\\') { out += QLatin1Char('\\'); ++i; continue; }
        }
        out += c;
    }
    return out;
}

QRegularExpressionMatch matchExactly(const QRegularExpression &re, const QString &text)
{
    if (!re.isValid() || text.isEmpty())
        return QRegularExpressionMatch();
    QRegularExpressionMatch m = re.match(text, 0, QRegularExpression::NormalMatch,
                                         QRegularExpression::AnchorAtOffsetMatchOption);
    if (m.hasMatch() && m.capturedStart(0) == 0 && m.capturedLength(0) == text.size())
        return m;
    return QRegularExpressionMatch();
}

}   // namespace Search
