// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
#pragma once

#include <QFont>
#include <QFontDatabase>
#include <QFontInfo>

// Fonte do editor: a escolhida nas configurações ou a fonte fixa do sistema (no KDE, a
// "Fonte de largura fixa", normalmente Hack). Se o nome não levar a uma fonte de largura fixa
// de verdade (alguns sistemas resolvem "monospace" para uma fonte proporcional), usa a
// primeira monoespaçada conhecida que estiver instalada.
inline QFont editorFont(const QString &family, qreal pointSize)
{
    QFont f = family.isEmpty() ? QFontDatabase::systemFont(QFontDatabase::FixedFont) : QFont(family);
    f.setStyleHint(QFont::Monospace, QFont::PreferDefault);
    f.setFixedPitch(true);
    f.setPointSizeF(qMax<qreal>(4, pointSize));
    f.setKerning(false);
    if (family.isEmpty() && !QFontInfo(f).fixedPitch()) {
        static const char *const known[] = {"Hack", "DejaVu Sans Mono", "Noto Sans Mono", "Liberation Mono",
                                            "Ubuntu Mono", "Source Code Pro", "Cascadia Mono"};
        const QStringList installed = QFontDatabase::families();
        for (const char *k : known) {
            const QString name = QString::fromLatin1(k);
            if (installed.contains(name)) {
                f.setFamily(name);
                break;
            }
        }
    }
    return f;
}
