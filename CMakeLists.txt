cmake_minimum_required(VERSION 3.20)
project(gsr-qt VERSION 1.1.3 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

include(GNUInstallDirs)
include(CTest)

find_package(Qt6 6.7 REQUIRED COMPONENTS Widgets Network DBus Svg LinguistTools)
if(BUILD_TESTING)
    find_package(Qt6 6.7 REQUIRED COMPONENTS Test)
endif()

add_library(gsr_qt_core STATIC
    src/core/FormatUtils.h
    src/core/GsrInfo.h
    src/core/GsrInfoParser.h
    src/core/GsrInfoParser.cpp
    src/core/AppConfig.h
    src/core/AppConfig.cpp
    src/core/CommandBuilder.h
    src/core/CommandBuilder.cpp
    src/core/RecorderController.h
    src/core/RecorderController.cpp
    src/desktop/AutostartManager.h
    src/desktop/AutostartManager.cpp
    src/desktop/DbusControlAdaptor.h
    src/desktop/DbusControlAdaptor.cpp
    src/desktop/PortalShortcuts.h
    src/desktop/PortalShortcuts.cpp
)

target_include_directories(gsr_qt_core PUBLIC
    ${CMAKE_CURRENT_SOURCE_DIR}/src
)

target_link_libraries(gsr_qt_core PUBLIC
    Qt6::Core
    Qt6::Network
    Qt6::DBus
)

target_compile_options(gsr_qt_core PRIVATE
    -Wall -Wextra -Wpedantic
)

qt6_add_lrelease(
    LRELEASE_TARGET gsr_lrelease
    TS_FILES translations/gsr-qt_tr.ts
    QM_FILES_OUTPUT_VARIABLE GSR_QM_FILES
)

add_library(gsr_qt_ui STATIC
    src/ui/TrayController.h
    src/ui/TrayController.cpp
    src/ui/NormalRecordTab.h
    src/ui/NormalRecordTab.cpp
    src/ui/ReplayBufferTab.h
    src/ui/ReplayBufferTab.cpp
    src/ui/AudioTracksTab.h
    src/ui/AudioTracksTab.cpp
    src/ui/AdvancedTab.h
    src/ui/AdvancedTab.cpp
    src/ui/MainWindow.h
    src/ui/MainWindow.cpp
)

target_link_libraries(gsr_qt_ui PUBLIC
    gsr_qt_core
    Qt6::Widgets
    Qt6::Network
    Qt6::DBus
    Qt6::Svg
)

target_compile_options(gsr_qt_ui PRIVATE
    -Wall -Wextra -Wpedantic
)

add_executable(gsr-qt
    src/main.cpp
    resources/resources.qrc
)

add_dependencies(gsr-qt gsr_lrelease)

qt6_add_lupdate(
    LUPDATE_TARGET gsr_lupdate
    SOURCE_TARGETS gsr_qt_core gsr_qt_ui gsr-qt
    TS_FILES translations/gsr-qt_tr.ts
    OPTIONS -locations none -no-obsolete
)

qt6_add_resources(gsr-qt "gsr_translations"
    PREFIX "/i18n"
    BASE "${CMAKE_CURRENT_BINARY_DIR}"
    FILES ${GSR_QM_FILES}
)

target_compile_definitions(gsr-qt PRIVATE
    GSR_QT_VERSION="${PROJECT_VERSION}"
)

target_link_libraries(gsr-qt PRIVATE
    gsr_qt_ui
)

target_compile_options(gsr-qt PRIVATE
    -Wall -Wextra -Wpedantic
)

install(TARGETS gsr-qt RUNTIME DESTINATION ${CMAKE_INSTALL_BINDIR})
install(FILES data/org.findowry.gsrqt.desktop DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/applications)
install(FILES resources/icons/gsr-qt.svg DESTINATION ${CMAKE_INSTALL_DATAROOTDIR}/icons/hicolor/scalable/apps)

if(BUILD_TESTING)
    function(gsr_add_unit_test target_name source_file)
        add_executable(${target_name} ${source_file})
        target_link_libraries(${target_name} PRIVATE
            gsr_qt_core
            Qt6::Test
        )
        target_compile_options(${target_name} PRIVATE
            -Wall -Wextra -Wpedantic
        )
        add_test(NAME ${target_name} COMMAND ${target_name})
        set_tests_properties(${target_name} PROPERTIES
            ENVIRONMENT "QT_QPA_PLATFORM=offscreen"
        )
    endfunction()

    gsr_add_unit_test(tst_gsr_info_parser tests/tst_gsr_info_parser.cpp)
    target_compile_definitions(tst_gsr_info_parser PRIVATE
        GSR_FIXTURE_INFO_FILE="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/sample-gsr-info.txt"
    )

    gsr_add_unit_test(tst_app_config tests/tst_app_config.cpp)

    gsr_add_unit_test(tst_command_builder tests/tst_command_builder.cpp)
    target_compile_definitions(tst_command_builder PRIVATE
        GSR_FIXTURE_INFO_FILE="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/sample-gsr-info.txt"
    )

    gsr_add_unit_test(tst_recorder_controller tests/tst_recorder_controller.cpp)
    gsr_add_unit_test(tst_portal_shortcuts tests/tst_portal_shortcuts.cpp)

    gsr_add_unit_test(tst_ui_widgets tests/tst_ui_widgets.cpp)
    target_sources(tst_ui_widgets PRIVATE resources/resources.qrc)
    target_link_libraries(tst_ui_widgets PRIVATE gsr_qt_ui)

    gsr_add_unit_test(tst_assets_i18n tests/tst_assets_i18n.cpp)
    target_sources(tst_assets_i18n PRIVATE resources/resources.qrc)
    target_link_libraries(tst_assets_i18n PRIVATE Qt6::Svg)
    add_dependencies(tst_assets_i18n gsr_lrelease)
    target_compile_definitions(tst_assets_i18n PRIVATE
        GSR_TR_QM_FILE="${CMAKE_CURRENT_BINARY_DIR}/gsr-qt_tr.qm"
        GSR_APP_SVG_FILE="${CMAKE_CURRENT_SOURCE_DIR}/resources/icons/gsr-qt.svg"
        GSR_DESKTOP_FILE="${CMAKE_CURRENT_SOURCE_DIR}/data/org.findowry.gsrqt.desktop"
    )
endif()
