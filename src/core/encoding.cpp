// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "encoding.h"

#include <QCoreApplication>
#include <QSet>
#include <QStringConverter>
#include <QStringDecoder>
#include <QStringEncoder>

#include <algorithm>
#include <cstring>

namespace Encoding {

namespace {

// Windows-1252, faixa 0x80–0x9F. Os cinco bytes sem caractere definido (0x81, 0x8D, 0x8F, 0x90,
// 0x9D) viram o controle C1 de mesmo número, como faz o padrão WHATWG: assim a volta é exata.
constexpr char16_t kCp1252High[32] = {
    0x20AC, 0x0081, 0x201A, 0x0192, 0x201E, 0x2026, 0x2020, 0x2021,
    0x02C6, 0x2030, 0x0160, 0x2039, 0x0152, 0x008D, 0x017D, 0x008F,
    0x0090, 0x2018, 0x2019, 0x201C, 0x201D, 0x2022, 0x2013, 0x2014,
    0x02DC, 0x2122, 0x0161, 0x203A, 0x0153, 0x009D, 0x017E, 0x0178,
};

QString decodeCp1252(QByteArrayView data)
{
    QString out(data.size(), Qt::Uninitialized);
    QChar *d = out.data();
    for (qsizetype i = 0; i < data.size(); ++i) {
        const uchar c = uchar(data[i]);
        d[i] = (c >= 0x80 && c <= 0x9F) ? QChar(kCp1252High[c - 0x80]) : QChar(char16_t(c));
    }
    return out;
}

int cp1252Byte(char16_t u)
{
    if (u < 0x80 || (u >= 0xA0 && u <= 0xFF))
        return u;
    for (int i = 0; i < 32; ++i)
        if (kCp1252High[i] == u)
            return 0x80 + i;
    return -1;
}

bool encodeCp1252(QStringView text, QByteArray *out, qsizetype *bad)
{
    out->resize(text.size());
    char *d = out->data();
    for (qsizetype i = 0; i < text.size(); ++i) {
        const int b = cp1252Byte(text[i].unicode());
        if (b < 0) {
            if (bad) *bad = i;
            return false;
        }
        d[i] = char(b);
    }
    return true;
}

bool encodeLatin1(QStringView text, QByteArray *out, qsizetype *bad)
{
    out->resize(text.size());
    char *d = out->data();
    for (qsizetype i = 0; i < text.size(); ++i) {
        const char16_t u = text[i].unicode();
        if (u > 0xFF) {
            if (bad) *bad = i;
            return false;
        }
        d[i] = char(u);
    }
    return true;
}

QByteArray bomFor(const QString &enc)
{
    if (enc == QLatin1String(Utf8)) return QByteArray("\xEF\xBB\xBF", 3);
    if (enc == QLatin1String(Utf16LE)) return QByteArray("\xFF\xFE", 2);
    if (enc == QLatin1String(Utf16BE)) return QByteArray("\xFE\xFF", 2);
    return QByteArray();
}

bool isUnicode(const QString &enc)
{
    return enc == QLatin1String(Utf8) || enc == QLatin1String(Utf16LE) || enc == QLatin1String(Utf16BE);
}

// Decodificação genérica pelo QStringDecoder (UTF-*, Latin-1 e as do ICU). O BOM inicial é
// tratado como caractere comum: quem chama já removeu o BOM detectado.
bool genericDecode(QByteArrayView data, const QString &enc, QString *out)
{
    QStringDecoder dec(enc.toLatin1().constData(), QStringConverter::Flag::ConvertInitialBom);
    if (!dec.isValid())
        return false;
    *out = dec.decode(data);
    return !dec.hasError();
}

bool genericEncode(QStringView text, const QString &enc, QByteArray *out, qsizetype *bad)
{
    QStringEncoder e(enc.toLatin1().constData(), QStringConverter::Flag::Stateless);
    if (!e.isValid())
        return false;
    *out = e.encode(text);
    if (e.hasError()) {
        if (bad) {
            // Acha o primeiro caractere problemático (busca binária pelo prefixo que funciona)
            qsizetype lo = 0, hi = text.size();
            while (lo < hi) {
                const qsizetype mid = (lo + hi) / 2;
                QStringEncoder t(enc.toLatin1().constData(), QStringConverter::Flag::Stateless);
                const QByteArray probe = t.encode(text.left(mid + 1));
                Q_UNUSED(probe)
                if (t.hasError()) hi = mid; else lo = mid + 1;
            }
            *bad = lo;
        }
        return false;
    }
    // Conversores do ICU às vezes trocam caracteres sem avisar: confere pela volta
    if (!isUnicode(enc) && enc != QLatin1String(Latin1)) {
        QString back;
        if (!genericDecode(*out, enc, &back) || back != text) {
            if (bad) {
                qsizetype i = 0;
                const qsizetype n = std::min(back.size(), text.size());
                while (i < n && back[i] == text[i]) ++i;
                *bad = i;
            }
            return false;
        }
    }
    return true;
}

bool hasNul(QByteArrayView data)
{
    return std::memchr(data.data(), 0, size_t(data.size())) != nullptr;
}

// UTF-16 sem BOM: texto latino tem um byte nulo a cada dois, sempre na mesma posição
QString guessUtf16(QByteArrayView data)
{
    const qsizetype n = std::min<qsizetype>(data.size() & ~qsizetype(1), 8192);
    if (n < 4)
        return QString();
    int zeroEven = 0, zeroOdd = 0;
    for (qsizetype i = 0; i < n; i += 2) {
        if (data[i] == 0) ++zeroEven;
        if (data[i + 1] == 0) ++zeroOdd;
    }
    const int pairs = int(n / 2);
    if (zeroOdd > pairs * 0.4 && zeroEven < pairs * 0.05)
        return QString::fromLatin1(Utf16LE);
    if (zeroEven > pairs * 0.4 && zeroOdd < pairs * 0.05)
        return QString::fromLatin1(Utf16BE);
    return QString();
}

bool looksBinary8bit(QByteArrayView data)
{
    const qsizetype n = std::min<qsizetype>(data.size(), 65536);
    if (n == 0)
        return false;
    int controls = 0;
    for (qsizetype i = 0; i < n; ++i) {
        const uchar c = uchar(data[i]);
        if (c == 0)
            return true;
        if (c < 0x20 && c != '\t' && c != '\n' && c != '\r' && c != '\f' && c != '\v' && c != 0x1B)
            ++controls;
    }
    return controls > n / 10;
}

}   // namespace

QString canonicalName(const QString &name)
{
    const QString n = name.trimmed().toLower().remove(QLatin1Char('_'));
    if (n == QLatin1String("utf-8") || n == QLatin1String("utf8")) return QString::fromLatin1(Utf8);
    if (n == QLatin1String("utf-16le") || n == QLatin1String("utf16le")) return QString::fromLatin1(Utf16LE);
    if (n == QLatin1String("utf-16be") || n == QLatin1String("utf16be")) return QString::fromLatin1(Utf16BE);
    if (n == QLatin1String("iso-8859-1") || n == QLatin1String("latin1") || n == QLatin1String("latin-1")
        || n == QLatin1String("iso8859-1"))
        return QString::fromLatin1(Latin1);
    if (n == QLatin1String("windows-1252") || n == QLatin1String("cp1252") || n == QLatin1String("win1252"))
        return QString::fromLatin1(Windows1252);
    return name.trimmed();
}

bool isSupported(const QString &encoding)
{
    const QString e = canonicalName(encoding);
    if (e == QLatin1String(Windows1252) || e == QLatin1String(Latin1) || isUnicode(e))
        return true;
    if (e.isEmpty())
        return false;
    QStringDecoder dec(e.toLatin1().constData());
    return dec.isValid();
}

Detection detect(const QByteArray &data)
{
    Detection d;
    const QByteArrayView v(data);
    if (v.startsWith("\xEF\xBB\xBF")) {
        d.encoding = QString::fromLatin1(Utf8);
        d.bom = true;
        return d;
    }
    if (v.size() >= 2 && uchar(v[0]) == 0xFF && uchar(v[1]) == 0xFE) {
        d.encoding = QString::fromLatin1(Utf16LE);
        d.bom = true;
        return d;
    }
    if (v.size() >= 2 && uchar(v[0]) == 0xFE && uchar(v[1]) == 0xFF) {
        d.encoding = QString::fromLatin1(Utf16BE);
        d.bom = true;
        return d;
    }
    if (hasNul(v)) {
        const QString u16 = guessUtf16(v);
        if (!u16.isEmpty()) {
            d.encoding = u16;
            d.confident = false;
            return d;
        }
        d.encoding = QString::fromLatin1(Utf8);
        d.binary = true;
        return d;
    }
    // decode() é preguiçoso: a conversão só acontece ao virar QString
    QStringDecoder utf8(QStringConverter::Utf8, QStringConverter::Flag::ConvertInitialBom);
    const QString probe = utf8.decode(v);
    if (!utf8.hasError()) {
        d.encoding = QString::fromLatin1(Utf8);
        return d;
    }
    // 8 bits: os bytes 0x80–0x9F são letras no Windows-1252 e controles no ISO-8859-1
    bool c1 = false;
    for (char ch : v)
        if (uchar(ch) >= 0x80 && uchar(ch) <= 0x9F) { c1 = true; break; }
    d.encoding = QString::fromLatin1(c1 ? Windows1252 : Latin1);
    d.confident = false;
    d.binary = looksBinary8bit(v);
    return d;
}

Decoded decode(const QByteArray &data, const QString &forced)
{
    Decoded r;
    if (forced.isEmpty()) {
        r.detection = detect(data);
    } else {
        r.detection.encoding = canonicalName(forced);
        const QByteArray bom = bomFor(r.detection.encoding);
        r.detection.bom = !bom.isEmpty() && data.startsWith(bom);
        r.detection.binary = hasNul(data) && !r.detection.encoding.startsWith(QLatin1String("UTF-16"))
                             && !r.detection.encoding.startsWith(QLatin1String("UTF-32"));
    }
    const QString &enc = r.detection.encoding;
    const QByteArrayView body = r.detection.bom ? QByteArrayView(data).mid(bomFor(enc).size())
                                                : QByteArrayView(data);
    bool ok = false;
    if (enc == QLatin1String(Windows1252)) {
        r.text = decodeCp1252(body);
        ok = true;
    } else if (enc == QLatin1String(Latin1)) {
        r.text = QString::fromLatin1(body);
        ok = true;
    } else {
        ok = genericDecode(body, enc, &r.text);
    }
    if (ok) {
        // Prova real: os bytes de volta têm que ser os mesmos
        QByteArray back;
        ok = encode(r.text, enc, r.detection.bom, &back) && back == data;
    }
    r.lossless = ok && !r.detection.binary;
    return r;
}

bool encode(const QString &text, const QString &encoding, bool bom, QByteArray *out, qsizetype *badPosition)
{
    const QString enc = canonicalName(encoding);
    QByteArray body;
    bool ok;
    if (enc == QLatin1String(Windows1252))
        ok = encodeCp1252(text, &body, badPosition);
    else if (enc == QLatin1String(Latin1))
        ok = encodeLatin1(text, &body, badPosition);
    else
        ok = genericEncode(text, enc, &body, badPosition);
    if (!ok)
        return false;
    if (bom) {
        const QByteArray b = bomFor(enc);
        body.prepend(b);
    }
    *out = std::move(body);
    return true;
}

bool canEncode(const QString &text, const QString &encoding, qsizetype *badPosition)
{
    QByteArray tmp;
    return encode(text, encoding, false, &tmp, badPosition);
}

QStringList priorityEncodings()
{
    return {QString::fromLatin1(Utf8), QString::fromLatin1(Utf16LE), QString::fromLatin1(Utf16BE),
            QString::fromLatin1(Latin1), QString::fromLatin1(Windows1252)};
}

QStringList availableEncodings()
{
    QStringList list = priorityEncodings();
    QSet<QString> seen(list.begin(), list.end());
    QStringList others;
    const QStringList all = QStringConverter::availableCodecs();
    for (const QString &name : all) {
        const QString c = canonicalName(name);
        if (seen.contains(c) || seen.contains(c.toUpper()))
            continue;
        // Nomes curtos e legíveis; sem duplicatas por maiúsculas
        seen.insert(c);
        seen.insert(c.toUpper());
        others << c;
    }
    std::sort(others.begin(), others.end(), [](const QString &a, const QString &b) {
        return a.compare(b, Qt::CaseInsensitive) < 0;
    });
    return list + others;
}

QString displayName(const QString &encoding, bool bom)
{
    QString n = canonicalName(encoding);
    if (n == QLatin1String(Windows1252)) n = QStringLiteral("Windows-1252");
    if (bom) return QCoreApplication::translate("Encoding", "%1 com BOM").arg(n);
    return n;
}

LineInfo analyzeLineEndings(QStringView text)
{
    LineInfo info;
    const qsizetype n = text.size();
    const QChar *s = text.data();
    for (qsizetype i = 0; i < n; ++i) {
        const char16_t c = s[i].unicode();
        if (c == u'\n') {
            ++info.lf;
        } else if (c == u'\r') {
            if (i + 1 < n && s[i + 1] == u'\n') { ++info.crlf; ++i; }
            else ++info.cr;
        }
    }
    const int kinds = (info.lf > 0) + (info.crlf > 0) + (info.cr > 0);
    info.mixed = kinds > 1;
    if (info.crlf >= info.lf && info.crlf >= info.cr && info.crlf > 0) info.dominant = LineEnding::CRLF;
    else if (info.cr > info.lf && info.cr > 0) info.dominant = LineEnding::CR;
    else info.dominant = LineEnding::LF;
    return info;
}

QString normalizeToLF(const QString &text)
{
    if (!text.contains(QLatin1Char('\r')))
        return text;
    QString out;
    out.reserve(text.size());
    const qsizetype n = text.size();
    for (qsizetype i = 0; i < n; ++i) {
        const QChar c = text[i];
        if (c == u'\r') {
            out += QLatin1Char('\n');
            if (i + 1 < n && text[i + 1] == u'\n') ++i;
        } else {
            out += c;
        }
    }
    return out;
}

QString fromLF(const QString &text, LineEnding eol)
{
    switch (eol) {
    case LineEnding::LF: return text;
    case LineEnding::CR: { QString t = text; t.replace(QLatin1Char('\n'), QLatin1Char('\r')); return t; }
    case LineEnding::CRLF: {
        QString out;
        out.reserve(text.size() + text.count(QLatin1Char('\n')));
        for (QChar c : text) {
            if (c == u'\n') out += QLatin1String("\r\n");
            else out += c;
        }
        return out;
    }
    }
    return text;
}

QString lineEndingName(LineEnding eol)
{
    switch (eol) {
    case LineEnding::CRLF: return QStringLiteral("CRLF");
    case LineEnding::CR: return QStringLiteral("CR");
    default: return QStringLiteral("LF");
    }
}

LineEnding lineEndingFromName(const QString &name)
{
    if (name == QLatin1String("CRLF")) return LineEnding::CRLF;
    if (name == QLatin1String("CR")) return LineEnding::CR;
    return LineEnding::LF;
}

bool hasDocumentUnsafeCharacters(QStringView text)
{
    for (QChar c : text) {
        const char16_t u = c.unicode();
        if (u == 0x2029 || u == 0xFDD0 || u == 0xFDD1)
            return true;
    }
    return false;
}

}   // namespace Encoding
