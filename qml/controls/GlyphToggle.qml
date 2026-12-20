// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
import QtQuick
import Perspicio.UI

// Botão liga/desliga com texto curto ("Aa", ".*"), para as opções da pesquisa.
// Mesmo formato do ToolbarButton (34 × 34, raio 10, hover); ligado = fundo "selected" (a cor
// das abas e itens atuais). Candidato à Perspicio UI (veja docs/PERSPICIO-UI.md).
Rectangle {
    id: btn

    property string glyph
    property bool checked: false
    property string accessibleName: glyph
    signal toggled(bool checked)

    implicitWidth: Theme.toolbarButtonSize
    implicitHeight: Theme.toolbarButtonSize
    radius: Theme.itemRadius
    color: checked ? Theme.selected : (hover.hovered ? Theme.hover : "transparent")

    activeFocusOnTab: true
    Accessible.role: Accessible.CheckBox
    Accessible.name: accessibleName
    Accessible.checkable: true
    Accessible.checked: checked
    Keys.onPressed: event => {
        if (event.key === Qt.Key_Space || event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
            btn.toggled(!btn.checked)
            event.accepted = true
        }
    }

    Text {
        anchors.centerIn: parent
        text: btn.glyph
        color: Theme.text
        opacity: btn.checked ? 1 : Theme.opacityControlIdle
        font.pixelSize: Theme.fontSmall
        font.weight: Font.DemiBold
    }

    HoverHandler { id: hover; cursorShape: Qt.PointingHandCursor }
    TapHandler { onTapped: btn.toggled(!btn.checked) }
    FocusRing { shown: btn.activeFocus; radius: btn.radius + 3 }
}
