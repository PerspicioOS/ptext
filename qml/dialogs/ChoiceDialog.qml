// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
import QtQuick
import QtQuick.Layouts
import Perspicio.UI

// Pergunta com três respostas: "Salvar / Não salvar / Cancelar" ao fechar com alterações, e
// "Sobrescrever / Recarregar / Cancelar" quando o arquivo mudou no disco.
//
// Montado sobre o GlassDialog da Perspicio UI, com o mesmo texto e os mesmos botões do
// ConfirmDialog (que só tem duas respostas). A resposta extra fica à esquerda, separada,
// para não ser clicada por engano. Candidato à biblioteca (veja docs/PERSPICIO-UI.md).
GlassDialog {
    id: dlg

    property string title
    property string message
    property string acceptText: qsTr("Salvar")
    property string alternativeText: qsTr("Não salvar")
    property string cancelText: qsTr("Cancelar")
    property bool alternativeDanger: true
    property bool acceptDanger: false
    signal accepted()
    signal alternative()
    signal canceled()

    property bool answered: false
    onOpened: answered = false
    // Esc ou clique fora = cancelar
    onClosed: if (!answered) canceled()

    function answer(fn) {
        answered = true
        close()
        fn()
    }

    width: 440

    contentItem: ColumnLayout {
        spacing: 12

        Text {
            text: dlg.title
            color: Theme.text
            font.pixelSize: Theme.fontTitle
            font.weight: Font.DemiBold
            Layout.fillWidth: true
            wrapMode: Text.Wrap
        }
        Text {
            text: dlg.message
            visible: text !== ""
            color: Theme.subtext
            font.pixelSize: Theme.fontBody
            Layout.fillWidth: true
            wrapMode: Text.Wrap
        }
        RowLayout {
            Layout.fillWidth: true
            Layout.topMargin: 6
            spacing: 8
            PillButton {
                visible: dlg.alternativeText !== ""
                text: dlg.alternativeText
                onClicked: dlg.answer(() => dlg.alternative())
            }
            Item { Layout.fillWidth: true }
            PillButton { text: dlg.cancelText; onClicked: dlg.answer(() => dlg.canceled()) }
            PillButton {
                id: acceptButton
                text: dlg.acceptText
                primary: true
                danger: dlg.acceptDanger
                onClicked: dlg.answer(() => dlg.accepted())
            }
        }
    }
    onAboutToShow: acceptButton.forceActiveFocus()
}
