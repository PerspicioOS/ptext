// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
import QtQuick
import Perspicio.UI

// Item clicável da barra de status (codificação, final de linha, linguagem, posição).
// Feito só com tokens do Theme: texto 12 (fontCaption), raio de item de menu (9), fundo de
// "mouse por cima" (hover). Sem ação, é só texto.
Rectangle {
    id: btn

    property string text
    property bool clickable: true
    property string accessibleName: text
    signal clicked()

    implicitWidth: label.implicitWidth + 16
    implicitHeight: 24
    radius: Theme.menuItemRadius
    color: !clickable ? "transparent" : tap.pressed ? Theme.selected : hover.hovered ? Theme.hover : "transparent"

    activeFocusOnTab: clickable
    Accessible.role: clickable ? Accessible.Button : Accessible.StaticText
    Accessible.name: accessibleName
    Accessible.onPressAction: if (clickable) clicked()
    Keys.onPressed: event => {
        if (clickable && (event.key === Qt.Key_Space || event.key === Qt.Key_Return || event.key === Qt.Key_Enter)) {
            btn.clicked()
            event.accepted = true
        }
    }

    Text {
        id: label
        anchors.centerIn: parent
        text: btn.text
        color: Theme.subtext
        font.pixelSize: Theme.fontCaption
    }

    HoverHandler { id: hover; enabled: btn.clickable; cursorShape: Qt.PointingHandCursor }
    TapHandler { id: tap; enabled: btn.clickable; onTapped: btn.clicked() }
    FocusRing { shown: btn.activeFocus; radius: btn.radius + 3 }
}
