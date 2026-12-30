find_package(Qt6 REQUIRED COMPONENTS Test)

# Testes do núcleo (sem interface)
function(ptext_core_test name)
    add_executable(${name} ${name}.cpp)
    target_link_libraries(${name} PRIVATE ptextcore Qt6::Test)
    add_test(NAME ${name} COMMAND ${name})
    set_tests_properties(${name} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endfunction()

ptext_core_test(tst_encoding)
ptext_core_test(tst_fileio)
ptext_core_test(tst_textops)
ptext_core_test(tst_search)
ptext_core_test(tst_highlighter)
ptext_core_test(tst_layout)
ptext_core_test(tst_linefileindex)
ptext_core_test(tst_recovery)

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
function(ptext_app_test name)
    add_executable(${name} ${name}.cpp ${APP_SOURCES} ${APP_HEADERS})
    target_include_directories(${name} PRIVATE ${PROJECT_SOURCE_DIR}/src ${PROJECT_SOURCE_DIR}/src/app)
    target_link_libraries(${name} PRIVATE ptextcore Qt6::Test Qt6::Qml Qt6::Quick)
    add_test(NAME ${name} COMMAND ${name})
    set_tests_properties(${name} PROPERTIES ENVIRONMENT "QT_QPA_PLATFORM=offscreen")
endfunction()

ptext_app_test(tst_document)
ptext_app_test(tst_settings)
ptext_app_test(tst_editorview)

ptext_core_test(tst_singleinstance)
target_sources(tst_singleinstance PRIVATE ${PROJECT_SOURCE_DIR}/src/app/singleinstance.cpp ${PROJECT_SOURCE_DIR}/src/app/singleinstance.h)
target_include_directories(tst_singleinstance PRIVATE ${PROJECT_SOURCE_DIR}/src)
target_link_libraries(tst_singleinstance PRIVATE Qt6::Network)

# Linha de comando do executável de verdade, sem tela
add_test(NAME tst_cli COMMAND ${CMAKE_COMMAND}
         -DPTEXT=$<TARGET_FILE:ptext> -DVERSION=${PROJECT_VERSION} -DDESKTOP=${PROJECT_SOURCE_DIR}/data/ptext.desktop
         -P ${CMAKE_CURRENT_SOURCE_DIR}/tst_cli.cmake)
