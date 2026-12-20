// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
import QtQuick
import QtQuick.Layouts
import Perspicio.UI

// Aviso dentro da janela, acima do texto (arquivo alterado por outro programa, somente leitura,
// arquivo grande…). Não bloqueia: o usuário continua escrevendo e decide quando quiser.
// Feito com tokens do Theme: fundo de campo (fieldBg), borda fina, raio de item (10), texto 13.
Rectangle {
    id: banner

    property string text
    property bool warning: false
    default property alias actions: actionRow.data

    implicitHeight: Math.max(Theme.buttonHeight + 12, label.implicitHeight + 16)
    radius: Theme.itemRadius
    color: Theme.fieldBg
    border.color: warning ? Qt.rgba(Theme.danger.r, Theme.danger.g, Theme.danger.b, 0.5) : Theme.border

    Accessible.role: Accessible.AlertMessage
    Accessible.name: text

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 14
        anchors.rightMargin: 6
        spacing: 8

        Text {
            id: label
            Layout.fillWidth: true
            text: banner.text
            color: Theme.text
            font.pixelSize: Theme.fontSmall
            wrapMode: Text.Wrap
            maximumLineCount: 3
            elide: Text.ElideRight
        }
        RowLayout {
            id: actionRow
            spacing: 6
        }
    }
}
