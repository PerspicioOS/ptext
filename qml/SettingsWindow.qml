// SPDX-License-Identifier: MIT
// Copyright (c) 2026 Perspicio OS
pragma ComponentBehavior: Bound
import QtQuick
import QtQuick.Controls
import QtQuick.Layouts
import Textus
import Perspicio.UI

// Configurações do Textus: Aparência, Editor, Comportamento e Sobre. Mesmo padrão da janela de
// configurações do Vox. Tudo é salvo na hora (~/.config/Perspicio/Textus.conf).
GlassWindow {
    id: settingsWindow

    property string page: "appearance"

    width: 780
    height: 600
    minimumWidth: 640
    minimumHeight: 440
    title: qsTr("Configurações do Textus")

    Shortcut { sequence: "Escape"; onActivated: settingsWindow.close() }

    component Heading: Text {
        Layout.fillWidth: true
        Layout.topMargin: 14
        Layout.bottomMargin: 2
        color: Theme.subtext
        font.pixelSize: Theme.fontCaption
        font.weight: Font.DemiBold
        Accessible.role: Accessible.Heading
    }
    component Line: Separator { Layout.fillWidth: true }
    component Info: Text {
        Layout.fillWidth: true
        color: Theme.text
        font.pixelSize: Theme.fontBody
        wrapMode: Text.Wrap
        textFormat: Text.PlainText
    }

    readonly property var pageTitles: ({
        appearance: qsTr("Aparência"), editor: qsTr("Editor"), behavior: qsTr("Comportamento"), about: qsTr("Sobre")
    })

    RowLayout {
        anchors.fill: parent
        spacing: 0

        Sidebar {
            title: qsTr("Configurações")
            cornerRadius: settingsWindow.innerCornerRadius
            Layout.preferredWidth: Theme.sidebarWidth
            Layout.fillHeight: true

            SidebarItem {
                text: qsTr("Aparência")
                iconSource: "image://icon/preferences-desktop-theme"
                current: settingsWindow.page === "appearance"
                onClicked: settingsWindow.page = "appearance"
            }
            SidebarItem {
                text: qsTr("Editor")
                iconSource: "image://icon/document-edit"
                current: settingsWindow.page === "editor"
                onClicked: settingsWindow.page = "editor"
            }
            SidebarItem {
                text: qsTr("Comportamento")
                iconSource: "image://icon/preferences-system"
                current: settingsWindow.page === "behavior"
                onClicked: settingsWindow.page = "behavior"
            }
            SidebarItem {
                text: qsTr("Sobre")
                iconSource: "image://icon/help-about"
                current: settingsWindow.page === "about"
                onClicked: settingsWindow.page = "about"
            }
        }

        ColumnLayout {
            Layout.fillWidth: true
            Layout.fillHeight: true
            spacing: 0

            TitleBar {
                leftMargin: 18
                Text {
                    Layout.fillWidth: true
                    text: settingsWindow.pageTitles[settingsWindow.page]
                    color: Theme.text
                    font.pixelSize: Theme.fontTitle
                    font.weight: Font.DemiBold
                    Accessible.role: Accessible.Heading
                }
            }

            Flickable {
                id: flick
                Layout.fillWidth: true
                Layout.fillHeight: true
                clip: true
                contentHeight: pages.implicitHeight + 28
                boundsBehavior: Flickable.StopAtBounds
                ScrollIndicator.vertical: ScrollIndicator {}

                Item {
                    id: pages
                    width: flick.width
                    implicitHeight: appearancePage.visible ? appearancePage.implicitHeight
                                  : editorPage.visible ? editorPage.implicitHeight
                                  : behaviorPage.visible ? behaviorPage.implicitHeight
                                                         : aboutPage.implicitHeight

                    // ---------- Aparência ----------
                    ColumnLayout {
                        id: appearancePage
                        visible: settingsWindow.page === "appearance"
                        x: 22
                        width: parent.width - 44
                        spacing: 0

                        Heading { text: qsTr("JANELA") }
                        SettingRow {
                            text: qsTr("Tema")
                            description: qsTr("Claro, escuro ou igual ao sistema.")
                            OptionSelector {
                                options: [
                                    { value: "system", text: qsTr("Igual ao sistema") },
                                    { value: "light", text: qsTr("Claro") },
                                    { value: "dark", text: qsTr("Escuro") }
                                ]
                                value: Settings.theme
                                onActivated: v => Settings.theme = v
                            }
                        }
                        Line {}
                        SettingRow {
                            text: qsTr("Transparência do fundo")
                            description: qsTr("Opacidade da janela. Mais alta, mais fácil de ler com algo atrás. Mínimo de 74%.")
                            Row {
                                spacing: 10
                                GlassSlider {
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: 160
                                    from: 74
                                    to: 100
                                    stepSize: 1
                                    value: Settings.opacity
                                    onMoved: Settings.opacity = Math.round(value)
                                    Accessible.name: qsTr("Opacidade do fundo")
                                }
                                Text {
                                    anchors.verticalCenter: parent.verticalCenter
                                    width: 44
                                    text: Settings.opacity + "%"
                                    color: Theme.text
                                    font.pixelSize: Theme.fontBody
                                }
                            }
                        }
                        Line {}
                        SettingRow {
                            text: qsTr("Desfoque do fundo")
                            description: qsTr("Feito pelo KDE Plasma. Desligado, o fundo fica mais firme (95%).")
                            SettingSwitch {
                                checked: Settings.blur
                                Accessible.name: qsTr("Desfoque do fundo")
                                onToggled: c => Settings.blur = c
                            }
                        }

                        Heading { text: qsTr("TEXTO") }
                        SettingRow {
                            text: qsTr("Fonte")
                            description: qsTr("Fontes de largura fixa (monoespaçadas), como nos editores de código.")
                            OptionSelector {
                                options: {
                                    const list = [{ value: "", text: qsTr("Padrão do sistema (%1)").arg(TextusApp.systemMonospaceFamily()) }]
                                    const fams = TextusApp.monospaceFamilies()
                                    for (const f of fams) list.push({ value: f, text: f })
                                    return list
                                }
                                value: Settings.fontFamily
                                onActivated: v => Settings.fontFamily = v
                            }
                        }
                        Line {}
                        SettingRow {
                            text: qsTr("Tamanho da fonte")
                            description: qsTr("Ctrl + e Ctrl − mudam só a janela, por um tempo.")
                            NumberStepper {
                                value: Settings.fontSize
                                from: 6
                                to: 48
                                stepSize: 1
                                decimals: Settings.fontSize % 1 === 0 ? 0 : 1
                                suffix: " pt"
                                accessibleName: qsTr("Tamanho da fonte")
                                onEdited: v => Settings.fontSize = v
                            }
                        }
                        Line {}
                        SettingRow {
                            text: qsTr("Espaçamento entre linhas")
                            OptionSelector {
                                options: [
                                    { value: 100, text: qsTr("Normal") },
                                    { value: 115, text: qsTr("Confortável (115%)") },
                                    { value: 130, text: qsTr("Amplo (130%)") },
                                    { value: 150, text: qsTr("Muito amplo (150%)") }
                                ]
                                value: Settings.lineSpacing
                                onActivated: v => Settings.lineSpacing = v
                            }
                        }
                    }

                    // ---------- Editor ----------
                    ColumnLayout {
                        id: editorPage
                        visible: settingsWindow.page === "editor"
                        x: 22
                        width: parent.width - 44
                        spacing: 0

                        Heading { text: qsTr("EXIBIÇÃO") }
                        SettingRow {
                            text: qsTr("Numeração de linhas")
                            SettingSwitch { checked: Settings.lineNumbers; Accessible.name: qsTr("Numeração de linhas")
                                            onToggled: c => Settings.lineNumbers = c }
                        }
                        Line {}
                        SettingRow {
                            text: qsTr("Quebra automática de linhas")
                            description: qsTr("Linhas compridas continuam embaixo, sem rolar para o lado.")
                            SettingSwitch { checked: Settings.wordWrap; Accessible.name: qsTr("Quebra automática de linhas")
                                            onToggled: c => Settings.wordWrap = c }
                        }
                        Line {}
                        SettingRow {
                            text: qsTr("Destacar a linha atual")
                            SettingSwitch { checked: Settings.highlightCurrentLine; Accessible.name: qsTr("Destacar a linha atual")
                                            onToggled: c => Settings.highlightCurrentLine = c }
                        }
                        Line {}
                        SettingRow {
                            text: qsTr("Destaque de sintaxe")
                            description: qsTr("Cores para código, scripts e arquivos de configuração.")
                            SettingSwitch { checked: Settings.syntaxHighlighting; Accessible.name: qsTr("Destaque de sintaxe")
                                            onToggled: c => Settings.syntaxHighlighting = c }
                        }
                        Line {}
                        SettingRow {
                            text: qsTr("Mostrar espaços e tabulações")
                            description: qsTr("Caracteres invisíveis aparecem como pontos e setas.")
                            SettingSwitch { checked: Settings.showWhitespace; Accessible.name: qsTr("Mostrar espaços e tabulações")
                                            onToggled: c => Settings.showWhitespace = c }
                        }

                        Heading { text: qsTr("INDENTAÇÃO") }
                        SettingRow {
                            text: qsTr("Indentação automática")
                            description: qsTr("Uma linha nova começa alinhada com a anterior.")
                            SettingSwitch { checked: Settings.autoIndent; Accessible.name: qsTr("Indentação automática")
                                            onToggled: c => Settings.autoIndent = c }
                        }
                        Line {}
                        SettingRow {
                            text: qsTr("A tecla Tab insere")
                            OptionSelector {
                                options: [
                                    { value: true, text: qsTr("Espaços") },
                                    { value: false, text: qsTr("Tabulação") }
                                ]
                                value: Settings.insertSpaces
                                onActivated: v => Settings.insertSpaces = v
                            }
                        }
                        Line {}
                        SettingRow {
                            text: qsTr("Largura da tabulação")
                            NumberStepper {
                                value: Settings.tabWidth
                                from: 1
                                to: 16
                                stepSize: 1
                                suffix: qsTr(" colunas")
                                accessibleName: qsTr("Largura da tabulação")
                                onEdited: v => Settings.tabWidth = v
                            }
                        }
                    }

                    // ---------- Comportamento ----------
                    ColumnLayout {
                        id: behaviorPage
                        visible: settingsWindow.page === "behavior"
                        x: 22
                        width: parent.width - 44
                        spacing: 0

                        Heading { text: qsTr("DOCUMENTOS NOVOS") }
                        SettingRow {
                            text: qsTr("Codificação padrão")
                            description: qsTr("Arquivos existentes mantêm a codificação que já têm.")
                            OptionSelector {
                                options: [
                                    { value: "UTF-8", text: "UTF-8" },
                                    { value: "UTF-16LE", text: "UTF-16LE" },
                                    { value: "ISO-8859-1", text: "ISO-8859-1" },
                                    { value: "windows-1252", text: "Windows-1252" }
                                ]
                                value: Settings.defaultEncoding
                                onActivated: v => Settings.defaultEncoding = v
                            }
                        }
                        Line {}
                        SettingRow {
                            text: qsTr("Final de linha padrão")
                            description: qsTr("Arquivos existentes mantêm o final de linha que já têm.")
                            OptionSelector {
                                options: [
                                    { value: "LF", text: qsTr("LF (Linux)") },
                                    { value: "CRLF", text: qsTr("CRLF (Windows)") },
                                    { value: "CR", text: qsTr("CR (Mac antigo)") }
                                ]
                                value: Settings.defaultLineEnding
                                onActivated: v => Settings.defaultLineEnding = v
                            }
                        }

                        Heading { text: qsTr("SESSÃO E RECUPERAÇÃO") }
                        SettingRow {
                            text: qsTr("Reabrir os arquivos da última vez")
                            description: qsTr("Ao abrir o Textus sem nenhum arquivo, volta com as abas que estavam abertas.")
                            SettingSwitch { checked: Settings.restoreSession; Accessible.name: qsTr("Reabrir os arquivos da última vez")
                                            onToggled: c => Settings.restoreSession = c }
                        }
                        Line {}
                        SettingRow {
                            text: qsTr("Recuperação automática")
                            description: qsTr("Guarda uma cópia do que ainda não foi salvo, só no seu computador, para recuperar depois de uma falha ou falta de energia. O arquivo original nunca é alterado.")
                            SettingSwitch { checked: Settings.recovery; Accessible.name: qsTr("Recuperação automática")
                                            onToggled: c => Settings.recovery = c }
                        }
                        Line { visible: Settings.recovery }
                        SettingRow {
                            visible: Settings.recovery
                            text: qsTr("Intervalo das cópias")
                            OptionSelector {
                                options: [
                                    { value: 10, text: qsTr("10 segundos") },
                                    { value: 30, text: qsTr("30 segundos") },
                                    { value: 60, text: qsTr("1 minuto") },
                                    { value: 120, text: qsTr("2 minutos") },
                                    { value: 300, text: qsTr("5 minutos") }
                                ]
                                value: Settings.recoveryInterval
                                onActivated: v => Settings.recoveryInterval = v
                            }
                        }
                        Line {}
                        SettingRow {
                            text: qsTr("Dados de recuperação")
                            description: TextusApp.displayPath(Recovery.location)
                            PillButton {
                                text: qsTr("Limpar")
                                onClicked: { TextusApp.clearRecoveryData(); toast.show(qsTr("Dados de recuperação apagados.")) }
                            }
                        }

                        Heading { text: qsTr("HISTÓRICO") }
                        SettingRow {
                            text: qsTr("Arquivos recentes")
                            description: qsTr("Quantos guardar na lista «Abrir recente». Zero desliga.")
                            NumberStepper {
                                value: Settings.recentLimit
                                from: 0
                                to: 50
                                stepSize: Settings.recentLimit >= 10 ? 5 : 1
                                accessibleName: qsTr("Arquivos recentes")
                                onEdited: v => Settings.recentLimit = v
                            }
                        }
                        Line {}
                        SettingRow {
                            text: qsTr("Limpar a lista de arquivos recentes")
                            PillButton {
                                text: qsTr("Limpar")
                                enabled: Documents.recentFiles.length > 0
                                opacity: enabled ? 1 : Theme.opacityDisabledButton
                                onClicked: { Documents.clearRecentFiles(); toast.show(qsTr("Lista de arquivos recentes apagada.")) }
                            }
                        }

                        Heading { text: qsTr("SISTEMA") }
                        SettingRow {
                            text: qsTr("Editor de texto padrão")
                            description: qsTr("Faz os arquivos de texto abrirem no Textus (pelo Fine, por exemplo). Também dá para escolher em Configurações do sistema › Aplicativos padrão.")
                            PillButton {
                                id: defaultButton
                                property bool isDefault: TextusApp.isDefaultEditor()
                                text: isDefault ? qsTr("Já é o padrão") : qsTr("Usar o Textus")
                                enabled: !isDefault
                                opacity: enabled ? 1 : Theme.opacityDisabledButton
                                onClicked: {
                                    if (TextusApp.setAsDefaultEditor()) {
                                        isDefault = true
                                        toast.show(qsTr("Pronto! Os arquivos de texto agora abrem no Textus."))
                                    } else {
                                        toast.show(qsTr("Não foi possível mudar o aplicativo padrão."))
                                    }
                                }
                            }
                        }
                    }

                    // ---------- Sobre ----------
                    ColumnLayout {
                        id: aboutPage
                        visible: settingsWindow.page === "about"
                        x: 22
                        width: parent.width - 44
                        spacing: 8

                        RowLayout {
                            Layout.topMargin: 18
                            spacing: 16
                            Image {
                                source: "qrc:/textus/icons/textus.svg"
                                sourceSize: Qt.size(144, 144)
                                Layout.preferredWidth: 72
                                Layout.preferredHeight: 72
                            }
                            ColumnLayout {
                                spacing: 2
                                Text { text: "Textus"; color: Theme.text; font.pixelSize: Theme.fontHeader; font.weight: Font.DemiBold }
                                Text { text: qsTr("Versão %1").arg(TextusApp.version); color: Theme.subtext; font.pixelSize: Theme.fontBody }
                                Text { text: qsTr("Editor de texto do Perspicio OS"); color: Theme.subtext; font.pixelSize: Theme.fontBody }
                            }
                        }
                        Heading { text: qsTr("LICENÇA") }
                        Info { text: qsTr("Software livre, licença MIT. Use, altere, redistribua e venda à vontade; só mantenha o aviso de créditos.\nSem anúncios, sem rastreamento, sem contas, funciona sem internet.") }
                        Heading { text: qsTr("CRÉDITOS") }
                        Info { text: qsTr("© 2026 Perspicio OS e colaboradores.") }
                        Heading { text: qsTr("BIBLIOTECAS") }
                        Info {
                            text: qsTr("Qt %1 — LGPL-3.0 (The Qt Company)\nKSyntaxHighlighting %2 — MIT (KDE), o destaque de sintaxe do Kate e do KWrite\nPerspicio UI — MIT (Perspicio OS)")
                                      .arg(TextusApp.qtVersion).arg(TextusApp.syntaxVersion)
                        }
                        Heading { text: qsTr("REPOSITÓRIO") }
                        Info { text: "https://github.com/PerspicioOS/textus" }
                        Heading { text: qsTr("ARQUIVOS") }
                        Info {
                            color: Theme.subtext
                            font.pixelSize: Theme.fontSmall
                            text: qsTr("Configurações: %1\nRecuperação: %2").arg(TextusApp.settingsFile).arg(TextusApp.displayPath(Recovery.location))
                        }
                    }
                }
            }
        }
    }

    Toast {
        id: toast
        anchors.horizontalCenter: parent.horizontalCenter
        anchors.horizontalCenterOffset: Theme.sidebarWidth / 2
        anchors.bottom: parent.bottom
        anchors.bottomMargin: 19
        maxWidth: parent.width - Theme.sidebarWidth - 40
    }
}
