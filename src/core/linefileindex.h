// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include "searchengine.h"

#include <QFile>
#include <QMutex>
#include <QString>
#include <QVector>

#include <atomic>

// Modelo do modo de visualização de arquivos muito grandes (dezenas ou centenas de MB).
//
// Nada do arquivo fica na memória: só a posição (em bytes) do começo de cada linha. As linhas
// visíveis são lidas do disco na hora de desenhar (o sistema guarda em cache o que foi lido).
// O arquivo não é mapeado na memória de propósito: se outro programa o encurtasse enquanto
// está aberto, um mapeamento derrubaria o Textus.
class LineFileIndex
{
public:
    LineFileIndex() = default;
    ~LineFileIndex();

    // Monta o índice (chamar numa thread de trabalho). Codificações: UTF-8, ISO-8859-1,
    // Windows-1252 e UTF-16 LE/BE. Devolve false se o arquivo não pôde ser lido ou se "cancel"
    // foi pedido. "progress" recebe 0 a 1000.
    bool build(const QString &path, const QString &encoding, bool bom,
               const std::atomic_bool *cancel = nullptr, std::atomic_int *progress = nullptr);

    QString path() const { return m_path; }
    QString encoding() const { return m_encoding; }
    qint64 fileSize() const { return m_size; }
    int lineCount() const { return int(m_offsets.size()); }
    int longestLineBytes() const { return m_longest; }
    QString eolName() const { return m_eol; }

    // Texto da linha (sem o final de linha). Linhas enormes são cortadas em maxChars, com
    // "truncated" indicando o corte.
    QString line(int index, int maxChars = 20000, bool *truncated = nullptr) const;
    QString lines(int first, int last, qint64 maxChars = 16 * 1024 * 1024) const;

    // Pesquisa no arquivo todo, linha por linha (sem casar entre linhas)
    struct Hit { int line; int column; int length; };
    struct SearchResult { QVector<Hit> hits; qint64 total = 0; Search::Status status = Search::Status::Done; };
    SearchResult search(const QRegularExpression &re, const std::atomic_bool *cancel,
                        std::atomic_int *progress = nullptr, int cap = 200000, qint64 timeoutMs = 20000) const;

private:
    QString decode(const QByteArray &bytes) const;
    int unitSize() const { return m_utf16 ? 2 : 1; }

    QString m_path;
    QString m_encoding;
    bool m_utf16 = false;
    bool m_bigEndian = false;
    qint64 m_size = 0;
    qint64 m_dataStart = 0;            // depois do BOM
    QVector<qint64> m_offsets;          // começo de cada linha
    int m_longest = 0;
    QString m_eol = QStringLiteral("LF");
    mutable QFile m_file;
    mutable QMutex m_mutex;             // leitura pelo desenho e pela pesquisa ao mesmo tempo
};
