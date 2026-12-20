// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Perspicio.UI

// Escolha numa lista longa com busca (linguagens do destaque, codificações). Um menu comum não
// serve para quase 400 linguagens. Campo de busca da biblioteca (SearchField) e itens com a
// mesma medida e o mesmo raio dos itens de menu (36 px, raio 9). As mais usadas vêm primeiro.
GlassDialog {
    id: dlg

    property string title
    property var items: []              // [{ name, label, section, priority }]
    property string current
    signal picked(string name)

    width: 420
    padding: Theme.menuPadding + 10

    readonly property var filtered: {
        const q = field.text.trim().toLowerCase()
        if (q === "") return items
        return items.filter(i => i.label.toLowerCase().includes(q) || i.name.toLowerCase().includes(q)
                                 || (i.section || "").toLowerCase().includes(q))
    }

    function choose(name) {
        close()
        picked(name)
    }

    onAboutToShow: {
        field.text = ""
        list.currentIndex = -1
        field.forceActiveFocus()
    }

    contentItem: ColumnLayout {
        spacing: 10

        Text {
            text: dlg.title
            color: Theme.text
            font.pixelSize: Theme.fontTitle
            font.weight: Font.DemiBold
            Layout.leftMargin: 6
        }
        SearchField {
            id: field
            Layout.fillWidth: true
            placeholderText: qsTr("Buscar")
            Keys.onDownPressed: { list.forceActiveFocus(); list.currentIndex = 0 }
            Keys.onReturnPressed: if (dlg.filtered.length > 0) dlg.choose(dlg.filtered[0].name)
            Keys.onEnterPressed: if (dlg.filtered.length > 0) dlg.choose(dlg.filtered[0].name)
        }
        ListView {
            id: list
            Layout.fillWidth: true
            Layout.preferredHeight: Math.min(360, contentHeight)
            clip: true
            model: dlg.filtered
            boundsBehavior: Flickable.StopAtBounds
            keyNavigationEnabled: true
            ScrollIndicator.vertical: ScrollIndicator {}
            Keys.onReturnPressed: if (currentIndex >= 0) dlg.choose(dlg.filtered[currentIndex].name)
            Keys.onEnterPressed: if (currentIndex >= 0) dlg.choose(dlg.filtered[currentIndex].name)
            delegate: Rectangle {
                id: row
                required property var modelData
                required property int index
                readonly property bool isCurrent: row.modelData.name === dlg.current
                width: ListView.view.width
                height: Theme.menuItemHeight
                radius: Theme.menuItemRadius
                color: (rowHover.hovered || ListView.isCurrentItem) ? Theme.hover : "transparent"
                Accessible.role: Accessible.ListItem
                Accessible.name: row.modelData.label

                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    x: 12
                    width: parent.width - 24 - sectionText.implicitWidth
                    text: (row.isCurrent ? "✓   " : "      ") + row.modelData.label
                    color: Theme.text
                    font.pixelSize: Theme.fontBody
                    elide: Text.ElideRight
                }
                Text {
                    id: sectionText
                    anchors.verticalCenter: parent.verticalCenter
                    anchors.right: parent.right
                    anchors.rightMargin: 12
                    text: row.modelData.section || ""
                    color: Theme.subtext
                    font.pixelSize: Theme.fontCaption
                }
                // Linha entre as mais usadas e o resto
                Rectangle {
                    visible: row.index > 0 && field.text === "" && !row.modelData.priority
                             && dlg.filtered[row.index - 1].priority
                    width: parent.width
                    height: 1
                    color: Theme.border
                }
                HoverHandler { id: rowHover; cursorShape: Qt.PointingHandCursor }
                TapHandler { onTapped: dlg.choose(row.modelData.name) }
            }
        }
        Text {
            visible: dlg.filtered.length === 0
            Layout.leftMargin: 6
            text: qsTr("Nada encontrado")
            color: Theme.subtext
            font.pixelSize: Theme.fontSmall
        }
    }
}
