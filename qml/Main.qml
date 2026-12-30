// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Dialogs
import QtQuick.Layouts
import PText
import Perspicio.UI

// Janela do PText: barra superior compacta (nome do documento, novo documento, menu, botões
// de janela), barra de abas (com dois documentos ou mais), área de edição e barra de status.
// Sem tela de boas-vindas: abre pronto para escrever.
GlassWindow {
    id: win

    readonly property Document doc: Documents.current
    property real zoom: 0
    property bool forceClose: false
    readonly property bool modalOpen: unsavedDialog.opened || conflictDialog.opened || problemDialog.opened
                                      || picker.opened || goToDialog.opened || recoveryDialog.opened
                                      || aboutDialog.opened || openDialog.visible || saveDialog.visible
    readonly property real glassAlpha: Theme.blur && Settings.blur
                                       ? Settings.opacity / 100 : Math.max(0.95, Settings.opacity / 100)
    readonly property var activeView: pane.viewerMode ? pane.viewer : pane.editor

    visible: true
    width: 960
    height: 640
    minimumWidth: 480
    minimumHeight: 300
    title: doc ? doc.fileName + (doc.modified ? " •" : "") + " — PText" : "PText"
    frameColor: Qt.rgba(Theme.windowBg.r, Theme.windowBg.g, Theme.windowBg.b, glassAlpha)

    Binding { target: Theme; property: "scheme"; value: Settings.theme }
    Binding { target: Theme; property: "reduceTransparency"; value: !Settings.blur }

    Component.onCompleted: {
        if (Recovery.pending.length > 0)
            recoveryDialog.open()
        else
            pane.focusText()
        Qt.callLater(goToRequestedLine)
    }
    onActiveChanged: if (active) { Documents.checkAllOnDisk(); if (!modalOpen) pane.focusText() }

    Connections {
        target: Documents
        function onCurrentChanged() { pane.focusText(); Qt.callLater(win.goToRequestedLine) }
        function onLineRequested() { Qt.callLater(win.goToRequestedLine) }
    }
    Connections {
        target: win.doc
        function onStateChanged() { Qt.callLater(win.goToRequestedLine) }
    }
    Connections {
        target: PTextApp
        function onNotify(message) { toast.show(message) }
    }

    // Pedido de "ptext --line", atendido quando o texto já está na tela
    function goToRequestedLine() {
        if (!pane.viewerMode && !pane.editorMode)
            return
        const line = Documents.takeLine(win.doc)
        if (line > 0)
            win.activeView.goToLine(line)
    }

    // ---------- Arquivos ----------
    function newDocument() { Documents.newDocument() }
    function openFiles() {
        openDialog.currentFolder = PTextApp.folderUrl(doc ? doc.filePath : "")
        openDialog.open()
    }

    // Salva e chama done(ok). Trata: sem nome (Salvar como), alterado no disco, codificação que
    // não aceita algum caractere, somente leitura.
    function saveDocument(d, done) {
        if (!d) return
        const handler = function(ok, status, message) {
            d.saveFinished.disconnect(handler)
            win.handleSaveResult(d, ok, status, message, done)
        }
        d.saveFinished.connect(handler)
        d.save()
    }
    function handleSaveResult(d, ok, status, message, done) {
        if (ok) { if (done) done(true); return }
        switch (status) {
        case "needPath":
            saveAs(d, done)
            return
        case "readonly":
        case "lossy":
            toast.show(message)
            saveAs(d, done)
            return
        case "conflict":
            conflictDialog.target = d
            conflictDialog.done = done
            conflictDialog.title = qsTr("«%1» mudou no disco").arg(d.fileName)
            conflictDialog.message = qsTr("Outro programa alterou o arquivo depois que ele foi aberto aqui. Sobrescrever apaga a versão do disco; recarregar descarta o que você escreveu.")
            conflictDialog.open()
            return
        case "encoding":
            problemDialog.target = d
            problemDialog.done = done
            problemDialog.title = qsTr("Não dá para salvar em %1").arg(d.encodingLabel)
            problemDialog.message = message
            problemDialog.open()
            return
        default:
            toast.show(message)
            if (done) done(false)
        }
    }
    function saveAs(d, done) {
        saveDialog.target = d
        saveDialog.done = done
        saveDialog.currentFolder = PTextApp.folderUrl(d.filePath)
        saveDialog.selectedFile = PTextApp.pathToUrl(
            (d.filePath !== "" ? d.filePath : PTextApp.urlToPath(saveDialog.currentFolder) + "/" + d.fileName + ".txt"))
        saveDialog.open()
    }
    function saveAll() {
        const list = Documents.modifiedDocuments()
        const step = () => {
            if (list.length === 0) return
            const d = list.shift()
            if (d.state !== "ready") { step(); return }
            Documents.currentIndex = Documents.indexOf(d)
            saveDocument(d, ok => { if (ok) step() })
        }
        step()
    }

    // ---------- Fechar (pergunta antes de perder alterações) ----------
    property var closeQueue: []
    property var closeTargets: []
    property string closeMode: ""

    function requestClose(d) {
        if (!d) return
        closeMode = "tab"
        closeTargets = [d]
        closeQueue = d.modified ? [d] : []
        processCloseQueue()
    }
    function requestCloseOthers(keep) {
        closeMode = "all"
        closeTargets = Documents.documents.filter(x => x !== keep)
        closeQueue = closeTargets.filter(x => x.modified)
        processCloseQueue()
    }
    function requestCloseAll() {
        closeMode = "all"
        closeTargets = Documents.documents.slice()
        closeQueue = closeTargets.filter(x => x.modified)
        processCloseQueue()
    }
    function processCloseQueue() {
        if (closeQueue.length === 0) {
            const mode = closeMode
            closeMode = ""
            if (mode === "quit") {
                forceClose = true
                win.close()
            } else {
                for (const t of closeTargets)
                    Documents.closeDocument(t)
            }
            closeTargets = []
            return
        }
        const d = closeQueue[0]
        Documents.currentIndex = Documents.indexOf(d)
        unsavedDialog.target = d
        unsavedDialog.title = qsTr("Salvar as alterações em «%1»?").arg(d.fileName)
        unsavedDialog.message = qsTr("Se não salvar, as alterações serão perdidas.")
        unsavedDialog.open()
    }
    function abortClose() {
        closeQueue = []
        closeTargets = []
        closeMode = ""
        pane.focusText()
    }

    onClosing: close => {
        if (forceClose) return
        const modified = Documents.modifiedDocuments()
        if (modified.length === 0) return
        close.accepted = false
        closeMode = "quit"
        closeTargets = []
        closeQueue = modified
        processCloseQueue()
    }

    // ---------- Edição e exibição ----------
    function zoomBy(steps) { zoom = Math.max(6 - Settings.fontSize, Math.min(48 - Settings.fontSize, zoom + steps)) }
    function toggleFullScreen() { if (fullScreen) showNormal(); else showFullScreen() }
    function openSearch(withReplace) { pane.searchBar.open(withReplace) }
    function goToLine() {
        if (!doc) return
        goToDialog.placeholderText = qsTr("Linha (1 a %1) ou linha:coluna").arg(doc.lineCount.toLocaleString(Qt.locale(), "f", 0))
        goToDialog.openWith(qsTr("Ir para a linha"), "", qsTr("Ir"), true)
    }
    function pickLanguage() {
        if (!doc || pane.viewerMode) return
        picker.mode = "language"
        picker.title = qsTr("Linguagem do destaque")
        const list = PTextApp.languages()
        list.unshift({ name: "", label: qsTr("Automática (pelo nome e pelo conteúdo)"), section: "", priority: true })
        picker.items = list
        picker.current = doc.languageAutomatic ? "" : (doc.language === "" ? "None" : doc.language)
        picker.open()
    }
    function pickEncoding(mode) {
        if (!doc) return
        picker.mode = mode
        picker.title = mode === "reopen" ? qsTr("Reabrir com a codificação") : qsTr("Converter ao salvar para")
        picker.items = PTextApp.encodings()
        picker.current = doc.encoding
        picker.open()
    }
    function reloadDocument() {
        if (!doc || doc.untitled) return
        if (doc.modified) {
            problemDialog.target = doc
            problemDialog.done = null
            problemDialog.mode = "reload"
            problemDialog.title = qsTr("Recarregar «%1»?").arg(doc.fileName)
            problemDialog.message = qsTr("As alterações feitas aqui serão descartadas e o arquivo será lido de novo do disco.")
            problemDialog.open()
        } else {
            doc.reload()
        }
    }

    // ---------- Atalhos ----------
    component Action: Shortcut {
        enabled: !win.modalOpen
        context: Qt.WindowShortcut
    }
    Action { sequence: "Ctrl+N"; onActivated: win.newDocument() }
    Action { sequence: "Ctrl+O"; onActivated: win.openFiles() }
    Action { sequence: "Ctrl+S"; onActivated: win.saveDocument(win.doc, null) }
    Action { sequence: "Ctrl+Shift+S"; onActivated: if (win.doc && win.doc.state === "ready") win.saveAs(win.doc, null) }
    Action { sequence: "Ctrl+Alt+S"; onActivated: win.saveAll() }
    Action { sequence: "Ctrl+W"; onActivated: win.requestClose(win.doc) }
    Action { sequence: "Ctrl+Shift+T"; onActivated: Documents.reopenClosed() }
    Action { sequence: "Ctrl+Q"; onActivated: win.close() }
    Action { sequence: "Ctrl+F"; onActivated: win.openSearch(false) }
    Action { sequence: "Ctrl+H"; onActivated: win.openSearch(true) }
    Action { sequence: "Ctrl+G"; onActivated: win.goToLine() }
    Action { sequences: ["F3"]; onActivated: pane.searchBar.shown ? pane.searchBar.next(false) : win.openSearch(false) }
    Action { sequences: ["Shift+F3"]; onActivated: pane.searchBar.shown ? pane.searchBar.next(true) : win.openSearch(false) }
    Action { sequences: ["Ctrl+Tab", "Ctrl+PgDown"]
             onActivated: Documents.currentIndex = (Documents.currentIndex + 1) % Documents.count }
    Action { sequences: ["Ctrl+Shift+Tab", "Ctrl+Shift+Backtab", "Ctrl+PgUp"]
             onActivated: Documents.currentIndex = (Documents.currentIndex - 1 + Documents.count) % Documents.count }
    Action { sequences: ["Ctrl++", "Ctrl+=", "Ctrl+Shift++"]; onActivated: win.zoomBy(1) }
    Action { sequence: "Ctrl+-"; onActivated: win.zoomBy(-1) }
    Action { sequence: "Ctrl+0"; onActivated: win.zoom = 0 }
    Action { sequence: "F11"; onActivated: win.toggleFullScreen() }
    // Edição de linhas (só no editor)
    Action { sequence: "Ctrl+Shift+D"; enabled: !win.modalOpen && pane.editorMode; onActivated: pane.editor.duplicateLines() }
    Action { sequence: "Ctrl+Shift+K"; enabled: !win.modalOpen && pane.editorMode; onActivated: pane.editor.deleteLines() }
    Action { sequence: "Alt+Up"; enabled: !win.modalOpen && pane.editorMode; onActivated: pane.editor.moveLines(true) }
    Action { sequence: "Alt+Down"; enabled: !win.modalOpen && pane.editorMode; onActivated: pane.editor.moveLines(false) }
    Action { sequence: "Ctrl+]"; enabled: !win.modalOpen && pane.editorMode; onActivated: pane.editor.indent() }
    Action { sequence: "Ctrl+["; enabled: !win.modalOpen && pane.editorMode; onActivated: pane.editor.unindent() }
    Action { sequence: "Ctrl+U"; enabled: !win.modalOpen && pane.editorMode; onActivated: pane.editor.changeCase(true) }
    Action { sequence: "Ctrl+Shift+U"; enabled: !win.modalOpen && pane.editorMode; onActivated: pane.editor.changeCase(false) }
    Shortcut {
        sequence: "Escape"
        enabled: !win.modalOpen && (pane.searchBar.shown || win.fullScreen)
        onActivated: pane.searchBar.shown ? pane.searchBar.close() : win.showNormal()
    }

    // ---------- Menus ----------
    component Entry: GlassMenuItem {}

    GlassMenu {
        id: mainMenu
        onClosed: pane.focusText()
        Entry { text: qsTr("Novo documento"); onTriggered: win.newDocument() }
        Entry { text: qsTr("Abrir…"); onTriggered: win.openFiles() }
        GlassMenu {
            id: recentMenu
            title: qsTr("Abrir recente")
            enabled: Documents.recentFiles.length > 0
            Instantiator {
                model: Documents.recentFiles
                delegate: GlassMenuItem {
                    id: recentItem
                    required property string modelData
                    text: recentItem.modelData.split("/").pop() + "   ·   " + PTextApp.displayPath(recentItem.modelData.substring(0, recentItem.modelData.lastIndexOf("/")))
                    onTriggered: {
                        if (PTextApp.fileExists(recentItem.modelData)) Documents.openFile(recentItem.modelData)
                        else { toast.show(qsTr("O arquivo não existe mais.")); Documents.removeRecent(recentItem.modelData) }
                    }
                }
                onObjectAdded: (index, object) => recentMenu.insertItem(index, object)
                onObjectRemoved: (index, object) => recentMenu.removeItem(object)
            }
            GlassMenuSeparator {}
            Entry { text: qsTr("Limpar lista"); onTriggered: Documents.clearRecentFiles() }
        }
        GlassMenuSeparator {}
        Entry { text: qsTr("Salvar"); enabled: win.doc !== null && win.doc.state === "ready"; onTriggered: win.saveDocument(win.doc, null) }
        Entry { text: qsTr("Salvar como…"); enabled: win.doc !== null && win.doc.state === "ready"; onTriggered: win.saveAs(win.doc, null) }
        GlassMenuSeparator {}
        Entry { text: qsTr("Localizar e substituir…"); onTriggered: win.openSearch(pane.editorMode) }
        Entry { text: qsTr("Ir para a linha…"); onTriggered: win.goToLine() }
        GlassMenuSeparator {}
        GlassMenu {
            title: qsTr("Editar")
            enabled: pane.editorMode
            Entry { text: qsTr("Desfazer"); enabled: pane.editor.canUndo; onTriggered: pane.editor.undo() }
            Entry { text: qsTr("Refazer"); enabled: pane.editor.canRedo; onTriggered: pane.editor.redo() }
            GlassMenuSeparator {}
            Entry { text: qsTr("Duplicar linha"); onTriggered: pane.editor.duplicateLines() }
            Entry { text: qsTr("Excluir linha"); onTriggered: pane.editor.deleteLines() }
            Entry { text: qsTr("Mover linha para cima"); onTriggered: pane.editor.moveLines(true) }
            Entry { text: qsTr("Mover linha para baixo"); onTriggered: pane.editor.moveLines(false) }
            GlassMenuSeparator {}
            Entry { text: qsTr("Aumentar indentação"); onTriggered: pane.editor.indent() }
            Entry { text: qsTr("Diminuir indentação"); onTriggered: pane.editor.unindent() }
            GlassMenuSeparator {}
            Entry { text: qsTr("MAIÚSCULAS"); onTriggered: pane.editor.changeCase(true) }
            Entry { text: qsTr("minúsculas"); onTriggered: pane.editor.changeCase(false) }
            GlassMenuSeparator {}
            Entry {
                text: qsTr("Remover espaços no fim das linhas")
                onTriggered: {
                    const n = pane.editor.trimTrailingWhitespace()
                    toast.show(n === 0 ? qsTr("Nenhuma linha tinha espaços no fim.") : qsTr("%1 linha(s) ajustada(s).").arg(n))
                }
            }
            Entry {
                text: qsTr("Tabulações em espaços")
                onTriggered: {
                    const n = pane.editor.tabsToSpaces()
                    toast.show(n === 0 ? qsTr("Nenhuma tabulação encontrada.") : qsTr("%1 linha(s) convertida(s).").arg(n))
                }
            }
        }
        GlassMenu {
            title: qsTr("Exibir")
            Entry { text: (Settings.wordWrap ? "✓   " : "      ") + qsTr("Quebra automática de linhas"); onTriggered: Settings.wordWrap = !Settings.wordWrap }
            Entry { text: (Settings.lineNumbers ? "✓   " : "      ") + qsTr("Numeração de linhas"); onTriggered: Settings.lineNumbers = !Settings.lineNumbers }
            Entry { text: (Settings.highlightCurrentLine ? "✓   " : "      ") + qsTr("Destacar a linha atual"); onTriggered: Settings.highlightCurrentLine = !Settings.highlightCurrentLine }
            Entry { text: (Settings.showWhitespace ? "✓   " : "      ") + qsTr("Mostrar espaços e tabulações"); onTriggered: Settings.showWhitespace = !Settings.showWhitespace }
            GlassMenuSeparator {}
            Entry { text: qsTr("Aumentar fonte"); onTriggered: win.zoomBy(1) }
            Entry { text: qsTr("Diminuir fonte"); onTriggered: win.zoomBy(-1) }
            Entry { text: qsTr("Restaurar fonte"); enabled: win.zoom !== 0; onTriggered: win.zoom = 0 }
            GlassMenuSeparator {}
            Entry { text: win.fullScreen ? qsTr("Sair da tela cheia") : qsTr("Tela cheia"); onTriggered: win.toggleFullScreen() }
        }
        GlassMenu {
            title: qsTr("Abas e arquivos")
            Entry { text: qsTr("Salvar todos"); onTriggered: win.saveAll() }
            Entry { text: qsTr("Recarregar do disco"); enabled: win.doc !== null && !win.doc.untitled; onTriggered: win.reloadDocument() }
            GlassMenuSeparator {}
            Entry { text: qsTr("Reabrir aba fechada"); enabled: Documents.canReopenClosed; onTriggered: Documents.reopenClosed() }
            Entry { text: qsTr("Fechar aba"); onTriggered: win.requestClose(win.doc) }
            Entry { text: qsTr("Fechar todas"); onTriggered: win.requestCloseAll() }
        }
        GlassMenuSeparator {}
        Entry { text: qsTr("Configurações…"); onTriggered: PTextApp.openSettings() }
        Entry { text: qsTr("Sobre o PText"); onTriggered: aboutDialog.open() }
        GlassMenuSeparator {}
        Entry { text: qsTr("Sair"); onTriggered: win.close() }
    }

    GlassMenu {
        id: contextMenu
        property var view: null
        onClosed: pane.focusText()
        Entry { text: qsTr("Desfazer"); visible: pane.editorMode; enabled: pane.editor.canUndo; onTriggered: pane.editor.undo() }
        Entry { text: qsTr("Refazer"); visible: pane.editorMode; enabled: pane.editor.canRedo; onTriggered: pane.editor.redo() }
        GlassMenuSeparator { visible: pane.editorMode }
        Entry { text: qsTr("Recortar"); visible: pane.editorMode; enabled: pane.editor.hasSelection; onTriggered: pane.editor.cut() }
        Entry { text: qsTr("Copiar"); enabled: pane.viewerMode || pane.editor.hasSelection; onTriggered: win.activeView.copy() }
        Entry { text: qsTr("Colar"); visible: pane.editorMode; onTriggered: pane.editor.paste() }
        GlassMenuSeparator {}
        Entry { text: qsTr("Selecionar tudo"); onTriggered: win.activeView.selectAll() }
        GlassMenuSeparator {}
        Entry { text: qsTr("Localizar…"); onTriggered: win.openSearch(false) }
        GlassMenuSeparator { visible: win.fullScreen }
        Entry { text: qsTr("Sair da tela cheia"); visible: win.fullScreen; onTriggered: win.showNormal() }
    }

    GlassMenu {
        id: tabMenu
        property Document target: null
        onClosed: pane.focusText()
        Entry { text: qsTr("Fechar aba"); onTriggered: win.requestClose(tabMenu.target) }
        Entry { text: qsTr("Fechar as outras"); enabled: Documents.count > 1; onTriggered: win.requestCloseOthers(tabMenu.target) }
        GlassMenuSeparator { visible: tabMenu.target !== null && !tabMenu.target.untitled }
        Entry {
            text: qsTr("Abrir a pasta do arquivo")
            visible: tabMenu.target !== null && !tabMenu.target.untitled
            onTriggered: Qt.openUrlExternally(PTextApp.folderUrl(tabMenu.target.filePath))
        }
    }

    GlassMenu {
        id: encodingMenu
        onClosed: pane.focusText()
        Entry {
            text: qsTr("Reabrir com codificação…")
            enabled: win.doc !== null && !win.doc.untitled
            onTriggered: win.pickEncoding("reopen")
        }
        Entry {
            text: qsTr("Converter ao salvar…")
            enabled: win.doc !== null && win.doc.state === "ready"
            onTriggered: win.pickEncoding("save")
        }
        GlassMenuSeparator { visible: bomItem.visible }
        Entry {
            id: bomItem
            visible: win.doc !== null && win.doc.state === "ready" && win.doc.encoding.startsWith("UTF-")
            text: (win.doc && win.doc.bom ? "✓   " : "      ") + qsTr("Incluir BOM")
            onTriggered: {
                const r = win.doc.setSaveEncoding(win.doc.encoding, !win.doc.bom)
                if (r !== "") toast.show(r)
            }
        }
    }

    GlassMenu {
        id: eolMenu
        onClosed: pane.focusText()
        Repeater {
            model: [
                { value: "LF", text: qsTr("LF — Linux") },
                { value: "CRLF", text: qsTr("CRLF — Windows") },
                { value: "CR", text: qsTr("CR — Mac antigo") }
            ]
            delegate: GlassMenuItem {
                id: eolItem
                required property var modelData
                text: (win.doc && win.doc.lineEnding === eolItem.modelData.value && !win.doc.mixedLineEndings ? "✓   " : "      ")
                      + eolItem.modelData.text
                onTriggered: win.doc.setLineEndingName(eolItem.modelData.value)
            }
        }
    }

    // ---------- Janelinhas ----------
    ChoiceDialog {
        id: unsavedDialog
        property Document target: null
        acceptText: qsTr("Salvar")
        alternativeText: qsTr("Não salvar")
        onAccepted: win.saveDocument(target, ok => {
            if (ok) { win.closeQueue.shift(); win.processCloseQueue() } else win.abortClose()
        })
        onAlternative: { win.closeQueue.shift(); win.processCloseQueue() }
        onCanceled: win.abortClose()
    }

    ChoiceDialog {
        id: conflictDialog
        property Document target: null
        property var done: null
        acceptText: qsTr("Sobrescrever")
        acceptDanger: true
        alternativeText: qsTr("Recarregar")
        onAccepted: {
            const d = target, cb = done
            const handler = function(ok, status, message) {
                d.saveFinished.disconnect(handler)
                win.handleSaveResult(d, ok, status, message, cb)
            }
            d.saveFinished.connect(handler)
            d.forceSave()
        }
        onAlternative: { target.reload(); if (done) done(false) }
        onCanceled: if (done) done(false)
    }

    ChoiceDialog {
        id: problemDialog
        property Document target: null
        property var done: null
        property string mode: "encoding"          // encoding, reload, reopen
        property string encoding
        alternativeText: ""
        acceptText: mode === "encoding" ? qsTr("Salvar em UTF-8") : mode === "reload" ? qsTr("Recarregar") : qsTr("Reabrir")
        acceptDanger: mode !== "encoding"
        onAccepted: {
            if (mode === "encoding") {
                target.setSaveEncoding("UTF-8", false)
                win.saveDocument(target, done)
            } else if (mode === "reload") {
                target.reload()
            } else {
                target.reloadWithEncoding(encoding)
            }
            mode = "encoding"
        }
        onCanceled: { mode = "encoding"; if (done) done(false) }
    }

    ListPickerDialog {
        id: picker
        property string mode
        onPicked: name => {
            if (!win.doc) return
            if (mode === "language") {
                win.doc.setLanguageName(name)
            } else if (mode === "save") {
                const r = win.doc.setSaveEncoding(name, name.startsWith("UTF-") && win.doc.bom)
                if (r !== "") toast.show(r)
            } else if (mode === "reopen") {
                if (win.doc.modified) {
                    problemDialog.target = win.doc
                    problemDialog.done = null
                    problemDialog.mode = "reopen"
                    problemDialog.encoding = name
                    problemDialog.title = qsTr("Reabrir como %1?").arg(name)
                    problemDialog.message = qsTr("As alterações feitas aqui serão descartadas.")
                    problemDialog.open()
                } else {
                    win.doc.reloadWithEncoding(name)
                }
            }
        }
        onClosed: pane.focusText()
    }

    TextInputDialog {
        id: goToDialog
        onSubmitted: value => {
            const parts = value.split(/[:,\s]+/)
            const line = parseInt(parts[0])
            const col = parts.length > 1 ? parseInt(parts[1]) : 1
            if (isNaN(line)) { toast.show(qsTr("Digite um número de linha.")); return }
            if (pane.viewerMode) pane.viewer.goToLine(line)
            else pane.editor.goToLine(line, isNaN(col) ? 1 : col)
        }
        onClosed: pane.focusText()
    }

    RecoveryDialog {
        id: recoveryDialog
        onClosed: pane.focusText()
    }

    AboutDialog {
        id: aboutDialog
        appName: "PText"
        version: PTextApp.version
        iconSource: "qrc:/ptext/icons/ptext.svg"
        description: qsTr("Editor de texto do Perspicio OS")
        details: qsTr("Software livre · Licença MIT\nSem anúncios, sem rastreamento, funciona sem internet.")
        onClosed: pane.focusText()
    }

    FileDialog {
        id: openDialog
        title: qsTr("Abrir")
        fileMode: FileDialog.OpenFiles
        nameFilters: [qsTr("Todos os arquivos (*)"), qsTr("Arquivos de texto (*.txt *.md *.log)")]
        onAccepted: {
            const list = []
            for (const u of selectedFiles) list.push(u.toString())
            Documents.openFiles(list)
        }
    }

    FileDialog {
        id: saveDialog
        property Document target: null
        property var done: null
        title: qsTr("Salvar como")
        fileMode: FileDialog.SaveFile
        onAccepted: {
            const d = target, cb = done
            const handler = function(ok, status, message) {
                d.saveFinished.disconnect(handler)
                win.handleSaveResult(d, ok, status, message, cb)
            }
            d.saveFinished.connect(handler)
            d.saveAs(selectedFile.toString())
        }
        onRejected: if (done) done(false)
    }

    // ---------- Janela ----------
    ColumnLayout {
        anchors.fill: parent
        spacing: 0

        TitleBar {
            id: titleBar
            leftMargin: 18

            Row {
                Layout.fillWidth: true
                spacing: 8
                clip: true
                Text {
                    id: titleText
                    anchors.verticalCenter: parent.verticalCenter
                    width: Math.min(implicitWidth, parent.width - 20)
                    text: win.doc ? win.doc.fileName : "PText"
                    color: Theme.text
                    font.pixelSize: Theme.fontTitle
                    font.weight: Font.DemiBold
                    elide: Text.ElideMiddle
                    Accessible.role: Accessible.Heading
                    Accessible.name: text + (win.doc && win.doc.modified ? qsTr(", alterações não salvas") : "")
                }
                // Alterações não salvas: um ponto discreto ao lado do nome
                Rectangle {
                    anchors.verticalCenter: parent.verticalCenter
                    visible: win.doc !== null && win.doc.modified
                    width: 8
                    height: 8
                    radius: 4
                    color: Theme.text
                    opacity: Theme.opacityControlIdle
                }
                Text {
                    anchors.verticalCenter: parent.verticalCenter
                    visible: win.doc !== null && win.doc.saving
                    text: qsTr("Salvando…")
                    color: Theme.subtext
                    font.pixelSize: Theme.fontSmall
                }
            }

            ToolbarButton {
                glyph: "+"
                accessibleName: qsTr("Novo documento")
                onClicked: win.newDocument()
            }
            ToolbarButton {
                id: menuButton
                glyph: "⋯"
                accessibleName: qsTr("Menu")
                onClicked: mainMenu.popup(menuButton, menuButton.width - Theme.menuWidth, menuButton.height + 4)
            }
        }

        TabStrip {
            id: tabStrip
            visible: Documents.count > 1
            Layout.fillWidth: true
            Layout.leftMargin: 10
            Layout.rightMargin: 10
            Layout.bottomMargin: Theme.toolbarSpacing
            tabs: Documents.documents
            currentIndex: Documents.currentIndex
            onActivated: index => Documents.currentIndex = index
            onCloseRequested: index => win.requestClose(Documents.at(index))
            onMoved: (from, to) => Documents.moveDocument(from, to)
            onMenuRequested: (index, x, y) => {
                tabMenu.target = Documents.at(index)
                tabMenu.popup(tabStrip, x, y)
            }
        }

        EditorPane {
            id: pane
            Layout.fillWidth: true
            Layout.fillHeight: true
            document: win.doc
            zoom: win.zoom
            focusBlocked: win.modalOpen
            onContextMenuRequested: (item, x, y) => contextMenu.popup(item, x, y)
            onZoomRequested: steps => win.zoomBy(steps)
            onSaveAsRequested: win.saveAs(win.doc, null)
            onPickEncoding: mode => win.pickEncoding(mode)
            onNotify: message => toast.show(message)
        }

        Separator { Layout.fillWidth: true; opacity: 0.6 }

        StatusBar {
            Layout.fillWidth: true
            document: win.doc
            editor: pane.editor
            viewer: pane.viewer
            viewerMode: pane.viewerMode
            zoom: win.zoom
            onGoToLineRequested: win.goToLine()
            onLanguageRequested: win.pickLanguage()
            onEncodingRequested: item => encodingMenu.popup(item, item.width - Theme.menuWidth, -encodingMenu.implicitHeight - 4)
            onLineEndingRequested: item => eolMenu.popup(item, item.width - Theme.menuWidth, -eolMenu.implicitHeight - 4)
            onZoomResetRequested: win.zoom = 0
        }
    }

    // Arrastar arquivos do Fine (ou de qualquer lugar) para a janela abre cada um numa aba
    DropArea {
        anchors.fill: parent
        keys: ["text/uri-list"]
        onDropped: drop => {
            if (!drop.hasUrls) return
            const list = []
            for (const u of drop.urls) {
                const s = u.toString()
                if (s.startsWith("file:")) list.push(s)
            }
            if (list.length > 0) {
                Documents.openFiles(list)
                drop.accept(Qt.CopyAction)
            }
        }
    }

    Toast {
        id: toast
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 46
    }
}
