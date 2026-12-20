// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "linefileindex.h"

#include "encoding.h"

#include <QElapsedTimer>
#include <QStringDecoder>

#include <cstring>

LineFileIndex::~LineFileIndex() = default;

bool LineFileIndex::build(const QString &path, const QString &encoding, bool bom,
                          const std::atomic_bool *cancel, std::atomic_int *progress)
{
    QMutexLocker lock(&m_mutex);
    m_path = path;
    m_encoding = Encoding::canonicalName(encoding);
    m_utf16 = m_encoding == QLatin1String(Encoding::Utf16LE) || m_encoding == QLatin1String(Encoding::Utf16BE);
    m_bigEndian = m_encoding == QLatin1String(Encoding::Utf16BE);
    m_offsets.clear();
    m_longest = 0;

    m_file.close();
    m_file.setFileName(path);
    if (!m_file.open(QIODevice::ReadOnly))
        return false;
    m_size = m_file.size();
    m_dataStart = 0;
    if (bom)
        m_dataStart = m_utf16 ? 2 : (m_encoding == QLatin1String(Encoding::Utf8) ? 3 : 0);

    m_offsets.reserve(int(qMin<qint64>(m_size / 40 + 16, 50000000)));
    m_offsets.append(m_dataStart);
    const qint64 chunk = 4 * 1024 * 1024;
    qint64 pos = m_dataStart;
    qint64 lineStart = m_dataStart;
    int crlf = 0, lf = 0, cr = 0;
    bool prevCR = false;
    m_file.seek(pos);
    QByteArray buf;
    while (pos < m_size) {
        if (cancel && cancel->load())
            return false;
        buf = m_file.read(chunk);
        if (buf.isEmpty())
            break;
        const char *d = buf.constData();
        const int step = unitSize();
        const qint64 n = buf.size() - (m_utf16 ? (buf.size() & 1) : 0);
        auto unitAt = [&](qint64 i) -> char16_t {
            if (!m_utf16)
                return char16_t(uchar(d[i]));
            const uchar a = uchar(d[i]), b = uchar(d[i + 1]);
            return m_bigEndian ? char16_t((a << 8) | b) : char16_t((b << 8) | a);
        };
        qint64 nextLF = -1, nextCR = -1;
        // Próximo \n ou \r a partir de i (memchr nos arquivos de 8 bits)
        auto nextBreak = [&](qint64 i) -> qint64 {
            if (!m_utf16) {
                // A próxima posição de \n e de \r é guardada: sem isso, num arquivo sem \r,
                // cada linha varreria o bloco inteiro atrás de um \r que não existe
                if (nextLF < i) {
                    const void *p = std::memchr(d + i, '\n', size_t(n - i));
                    nextLF = p ? qint64(static_cast<const char *>(p) - d) : n;
                }
                if (nextCR < i) {
                    const void *p = std::memchr(d + i, '\r', size_t(n - i));
                    nextCR = p ? qint64(static_cast<const char *>(p) - d) : n;
                }
                return qMin(nextLF, nextCR);
            }
            for (; i < n; i += 2) {
                const char16_t u = unitAt(i);
                if (u == u'\n' || u == u'\r') return i;
            }
            return n;
        };
        qint64 i = 0;
        while (i < n) {
            const qint64 j = nextBreak(i);
            if (prevCR && (j != i || unitAt(i) != u'\n')) {
                ++cr;                                   // CR sozinho (Mac antigo)
                prevCR = false;
                lineStart = pos + i;
                m_offsets.append(lineStart);
            }
            if (j >= n)
                break;
            const qint64 here = pos + j;
            if (unitAt(j) == u'\n') {
                if (prevCR) {
                    ++crlf;                             // comprimento já contado no \r
                    prevCR = false;
                } else {
                    ++lf;
                    if (here - lineStart > m_longest) m_longest = int(qMin<qint64>(INT_MAX, here - lineStart));
                }
                lineStart = here + step;
                m_offsets.append(lineStart);
            } else {
                if (here - lineStart > m_longest) m_longest = int(qMin<qint64>(INT_MAX, here - lineStart));
                prevCR = true;
            }
            i = j + step;
        }
        pos += buf.size();
        if (progress)
            progress->store(int(pos * 1000 / qMax<qint64>(1, m_size)));
    }
    if (prevCR) {
        ++cr;
        m_offsets.append(m_size);
    }
    if (m_size - lineStart > m_longest) m_longest = int(qMin<qint64>(INT_MAX, m_size - lineStart));
    if (crlf >= lf && crlf >= cr && crlf > 0) m_eol = QStringLiteral("CRLF");
    else if (cr > lf) m_eol = QStringLiteral("CR");
    else m_eol = QStringLiteral("LF");
    return true;
}

QString LineFileIndex::decode(const QByteArray &bytes) const
{
    if (m_encoding == QLatin1String(Encoding::Utf8)) {
        QStringDecoder dec(QStringConverter::Utf8, QStringConverter::Flag::ConvertInitialBom);
        return dec.decode(bytes);
    }
    return Encoding::decode(bytes, m_encoding).text;
}

QString LineFileIndex::line(int index, int maxChars, bool *truncated) const
{
    if (truncated) *truncated = false;
    if (index < 0 || index >= m_offsets.size())
        return QString();
    const qint64 start = m_offsets[index];
    qint64 end = index + 1 < m_offsets.size() ? m_offsets[index + 1] : m_size;
    // Tira o final de linha
    QMutexLocker lock(&m_mutex);
    qint64 len = end - start;
    const qint64 limit = qint64(maxChars) * (m_utf16 ? 2 : 4);
    if (len > limit) {
        len = limit;
        if (truncated) *truncated = true;
    }
    if (!m_file.seek(start))
        return QString();
    QByteArray bytes = m_file.read(len);
    lock.unlock();
    auto strip = [&](char16_t ch) {
        if (m_utf16) {
            if (bytes.size() >= 2) {
                const uchar a = uchar(bytes[bytes.size() - 2]), b = uchar(bytes[bytes.size() - 1]);
                const char16_t u = m_bigEndian ? char16_t((a << 8) | b) : char16_t((b << 8) | a);
                if (u == ch) { bytes.chop(2); return true; }
            }
        } else if (!bytes.isEmpty() && bytes.back() == char(ch)) {
            bytes.chop(1);
            return true;
        }
        return false;
    };
    if (truncated && *truncated) {
        // Não corta um caractere UTF-8 ao meio
        if (m_encoding == QLatin1String(Encoding::Utf8))
            while (!bytes.isEmpty() && (uchar(bytes.back()) & 0xC0) == 0x80)
                bytes.chop(1);
    } else {
        if (strip(u'\n'))
            strip(u'\r');
        else
            strip(u'\r');
    }
    QString s = decode(bytes);
    if (s.size() > maxChars) {
        s.truncate(maxChars);
        if (truncated) *truncated = true;
    }
    return s;
}

QString LineFileIndex::lines(int first, int last, qint64 maxChars) const
{
    QString out;
    for (int i = qMax(0, first); i <= last && i < lineCount(); ++i) {
        if (i > first) out += QLatin1Char('\n');
        out += line(i, int(qMin<qint64>(maxChars, INT_MAX / 2)));
        if (out.size() > maxChars)
            break;
    }
    return out;
}

LineFileIndex::SearchResult LineFileIndex::search(const QRegularExpression &re, const std::atomic_bool *cancel,
                                                  std::atomic_int *progress, int cap, qint64 timeoutMs) const
{
    SearchResult r;
    if (!re.isValid() || re.pattern().isEmpty())
        return r;
    QElapsedTimer timer;
    timer.start();
    const int n = lineCount();
    for (int i = 0; i < n; ++i) {
        if ((i & 1023) == 0) {
            if (cancel && cancel->load()) { r.status = Search::Status::Canceled; return r; }
            if (timer.elapsed() > timeoutMs) { r.status = Search::Status::TimedOut; return r; }
            if (progress) progress->store(int(qint64(i) * 1000 / qMax(1, n)));
        }
        const QString text = line(i, 1 << 20);
        const Search::Result lr = Search::findAll(text, re, cancel, cap, timeoutMs);
        r.total += lr.total;
        for (const Search::Match &m : lr.matches) {
            if (r.hits.size() >= cap) break;
            r.hits.append(Hit{i, m.start, m.length});
        }
        if (lr.status != Search::Status::Done) { r.status = lr.status; return r; }
    }
    if (progress) progress->store(1000);
    return r;
}
