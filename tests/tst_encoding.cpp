// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#include "core/encoding.h"

#include <QtTest>

using namespace Encoding;

class TestEncoding : public QObject
{
    Q_OBJECT

private slots:
    void detectUtf8()
    {
        const Detection d = detect(QByteArray("Ol\xC3\xA1 mundo, a\xC3\xA7\xC3\xA3o"));
        QCOMPARE(d.encoding, QStringLiteral("UTF-8"));
        QVERIFY(!d.bom);
        QVERIFY(d.confident);
        QVERIFY(!d.binary);
    }
    void detectAsciiIsUtf8()
    {
        QCOMPARE(detect("plain ascii\n").encoding, QStringLiteral("UTF-8"));
    }
    void detectBoms_data()
    {
        QTest::addColumn<QByteArray>("data");
        QTest::addColumn<QString>("encoding");
        QTest::newRow("utf8bom") << QByteArray("\xEF\xBB\xBFoi", 5) << "UTF-8";
        QTest::newRow("utf16le") << QByteArray("\xFF\xFEo\0i\0", 6) << "UTF-16LE";
        QTest::newRow("utf16be") << QByteArray("\xFE\xFF\0o\0i", 6) << "UTF-16BE";
    }
    void detectBoms()
    {
        QFETCH(QByteArray, data);
        QFETCH(QString, encoding);
        const Detection d = detect(data);
        QCOMPARE(d.encoding, encoding);
        QVERIFY(d.bom);
    }
    void detectUtf16WithoutBom()
    {
        const QString text = QStringLiteral("Texto em UTF-16 sem BOM, com várias letras latinas.");
        QByteArray le, be;
        QVERIFY(encode(text, QStringLiteral("UTF-16LE"), false, &le));
        QVERIFY(encode(text, QStringLiteral("UTF-16BE"), false, &be));
        QCOMPARE(detect(le).encoding, QStringLiteral("UTF-16LE"));
        QCOMPARE(detect(be).encoding, QStringLiteral("UTF-16BE"));
        QVERIFY(!detect(le).confident);
    }
    void detectLatin1AndCp1252()
    {
        // "ação" em ISO-8859-1: inválido em UTF-8, sem bytes 0x80–0x9F
        const Detection latin = detect(QByteArray("a\xE7\xE3o"));
        QCOMPARE(latin.encoding, QStringLiteral("ISO-8859-1"));
        QVERIFY(!latin.confident);
        // Aspas “curvas” do Windows (0x93 0x94) e € (0x80): só existem no Windows-1252
        const Detection cp = detect(QByteArray("\x93" "cita\xE7\xE3o\x94 \x80"));
        QCOMPARE(cp.encoding, QStringLiteral("windows-1252"));
    }
    void detectBinary()
    {
        QByteArray bin(1000, '\0');
        bin[0] = 'P'; bin[1] = 'K'; bin[500] = '\x03';
        QVERIFY(detect(bin).binary);
        QByteArray png("\x89PNG\r\n\x1A\n\0\0\0\rIHDR", 16);
        QVERIFY(detect(png).binary);
    }

    // A prova real: decodificar e codificar de volta reproduz os mesmos bytes
    void roundTrip_data()
    {
        QTest::addColumn<QString>("encoding");
        QTest::addColumn<bool>("bom");
        QTest::newRow("utf8") << "UTF-8" << false;
        QTest::newRow("utf8bom") << "UTF-8" << true;
        QTest::newRow("utf16le") << "UTF-16LE" << true;
        QTest::newRow("utf16be") << "UTF-16BE" << true;
        QTest::newRow("utf16le-nobom") << "UTF-16LE" << false;
        QTest::newRow("latin1") << "ISO-8859-1" << false;
        QTest::newRow("cp1252") << "windows-1252" << false;
    }
    void roundTrip()
    {
        QFETCH(QString, encoding);
        QFETCH(bool, bom);
        const bool unicode = encoding.startsWith(QLatin1String("UTF"));
        const QString text = unicode
            ? QStringLiteral("Ação, café, 日本語, emoji 😀, linha\r\nCRLF\rCR\n")
            : (encoding == QLatin1String("windows-1252") ? QStringLiteral("Ação “aspas” € — fim\r\n")
                                                         : QStringLiteral("Ação, café, ñ, ü\n"));
        QByteArray bytes;
        QVERIFY(encode(text, encoding, bom, &bytes));
        const Decoded d = decode(bytes, encoding);
        QCOMPARE(d.text, text);
        QVERIFY(d.lossless);
        QCOMPARE(d.detection.bom, bom);
        QByteArray back;
        QVERIFY(encode(d.text, encoding, d.detection.bom, &back));
        QCOMPARE(back, bytes);
    }
    void everyLatin1ByteRoundTrips()
    {
        QByteArray all;
        for (int i = 1; i < 256; ++i)
            all.append(char(i));
        for (const char *enc : {"ISO-8859-1", "windows-1252"}) {
            const Decoded d = decode(all, QString::fromLatin1(enc));
            QVERIFY2(d.lossless, enc);
            QByteArray back;
            QVERIFY(encode(d.text, QString::fromLatin1(enc), false, &back));
            QCOMPARE(back, all);
        }
    }
    void invalidUtf8IsNotLossless()
    {
        // Forçar UTF-8 num arquivo Latin-1: a volta não bate, então não é exato
        const Decoded d = decode(QByteArray("a\xE7\xE3o"), QStringLiteral("UTF-8"));
        QVERIFY(!d.lossless);
        QVERIFY(d.text.contains(QChar::ReplacementCharacter));
    }
    void loneSurrogateRoundTrips()
    {
        // U+D800 sozinho (UTF-16 malformado): o texto guarda a unidade como está e a volta é exata
        const QByteArray bad("\xFF\xFE\x00\xD8x\0", 6);
        const Decoded d = decode(bad);
        QByteArray back;
        QVERIFY(encode(d.text, d.detection.encoding, d.detection.bom, &back));
        QCOMPARE(back == bad, d.lossless);
    }
    void doubleBomIsPreserved()
    {
        // Dois BOMs: o segundo é texto e precisa voltar igual
        const QByteArray data("\xEF\xBB\xBF\xEF\xBB\xBFoi", 8);
        const Decoded d = decode(data);
        QVERIFY(d.lossless);
        QCOMPARE(d.text, QString(QChar(0xFEFF)) + QStringLiteral("oi"));
    }
    void encodeReportsBadPosition()
    {
        QByteArray out;
        qsizetype bad = -1;
        QVERIFY(!encode(QStringLiteral("abc€d"), QStringLiteral("ISO-8859-1"), false, &out, &bad));
        QCOMPARE(bad, qsizetype(3));
        QVERIFY(!canEncode(QStringLiteral("日本"), QStringLiteral("windows-1252"), &bad));
        QCOMPARE(bad, qsizetype(0));
        QVERIFY(canEncode(QStringLiteral("€"), QStringLiteral("windows-1252")));
    }
    void names()
    {
        QCOMPARE(canonicalName(QStringLiteral("utf8")), QStringLiteral("UTF-8"));
        QCOMPARE(canonicalName(QStringLiteral("CP1252")), QStringLiteral("windows-1252"));
        QCOMPARE(canonicalName(QStringLiteral("latin1")), QStringLiteral("ISO-8859-1"));
        QVERIFY(isSupported(QStringLiteral("UTF-16BE")));
        QVERIFY(!isSupported(QStringLiteral("nao-existe-123")));
        QVERIFY(availableEncodings().size() >= 5);
        QCOMPARE(availableEncodings().first(), QStringLiteral("UTF-8"));
        QCOMPARE(displayName(QStringLiteral("UTF-8"), true), QStringLiteral("UTF-8 com BOM"));
    }
    void lineEndings()
    {
        LineInfo i = analyzeLineEndings(u"a\nb\nc");
        QVERIFY(i.dominant == LineEnding::LF && !i.mixed);
        i = analyzeLineEndings(u"a\r\nb\r\nc\n");
        QVERIFY(i.dominant == LineEnding::CRLF && i.mixed);
        QCOMPARE(i.crlf, 2);
        QCOMPARE(i.lf, 1);
        i = analyzeLineEndings(u"a\rb\rc");
        QVERIFY(i.dominant == LineEnding::CR && !i.mixed);
        QCOMPARE(normalizeToLF(QStringLiteral("a\r\nb\rc\n")), QStringLiteral("a\nb\nc\n"));
        QCOMPARE(fromLF(QStringLiteral("a\nb\n"), LineEnding::CRLF), QStringLiteral("a\r\nb\r\n"));
        QCOMPARE(fromLF(QStringLiteral("a\nb"), LineEnding::CR), QStringLiteral("a\rb"));
        // Ida e volta sem perda para arquivos de um tipo só
        for (const QString &s : {QStringLiteral("x\r\ny\r\n"), QStringLiteral("x\ry\r"), QStringLiteral("x\ny\n")}) {
            const LineInfo li = analyzeLineEndings(s);
            QCOMPARE(fromLF(normalizeToLF(s), li.dominant), s);
        }
    }
    void unsafeCharacters()
    {
        QVERIFY(hasDocumentUnsafeCharacters(QString(QChar(0x2029))));
        QVERIFY(!hasDocumentUnsafeCharacters(QStringLiteral("normal \u2028 ok")));
    }
};

QTEST_GUILESS_MAIN(TestEncoding)
#include "tst_encoding.moc"
