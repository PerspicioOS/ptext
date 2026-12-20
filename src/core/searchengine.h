// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include <QRegularExpression>
#include <QString>
#include <QVector>

#include <atomic>

// Pesquisa de texto, sem interface. Roda em thread de trabalho: pode ser cancelada a qualquer
// momento e tem limite de tempo, para uma expressão regular cara nunca travar o aplicativo.
namespace Search {

struct Options {
    QString text;
    bool caseSensitive = false;
    bool wholeWords = false;
    bool regex = false;
    bool operator==(const Options &o) const
    {
        return text == o.text && caseSensitive == o.caseSensitive && wholeWords == o.wholeWords
               && regex == o.regex;
    }
};

struct Match {
    int start = 0;
    int length = 0;
};

// Monta a expressão. Com padrão vazio ou com erro devolve uma expressão vazia (e, no erro, a
// explicação em português). Use isUsable() para saber se dá para pesquisar.
QRegularExpression build(const Options &options, QString *error = nullptr);
inline bool isUsable(const QRegularExpression &re) { return re.isValid() && !re.pattern().isEmpty(); }

enum class Status { Done, Canceled, TimedOut };

struct Result {
    QVector<Match> matches;     // até "cap" ocorrências (posições no texto)
    qint64 total = 0;           // todas as encontradas (pode passar de cap)
    Status status = Status::Done;
};

// Procura todas as ocorrências (ignora as vazias, como "^" ou "a*" sem texto).
Result findAll(QStringView text, const QRegularExpression &re, const std::atomic_bool *cancel,
               int cap = 1000000, qint64 timeoutMs = 4000, int baseOffset = 0);

// Texto de substituição. Com expressões regulares: \0–\9 (grupos), \n, \t e \\.
QString expandReplacement(const QString &replacement, const QRegularExpressionMatch &match, bool regex);

// Uma ocorrência exata começando e terminando nesse trecho? (para "Substituir")
QRegularExpressionMatch matchExactly(const QRegularExpression &re, const QString &text);

}   // namespace Search
