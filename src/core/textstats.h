// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include <QStringView>

class QTextDocument;

namespace TextStats {

// Palavras = trechos separados por espaços que têm ao menos uma letra ou número
// ("—" e "..." sozinhos não contam). Mesmo critério de editores como o KWrite.
int countWords(QStringView text);

// Total do documento, usando a contagem guardada em cada linha (só as alteradas são recontadas).
qint64 documentWords(QTextDocument *doc);

// Caracteres visíveis ao usuário: o documento sem as quebras de linha internas contadas duas
// vezes. Um par substituto (emoji) conta como um caractere.
qint64 documentCharacters(QTextDocument *doc);

}   // namespace TextStats
