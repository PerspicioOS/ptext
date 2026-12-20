// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
import QtQuick
import QtQuick.Layouts
import Textus
import Perspicio.UI

// Pesquisa e substituição (Ctrl+F / Ctrl+H): painel flutuante no canto do texto, como a
// pesquisa do Vox, sem janela separada. Enter = próxima, Shift+Enter = anterior, Esc fecha.
GlassPanel {
    id: bar

    property Document document: null
    property var editor: null
    property var viewer: null
    property bool viewerMode: false
    property bool shown: false
    property bool replaceMode: false
    signal closed()
    signal notify(string message)

    readonly property var search: document ? document.search : null
    readonly property bool canReplace: replaceMode && !viewerMode && document !== null && !document.readOnly

    function open(withReplace) {
        replaceMode = withReplace && !viewerMode
        shown = true
        // Texto selecionado (de uma linha só) vira o termo da pesquisa
        const sel = !viewerMode && editor ? editor.selectedText() : ""
        if (sel !== "" && sel.indexOf("\n") < 0 && sel.length < 200)
            field.text = sel
        field.forceActiveFocus()
        field.selectAll()
        apply()
        if (search) search.active = true
    }
    function close() {
        shown = false
        if (search) search.active = false
        closed()
    }
    function apply() {
        if (search) search.setQuery(field.text, caseToggle.checked, wordToggle.checked, regexToggle.checked)
    }
    function next(backward) {
        if (field.text === "") return
        apply()
        if (viewerMode) viewer.findNext(backward)
        else editor.findNext(backward)
    }

    // Trocar de aba com a pesquisa aberta: procura no novo documento
    onDocumentChanged: if (shown && search) { search.active = true; apply() }

    implicitWidth: layout.implicitWidth + 16
    implicitHeight: layout.implicitHeight + 12
    width: implicitWidth
    radius: replaceMode ? Theme.dialogRadius : height / 2
    visible: opacity > 0
    opacity: shown ? 1 : 0
    Behavior on opacity { NumberAnimation { duration: Theme.durationFade } }

    Connections {
        target: bar.search
        function onReplacedAll(count) {
            bar.notify(count === 0 ? qsTr("Nada para substituir.")
                       : count === 1 ? qsTr("1 ocorrência substituída.")
                                     : qsTr("%1 ocorrências substituídas.").arg(count.toLocaleString(Qt.locale(), "f", 0)))
        }
    }

    ColumnLayout {
        id: layout
        anchors.centerIn: parent
        spacing: 6

        RowLayout {
            spacing: Theme.toolbarSpacing

            SearchField {
                id: field
                Layout.preferredWidth: Theme.searchWidth + 60
                placeholderText: qsTr("Localizar")
                onTextChanged: bar.apply()
                Keys.onPressed: event => {
                    if (event.key === Qt.Key_Escape) {
                        bar.close()
                        event.accepted = true
                    } else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
                        bar.next(event.modifiers & Qt.ShiftModifier)
                        event.accepted = true
                    } else if (event.key === Qt.Key_Tab && bar.replaceMode) {
                        replaceField.forceActiveFocus()
                        event.accepted = true
                    }
                }
            }
            Text {
                Layout.minimumWidth: 70
                horizontalAlignment: Text.AlignHCenter
                visible: field.text !== ""
                text: {
                    const s = bar.search
                    if (!s) return ""
                    if (s.error !== "") return qsTr("Erro")
                    if (s.busy && s.count === 0) return qsTr("Procurando…")
                    if (s.count === 0) return qsTr("Nada encontrado")
                    const total = s.count.toLocaleString(Qt.locale(), "f", 0) + (s.partial ? "+" : "")
                    return s.current > 0 ? qsTr("%1 de %2").arg(s.current.toLocaleString(Qt.locale(), "f", 0)).arg(total)
                                         : total
                }
                color: bar.search && bar.search.error !== "" ? Theme.danger : Theme.subtext
                font.pixelSize: Theme.fontSmall
            }
            GlyphToggle {
                id: caseToggle
                glyph: "Aa"
                accessibleName: qsTr("Diferenciar maiúsculas e minúsculas")
                onToggled: c => { checked = c; bar.apply() }
            }
            GlyphToggle {
                id: wordToggle
                glyph: "|ab|"
                accessibleName: qsTr("Palavras completas")
                onToggled: c => { checked = c; bar.apply() }
            }
            GlyphToggle {
                id: regexToggle
                glyph: ".*"
                accessibleName: qsTr("Expressão regular")
                onToggled: c => { checked = c; bar.apply() }
            }
            ToolbarButton {
                glyph: "↑"
                accessibleName: qsTr("Ocorrência anterior")
                enabled: field.text !== ""
                onClicked: bar.next(true)
            }
            ToolbarButton {
                glyph: "↓"
                accessibleName: qsTr("Próxima ocorrência")
                enabled: field.text !== ""
                onClicked: bar.next(false)
            }
            ToolbarButton {
                visible: !bar.viewerMode
                glyph: "⇄"
                accessibleName: qsTr("Substituir")
                onClicked: { bar.replaceMode = !bar.replaceMode; if (bar.replaceMode) replaceField.forceActiveFocus() }
            }
            ToolbarButton {
                glyph: "×"
                accessibleName: qsTr("Fechar pesquisa")
                onClicked: bar.close()
            }
        }

        // Erro da expressão regular (explicação completa)
        Text {
            visible: bar.search !== null && bar.search.error !== "" && field.text !== ""
            Layout.maximumWidth: layout.width
            Layout.leftMargin: 8
            text: bar.search ? bar.search.error : ""
            color: Theme.danger
            font.pixelSize: Theme.fontCaption
            wrapMode: Text.Wrap
        }

        RowLayout {
            visible: bar.canReplace
            spacing: Theme.toolbarSpacing

            SearchField {
                id: replaceField
                Layout.preferredWidth: Theme.searchWidth + 60
                placeholderText: bar.search && bar.search.regex ? qsTr("Substituir por (\\1, \\n…)") : qsTr("Substituir por")
                Keys.onPressed: event => {
                    if (event.key === Qt.Key_Escape) {
                        bar.close()
                        event.accepted = true
                    } else if (event.key === Qt.Key_Return || event.key === Qt.Key_Enter) {
                        bar.editor.replaceCurrent(replaceField.text)
                        event.accepted = true
                    }
                }
            }
            PillButton {
                text: qsTr("Substituir")
                enabled: field.text !== ""
                opacity: enabled ? 1 : Theme.opacityDisabledButton
                onClicked: { bar.apply(); bar.editor.replaceCurrent(replaceField.text) }
            }
            PillButton {
                text: qsTr("Substituir todas")
                enabled: field.text !== ""
                opacity: enabled ? 1 : Theme.opacityDisabledButton
                onClicked: { bar.apply(); bar.search.replaceAll(replaceField.text) }
            }
        }
    }
}
