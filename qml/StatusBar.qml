// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
import QtQuick
import QtQuick.Layouts
import Textus
import Perspicio.UI

// Barra inferior discreta: linha e coluna, palavras e caracteres à esquerda; linguagem,
// codificação e final de linha à direita (clicáveis, para trocar ali mesmo).
Item {
    id: status

    property Document document: null
    property var editor: null
    property var viewer: null
    property bool viewerMode: false
    property real zoom: 0
    signal goToLineRequested()
    signal languageRequested()
    signal encodingRequested(var item)
    signal lineEndingRequested(var item)
    signal zoomResetRequested()

    implicitHeight: 32

    function n(v) { return Number(v).toLocaleString(Qt.locale(), "f", 0) }

    RowLayout {
        anchors.fill: parent
        anchors.leftMargin: 8
        anchors.rightMargin: 12
        spacing: 2
        visible: status.document !== null && (status.document.state === "ready" || status.document.state === "viewer")

        StatusButton {
            text: status.viewerMode
                ? qsTr("Linha %1 de %2").arg(status.n(status.viewer.line)).arg(status.n(status.document.lineCount))
                : qsTr("Ln %1, Col %2").arg(status.n(status.editor.line)).arg(status.n(status.editor.column))
            accessibleName: qsTr("Ir para a linha")
            onClicked: status.goToLineRequested()
        }
        StatusButton {
            clickable: false
            visible: !status.viewerMode && status.editor.selectionLength > 0
            text: qsTr("%1 selecionados").arg(status.n(status.editor.selectionLength))
        }
        StatusButton {
            clickable: false
            text: {
                const d = status.document
                if (!d) return ""
                if (status.viewerMode)
                    return TextusApp.formatSize(d.fileSize)
                return (d.wordCount === 1 ? qsTr("1 palavra") : qsTr("%1 palavras").arg(status.n(d.wordCount)))
                    + "  ·  "
                    + (d.characterCount === 1 ? qsTr("1 caractere") : qsTr("%1 caracteres").arg(status.n(d.characterCount)))
            }
        }
        Item { Layout.fillWidth: true }
        StatusButton {
            visible: status.zoom !== 0
            text: (status.zoom > 0 ? "+" : "") + status.zoom + " pt"
            accessibleName: qsTr("Restaurar tamanho da fonte")
            onClicked: status.zoomResetRequested()
        }
        StatusButton {
            visible: status.document !== null && status.document.readOnly && status.document.state === "viewer"
            clickable: false
            text: qsTr("Somente leitura")
        }
        StatusButton {
            text: status.document ? status.document.languageLabel : ""
            clickable: !status.viewerMode
            accessibleName: qsTr("Linguagem do destaque: %1").arg(text)
            onClicked: status.languageRequested()
        }
        StatusButton {
            id: encodingButton
            text: status.document ? status.document.encodingLabel : ""
            accessibleName: qsTr("Codificação: %1").arg(text)
            onClicked: status.encodingRequested(encodingButton)
        }
        StatusButton {
            id: eolButton
            text: status.document ? status.document.lineEnding : ""
            clickable: !status.viewerMode
            accessibleName: qsTr("Final de linha: %1").arg(text)
            onClicked: status.lineEndingRequested(eolButton)
        }
    }
}
