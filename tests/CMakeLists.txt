find_package(Qt6 REQUIRED COMPONENTS Test)

# Testes do núcleo (sem interface)
function(textus_core_test name)
    add_executable(${name} ${name}.cpp)
    target_link_libraries(${name} PRIVATE textuscore Qt6::Test)
    add_test(NAME ${name} COMMAND ${name})
    set_tests_properties(${name} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endfunction()

textus_core_test(tst_encoding)
textus_core_test(tst_fileio)
textus_core_test(tst_textops)
textus_core_test(tst_search)
textus_core_test(tst_highlighter)
textus_core_test(tst_layout)
textus_core_test(tst_linefileindex)
textus_core_test(tst_recovery)

# Testes da camada do aplicativo (documento, preferências, vista do editor), sem tela
set(APP_SOURCES
    ${PROJECT_SOURCE_DIR}/src/app/settings.cpp
    ${PROJECT_SOURCE_DIR}/src/app/document.cpp
    ${PROJECT_SOURCE_DIR}/src/app/searchcontroller.cpp
    ${PROJECT_SOURCE_DIR}/src/app/documentmanager.cpp
    ${PROJECT_SOURCE_DIR}/src/app/filewatcher.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/editorview.cpp
    ${PROJECT_SOURCE_DIR}/src/ui/largefileview.cpp
)
set(APP_HEADERS
    ${PROJECT_SOURCE_DIR}/src/app/settings.h
    ${PROJECT_SOURCE_DIR}/src/app/document.h
    ${PROJECT_SOURCE_DIR}/src/app/searchcontroller.h
    ${PROJECT_SOURCE_DIR}/src/app/documentmanager.h
    ${PROJECT_SOURCE_DIR}/src/app/filewatcher.h
    ${PROJECT_SOURCE_DIR}/src/ui/editorview.h
    ${PROJECT_SOURCE_DIR}/src/ui/largefileview.h
)
function(textus_app_test name)
    add_executable(${name} ${name}.cpp ${APP_SOURCES} ${APP_HEADERS})
    target_include_directories(${name} PRIVATE ${PROJECT_SOURCE_DIR}/src ${PROJECT_SOURCE_DIR}/src/app)
    target_link_libraries(${name} PRIVATE textuscore Qt6::Test Qt6::Qml Qt6::Quick)
    add_test(NAME ${name} COMMAND ${name})
    set_tests_properties(${name} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endfunction()

textus_app_test(tst_document)
textus_app_test(tst_settings)
textus_app_test(tst_editorview)
