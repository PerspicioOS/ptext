// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
import QtQuick
import QtQuick.Layouts
import Textus
import Perspicio.UI

// Área do documento atual: avisos (arquivo alterado no disco, somente leitura, arquivo
// grande…), o editor (ou a vista de arquivos grandes), os indicadores de rolagem e os estados
// "abrindo", "erro" e "binário".
Item {
    id: pane

    property Document document: null
    property real zoom: 0
    readonly property bool viewerMode: document !== null && document.state === "viewer"
    readonly property bool editorMode: document !== null && document.state === "ready"
    readonly property alias editor: editor
    readonly property alias viewer: viewer
    readonly property alias searchBar: searchBar
    readonly property int currentLine: viewerMode ? viewer.line : editor.line
    property string dismissedNotice: ""
    property bool focusBlocked: false           // uma janelinha (modal) está aberta

    signal contextMenuRequested(var item, real x, real y)
    signal zoomRequested(int steps)
    signal saveAsRequested()
    signal closeRequested()
    signal pickEncoding(string mode)
    signal notify(string message)

    function focusText() {
        Qt.callLater(() => {
            if (focusBlocked) return
            if (viewerMode) viewer.forceActiveFocus()
            else if (editorMode) editor.forceActiveFocus()
        })
    }

    onDocumentChanged: { dismissedNotice = ""; focusText() }

    // ---------- Aviso do momento (um de cada vez, o mais importante) ----------
    readonly property string notice: {
        const d = document
        if (!d) return ""
        if (d.externalChange === "modified") return "external"
        if (d.externalChange === "deleted") return "deleted"
        if (d.state === "viewer") return d.canEditAnyway ? "viewer" : "viewerOnly"
        if (d.readOnlyReason !== "") return "readonly"
        if (d.state === "ready" && d.largeFile && dismissedNotice !== "large") return "large"
        if (d.state === "ready" && d.mixedLineEndings && dismissedNotice !== "mixed") return "mixed"
        if (d.state === "ready" && d.encodingUncertain && !d.untitled && dismissedNotice !== "encoding") return "encoding"
        return ""
    }

    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        Banner {
            id: banner
            visible: pane.notice !== ""
            Layout.fillWidth: true
            Layout.leftMargin: 10
            Layout.rightMargin: 10
            Layout.bottomMargin: 6
            warning: pane.notice === "external" || pane.notice === "deleted"
            text: {
                const d = pane.document
                if (!d) return ""
                switch (pane.notice) {
                case "external":
                    return d.modified
                        ? qsTr("«%1» foi alterado por outro programa. Você também tem alterações aqui.").arg(d.fileName)
                        : qsTr("«%1» foi alterado por outro programa.").arg(d.fileName)
                case "deleted":
                    return qsTr("«%1» não está mais no disco (foi movido, renomeado ou excluído). Seu texto continua aqui.").arg(d.fileName)
                case "viewer":
                    return qsTr("Arquivo grande (%1): aberto só para leitura, para não travar. Busca e cópia continuam disponíveis.").arg(TextusApp.formatSize(d.fileSize))
                case "viewerOnly":
                    return d.encoding === "ISO-8859-1" && d.fileSize < 32 * 1024 * 1024
                        ? qsTr("Arquivo binário aberto só para leitura. Caracteres de controle aparecem como símbolos.")
                        : qsTr("Arquivo muito grande (%1): disponível só para leitura.").arg(TextusApp.formatSize(d.fileSize))
                case "readonly":
                    return d.readOnlyReason
                case "large":
                    return qsTr("Arquivo grande: o destaque de sintaxe foi desligado para a edição continuar rápida.")
                case "mixed":
                    return qsTr("Este arquivo mistura finais de linha. Ao salvar, todos ficarão como %1.").arg(d.lineEnding)
                case "encoding":
                    return qsTr("A codificação deste arquivo foi deduzida: %1. Se aparecerem caracteres estranhos, escolha outra.").arg(d.encodingLabel)
                }
                return ""
            }

            PillButton {
                visible: pane.notice === "external"
                text: qsTr("Recarregar")
                onClicked: pane.document.reload()
            }
            PillButton {
                visible: pane.notice === "external"
                text: qsTr("Manter o meu")
                onClicked: pane.document.keepLocalVersion()
            }
            PillButton {
                visible: pane.notice === "deleted"
                text: qsTr("Salvar de novo")
                onClicked: pane.document.forceSave()
            }
            PillButton {
                visible: pane.notice === "deleted" || pane.notice === "readonly"
                text: qsTr("Salvar como…")
                onClicked: pane.saveAsRequested()
            }
            PillButton {
                visible: pane.notice === "viewer"
                text: qsTr("Editar mesmo assim")
                onClicked: pane.document.editAnyway()
            }
            PillButton {
                visible: pane.notice === "encoding"
                text: qsTr("Escolher…")
                onClicked: pane.pickEncoding("reopen")
            }
            PillButton {
                visible: pane.notice === "large" || pane.notice === "mixed" || pane.notice === "encoding"
                text: qsTr("Entendi")
                onClicked: pane.dismissedNotice = pane.notice
            }
        }

        Item {
            id: textArea
            Layout.fillWidth: true
            Layout.fillHeight: true

            EditorView {
                id: editor
                anchors.fill: parent
                visible: pane.editorMode
                enabled: visible
                document: pane.document && pane.document.state === "ready" ? pane.document : null
                fontFamily: Settings.fontFamily
                fontPointSize: Math.max(6, Settings.fontSize + pane.zoom)
                lineSpacing: Settings.lineSpacing / 100
                tabWidth: Settings.tabWidth
                insertSpaces: Settings.insertSpaces
                wordWrap: Settings.wordWrap
                showLineNumbers: Settings.lineNumbers
                highlightCurrentLine: Settings.highlightCurrentLine
                showWhitespace: Settings.showWhitespace
                autoIndent: Settings.autoIndent
                syntaxHighlighting: Settings.syntaxHighlighting
                cursorBlink: !Theme.reduceMotion
                darkTheme: Theme.dark
                textColor: Theme.text
                selectionColor: Theme.selected
                currentLineColor: Theme.hover
                gutterColor: Theme.subtext
                cursorColor: Theme.accent
                searchColor: Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, Theme.dark ? 0.24 : 0.14)

                Accessible.role: Accessible.EditableText
                Accessible.name: pane.document ? pane.document.fileName : ""
                Accessible.multiLine: true

                onContextMenuRequested: (x, y) => pane.contextMenuRequested(editor, x, y)
                onZoomRequested: steps => pane.zoomRequested(steps)
                onSearchWrapped: pane.notify(qsTr("Fim do documento: a pesquisa recomeçou do outro lado."))
            }

            LargeFileView {
                id: viewer
                anchors.fill: parent
                visible: pane.viewerMode
                enabled: visible
                document: pane.document && pane.document.state === "viewer" ? pane.document : null
                fontFamily: Settings.fontFamily
                fontPointSize: Math.max(6, Settings.fontSize + pane.zoom)
                tabWidth: Settings.tabWidth
                showLineNumbers: Settings.lineNumbers
                textColor: Theme.text
                gutterColor: Theme.subtext
                selectionColor: Theme.selected
                currentLineColor: Theme.hover
                searchColor: Qt.rgba(Theme.accent.r, Theme.accent.g, Theme.accent.b, Theme.dark ? 0.24 : 0.14)

                Accessible.role: Accessible.Document
                Accessible.name: pane.document ? pane.document.fileName : ""

                onContextMenuRequested: (x, y) => pane.contextMenuRequested(viewer, x, y)
                onZoomRequested: steps => pane.zoomRequested(steps)
                onSearchWrapped: pane.notify(qsTr("Fim do arquivo: a pesquisa recomeçou do outro lado."))
                onCopyTruncated: pane.notify(qsTr("Seleção grande demais: só os primeiros 16 MB foram copiados."))
            }

            // Indicadores de rolagem
            ScrollTrack {
                anchors.right: parent.right
                anchors.top: parent.top
                anchors.bottom: parent.bottom
                anchors.topMargin: 4
                anchors.bottomMargin: 14
                width: 14
                visible: needed && (pane.editorMode || pane.viewerMode)
                position: pane.viewerMode ? viewer.verticalPosition : editor.verticalPosition
                size: pane.viewerMode ? viewer.verticalSize : editor.verticalSize
                onMoved: p => { if (pane.viewerMode) viewer.verticalPosition = p; else editor.verticalPosition = p }
            }
            ScrollTrack {
                horizontal: true
                anchors.left: parent.left
                anchors.right: parent.right
                anchors.bottom: parent.bottom
                anchors.leftMargin: 60
                anchors.rightMargin: 18
                height: 14
                visible: needed && (pane.editorMode || pane.viewerMode)
                position: pane.viewerMode ? viewer.horizontalPosition : editor.horizontalPosition
                size: pane.viewerMode ? viewer.horizontalSize : editor.horizontalSize
                onMoved: p => { if (pane.viewerMode) viewer.horizontalPosition = p; else editor.horizontalPosition = p }
            }

            // Abrindo
            Column {
                anchors.centerIn: parent
                spacing: 12
                visible: pane.document !== null && pane.document.state === "loading"
                Text {
                    anchors.horizontalCenter: parent.horizontalCenter
                    text: pane.document ? qsTr("Abrindo «%1»…").arg(pane.document.fileName) : ""
                    color: Theme.subtext
                    font.pixelSize: Theme.fontLarge
                }
                GlassProgressBar {
                    anchors.horizontalCenter: parent.horizontalCenter
                    width: 240
                    running: visible
                    value: pane.document && pane.document.progress > 0 ? pane.document.progress : -1
                }
            }

            // Erro ao abrir / arquivo binário
            EmptyState {
                anchors.centerIn: parent
                width: Math.min(parent.width - 40, 440)
                visible: pane.document !== null && (pane.document.state === "error" || pane.document.state === "binary")
                iconSource: pane.document && pane.document.state === "binary" ? "image://icon/application-octet-stream"
                                                                              : "image://icon/dialog-error"
                title: pane.document && pane.document.state === "binary" ? qsTr("Este arquivo não parece ser texto")
                                                                         : qsTr("Não foi possível abrir")
                message: pane.document
                    ? (pane.document.state === "binary"
                        ? qsTr("«%1» tem conteúdo binário (como uma imagem ou um programa). Editá-lo como texto poderia estragá-lo.").arg(pane.document.fileName)
                        : pane.document.errorText)
                    : ""
                actionText: pane.document && pane.document.state === "binary" ? qsTr("Ver mesmo assim (só leitura)") : ""
                error: pane.document !== null && pane.document.state === "error"
                onActionTriggered: pane.document.openBinaryAnyway()
            }

            SearchBar {
                id: searchBar
                anchors.top: parent.top
                anchors.right: parent.right
                anchors.topMargin: 6
                anchors.rightMargin: 19
                document: pane.document
                editor: editor
                viewer: viewer
                viewerMode: pane.viewerMode
                onClosed: pane.focusText()
                onNotify: message => pane.notify(message)
            }
        }
    }
}
