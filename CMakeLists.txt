cmake_minimum_required(VERSION 3.21)
project(PText VERSION 0.1.2 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_AUTOMOC ON)

option(PTEXT_BUILD_TESTS "Compilar os testes automáticos" ON)
option(PTEXT_BUILD_BENCH "Compilar o ptextbench (medições de desempenho)" OFF)

find_package(Qt6 6.7 REQUIRED COMPONENTS Core Gui Network Qml Quick QuickControls2)
# Destaque de sintaxe: KSyntaxHighlighting (KDE Frameworks 6, licença MIT), o mesmo do Kate e
# do KWrite. No Debian: libkf6syntaxhighlighting-dev.
find_package(KF6SyntaxHighlighting 6.0 REQUIRED)
include(GNUInstallDirs)

qt_standard_project_setup(REQUIRES 6.7)

# ---------- Núcleo (sem interface) ----------
# Codificação, arquivos, layout do texto, destaque, pesquisa, operações de edição, arquivos
# grandes e recuperação. Biblioteca estática usada pelo aplicativo, pelos testes e pelo bench.
add_library(ptextcore STATIC
    src/core/encoding.h src/core/encoding.cpp
    src/core/fileio.h src/core/fileio.cpp
    src/core/blockdata.h
    src/core/plainlayout.h src/core/plainlayout.cpp
    src/core/highlighter.h src/core/highlighter.cpp
    src/core/searchengine.h src/core/searchengine.cpp
    src/core/textoperations.h src/core/textoperations.cpp
    src/core/textstats.h src/core/textstats.cpp
    src/core/linefileindex.h src/core/linefileindex.cpp
    src/core/recoverystore.h src/core/recoverystore.cpp
)
target_include_directories(ptextcore PUBLIC src)
target_link_libraries(ptextcore PUBLIC Qt6::Core Qt6::Gui KF6::SyntaxHighlighting)
target_compile_definitions(ptextcore PUBLIC PTEXT_VERSION="${PROJECT_VERSION}"
                                             QT_NO_CAST_FROM_ASCII QT_NO_URL_CAST_FROM_STRING)

# ---------- Aplicativo ----------
qt_add_executable(ptext src/main.cpp)

qt_add_qml_module(ptext
    URI PText
    VERSION 1.0
    DEPENDENCIES QtQuick
    SOURCES
        src/app/settings.h src/app/settings.cpp
        src/app/document.h src/app/document.cpp
        src/app/searchcontroller.h src/app/searchcontroller.cpp
        src/app/documentmanager.h src/app/documentmanager.cpp
        src/app/filewatcher.h src/app/filewatcher.cpp
        src/app/recoverymanager.h src/app/recoverymanager.cpp
        src/app/legacymigration.h src/app/legacymigration.cpp
        src/app/singleinstance.h src/app/singleinstance.cpp
        src/app/application.h src/app/application.cpp
        src/ui/editorfont.h
        src/ui/editorview.h src/ui/editorview.cpp
        src/ui/largefileview.h src/ui/largefileview.cpp
        src/ui/iconprovider.h src/ui/iconprovider.cpp
    QML_FILES
        qml/Main.qml
        qml/TabStrip.qml
        qml/EditorPane.qml
        qml/SearchBar.qml
        qml/StatusBar.qml
        qml/SettingsWindow.qml
        qml/controls/Banner.qml
        qml/controls/ScrollTrack.qml
        qml/controls/StatusButton.qml
        qml/controls/GlyphToggle.qml
        qml/controls/SettingRow.qml
        qml/controls/SettingSwitch.qml
        qml/controls/OptionSelector.qml
        qml/controls/NumberStepper.qml
        qml/dialogs/ChoiceDialog.qml
        qml/dialogs/ListPickerDialog.qml
        qml/dialogs/RecoveryDialog.qml
)

qt_add_resources(ptext icons
    PREFIX "/ptext/icons"
    BASE "${CMAKE_CURRENT_SOURCE_DIR}/assets/icons"
    FILES assets/icons/ptext.svg
)

# O registro de tipos QML gerado inclui os cabeçalhos pelo nome simples
target_include_directories(ptext PRIVATE src src/app src/core src/ui)

target_link_libraries(ptext PRIVATE
    ptextcore Qt6::Core Qt6::Gui Qt6::Network Qt6::Qml Qt6::Quick Qt6::QuickControls2)

# A aparência (tema, janela Liquid Glass com desfoque do KWin, barra de título, botões, menus,
# diálogos, avisos, barra lateral) vem do módulo QML Perspicio.UI (pacote
# qml6-module-perspicio-ui), instalado no sistema. O PText não leva cópia da biblioteca.

# ---------- Instalação ----------
install(TARGETS ptext RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES data/ptext.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
# Ponte com o nome antigo (Textus): atalho oculto e comando
install(FILES data/compat/textus.desktop DESTINATION ${CMAKE_INSTALL_DATADIR}/applications)
file(MAKE_DIRECTORY ${CMAKE_CURRENT_BINARY_DIR}/compat)
file(CREATE_LINK ptext ${CMAKE_CURRENT_BINARY_DIR}/compat/textus SYMBOLIC)
install(FILES ${CMAKE_CURRENT_BINARY_DIR}/compat/textus DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES data/org.perspicioos.ptext.metainfo.xml DESTINATION ${CMAKE_INSTALL_DATADIR}/metainfo)
install(FILES docs/ptext.1 DESTINATION ${CMAKE_INSTALL_MANDIR}/man1)
install(FILES assets/icons/ptext.svg DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/scalable/apps)
foreach(size 16 22 24 32 48 64 128 256)
    if(EXISTS ${CMAKE_SOURCE_DIR}/assets/icons/ptext-${size}.png)
        install(FILES assets/icons/ptext-${size}.png
                DESTINATION ${CMAKE_INSTALL_DATADIR}/icons/hicolor/${size}x${size}/apps
                RENAME ptext.png)
    endif()
endforeach()

# ---------- Medições de desempenho (ptextbench) ----------
if(PTEXT_BUILD_BENCH)
    qt_add_executable(ptextbench bench/ptextbench.cpp)
    target_link_libraries(ptextbench PRIVATE ptextcore Qt6::Gui)
endif()

# ---------- Testes ----------
if(PTEXT_BUILD_TESTS)
    enable_testing()
    add_subdirectory(tests)
endif()
