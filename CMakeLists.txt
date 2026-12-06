cmake_minimum_required(VERSION 3.20)
project(gsr-qt VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
set(CMAKE_AUTORCC ON)

find_package(Qt6 REQUIRED COMPONENTS Widgets Network DBus Svg Test)

add_library(gsr_qt_core STATIC
    src/core/GsrInfo.h
    src/core/GsrInfoParser.h
    src/core/GsrInfoParser.cpp
    src/core/AppConfig.h
    src/core/AppConfig.cpp
    src/core/CommandBuilder.h
    src/core/CommandBuilder.cpp
    src/core/RecorderController.h
    src/core/RecorderController.cpp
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

add_executable(gsr-qt
    src/main.cpp
    src/ui/TrayController.h
    src/ui/TrayController.cpp
    src/ui/AudioTracksTab.h
    src/ui/AudioTracksTab.cpp
    src/ui/MainWindow.h
    src/ui/MainWindow.cpp
    resources/resources.qrc
)

target_link_libraries(gsr-qt PRIVATE
    gsr_qt_core
    Qt6::Widgets
    Qt6::Network
    Qt6::DBus
    Qt6::Svg
)

target_compile_options(gsr-qt PRIVATE
    -Wall -Wextra -Wpedantic
)

install(TARGETS gsr-qt RUNTIME DESTINATION bin)

enable_testing()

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
    GSR_SYSTEM_INFO_FILE="/home/yamanali/Projeler/antigravity/gsr-analiz/sistem-cli-info.txt"
    GSR_FIXTURE_INFO_FILE="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/sistem-cli-info.txt"
)

gsr_add_unit_test(tst_app_config tests/tst_app_config.cpp)

gsr_add_unit_test(tst_command_builder tests/tst_command_builder.cpp)
target_compile_definitions(tst_command_builder PRIVATE
    GSR_FIXTURE_INFO_FILE="${CMAKE_CURRENT_SOURCE_DIR}/tests/fixtures/sistem-cli-info.txt"
)

gsr_add_unit_test(tst_recorder_controller tests/tst_recorder_controller.cpp)
gsr_add_unit_test(tst_portal_shortcuts tests/tst_portal_shortcuts.cpp)
