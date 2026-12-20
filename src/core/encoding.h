// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include <QByteArray>
#include <QString>
#include <QStringList>

// Codificações de caracteres e finais de linha.
//
// Regra principal: nunca perder dados em silêncio. Toda decodificação é conferida pela volta
// (texto -> bytes de novo, comparados com o original). Se a volta não der os mesmos bytes, o
// resultado é marcado como "com perda" e o documento abre só para leitura.
namespace Encoding {

// Nomes canônicos usados em todo o Textus
inline constexpr char Utf8[] = "UTF-8";
inline constexpr char Utf16LE[] = "UTF-16LE";
inline constexpr char Utf16BE[] = "UTF-16BE";
inline constexpr char Latin1[] = "ISO-8859-1";
inline constexpr char Windows1252[] = "windows-1252";

enum class LineEnding { LF, CRLF, CR };

struct Detection {
    QString encoding;           // nome canônico
    bool bom = false;           // o arquivo começa com marca de ordem de bytes
    bool confident = true;      // false: palpite (8 bits sem como saber qual)
    bool binary = false;        // parece um arquivo binário (bytes nulos, muitos controles)
};

struct Decoded {
    QString text;               // texto com os finais de linha originais
    Detection detection;
    bool lossless = false;      // a volta para bytes reproduz exatamente o arquivo
};

struct LineInfo {
    LineEnding dominant = LineEnding::LF;
    bool mixed = false;         // mais de um tipo no mesmo arquivo
    int lf = 0, crlf = 0, cr = 0;
};

// Detecta a codificação de um trecho (BOM, UTF-16 sem BOM, UTF-8 válido, 8 bits).
Detection detect(const QByteArray &data);

// Decodifica. Com "forced" vazio, detecta. O BOM, se houver, não entra no texto.
Decoded decode(const QByteArray &data, const QString &forced = QString());

// Codifica para salvar. Devolve false se algum caractere não existe na codificação
// (badPosition recebe a posição do primeiro, no texto).
bool encode(const QString &text, const QString &encoding, bool bom, QByteArray *out,
            qsizetype *badPosition = nullptr);

// O texto pode ser representado na codificação?
bool canEncode(const QString &text, const QString &encoding, qsizetype *badPosition = nullptr);

// Lista para a interface: as principais primeiro, depois as demais suportadas pelo Qt/ICU.
QStringList priorityEncodings();
QStringList availableEncodings();
bool isSupported(const QString &encoding);
QString canonicalName(const QString &name);       // "utf8" -> "UTF-8", "cp1252" -> "windows-1252"
QString displayName(const QString &encoding, bool bom = false);   // "UTF-8 com BOM"

// Finais de linha
LineInfo analyzeLineEndings(QStringView text);
QString normalizeToLF(const QString &text);      // CRLF e CR viram LF
QString fromLF(const QString &text, LineEnding eol);
QString lineEndingName(LineEnding eol);           // "LF", "CRLF", "CR"
LineEnding lineEndingFromName(const QString &name);

// Caracteres que o QTextDocument transforma (U+2029, U+FDD0, U+FDD1): se aparecerem, salvar
// não devolveria o mesmo texto.
bool hasDocumentUnsafeCharacters(QStringView text);

}   // namespace Encoding
