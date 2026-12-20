// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls.Basic
import QtQuick.Layouts
import Textus
import Perspicio.UI

// Ao abrir depois de uma falha (ou de faltar energia): oferece recuperar os documentos que
// não tinham sido salvos. Os arquivos originais não foram alterados.
GlassDialog {
    id: dlg

    width: 460
    closePolicy: Popup.NoAutoClose

    contentItem: ColumnLayout {
        spacing: 12

        Text {
            text: qsTr("Recuperar documentos?")
            color: Theme.text
            font.pixelSize: Theme.fontTitle
            font.weight: Font.DemiBold
            Layout.fillWidth: true
        }
        Text {
            text: Recovery.pending.length === 1
                ? qsTr("O Textus foi fechado de forma inesperada e havia um documento com alterações não salvas.")
                : qsTr("O Textus foi fechado de forma inesperada e havia %1 documentos com alterações não salvas.").arg(Recovery.pending.length)
            color: Theme.subtext
            font.pixelSize: Theme.fontBody
            Layout.fillWidth: true
            wrapMode: Text.Wrap
        }
        Rectangle {
            Layout.fillWidth: true
            implicitHeight: Math.min(200, column.implicitHeight + 16)
            radius: Theme.itemRadius
            color: Theme.fieldBg
            clip: true
            Flickable {
                anchors.fill: parent
                anchors.margins: 8
                contentHeight: column.implicitHeight
                boundsBehavior: Flickable.StopAtBounds
                Column {
                    id: column
                    width: parent.width
                    spacing: 6
                    Repeater {
                        model: Recovery.pending
                        delegate: Column {
                            id: entry
                            required property var modelData
                            width: column.width
                            Text {
                                width: parent.width
                                text: entry.modelData.title
                                color: Theme.text
                                font.pixelSize: Theme.fontBody
                                elide: Text.ElideMiddle
                            }
                            Text {
                                width: parent.width
                                text: (entry.modelData.path ? TextusApp.displayPath(entry.modelData.path) + "  ·  " : "")
                                      + qsTr("cópia de %1").arg(Qt.formatDateTime(entry.modelData.savedAt, "dd/MM/yyyy HH:mm"))
                                color: Theme.subtext
                                font.pixelSize: Theme.fontCaption
                                elide: Text.ElideMiddle
                            }
                        }
                    }
                }
            }
        }
        Text {
            text: qsTr("Os arquivos originais não foram alterados.")
            color: Theme.subtext
            font.pixelSize: Theme.fontSmall
            Layout.fillWidth: true
            wrapMode: Text.Wrap
        }
        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: 6
            spacing: 8
            PillButton {
                text: qsTr("Descartar")
                onClicked: { dlg.close(); Recovery.discardPending() }
            }
            Item { Layout.fillWidth: true }
            PillButton {
                id: restoreButton
                text: qsTr("Recuperar")
                primary: true
                onClicked: { dlg.close(); Recovery.restorePending() }
            }
        }
    }
    onAboutToShow: restoreButton.forceActiveFocus()
}
