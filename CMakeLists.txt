cmake_minimum_required(VERSION 3.21)
project(InkPage VERSION 0.1.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
if(MSVC)
    add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:/utf-8;/W4;/permissive->")
else()
    add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:-Wall;-Wextra;-Wpedantic>")
endif()

find_package(Qt6 6.8 REQUIRED COMPONENTS Widgets)

add_library(inkpage_ui STATIC
    src/documentfile.cpp src/documentfile.h
    src/appearance.cpp src/appearance.h
    src/editor.cpp src/editor.h
    src/preview.cpp src/preview.h
    src/mainwindow.cpp src/mainwindow.h
)
target_include_directories(inkpage_ui PUBLIC src)
target_link_libraries(inkpage_ui PUBLIC Qt6::Widgets)
qt_add_resources(inkpage_ui guide PREFIX "/" BASE assets FILES assets/example.md)

qt_add_executable(InkPage WIN32 MACOSX_BUNDLE src/main.cpp)
target_link_libraries(InkPage PRIVATE inkpage_ui)
if(WIN32)
    enable_language(RC)
    configure_file(assets/InkPage.rc.in InkPage.rc @ONLY)
    target_sources(InkPage PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/InkPage.rc")
endif()
set_target_properties(InkPage PROPERTIES
    MACOSX_BUNDLE_BUNDLE_NAME InkPage
    MACOSX_BUNDLE_GUI_IDENTIFIER "com.yydaniel.inkpage"
    MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
)
install(TARGETS InkPage BUNDLE DESTINATION . RUNTIME DESTINATION .)

include(CTest)
if(BUILD_TESTING)
    find_package(Qt6 6.8 REQUIRED COMPONENTS Test)
    qt_add_executable(inkpage_tests tests/test_inkpage.cpp)
    target_link_libraries(inkpage_tests PRIVATE inkpage_ui Qt6::Test)
    add_test(NAME inkpage_tests COMMAND inkpage_tests -platform offscreen)
    set_tests_properties(inkpage_tests PROPERTIES TIMEOUT 45)
    if(WIN32)
        set_tests_properties(inkpage_tests PROPERTIES ENVIRONMENT "QT_QPA_FONTDIR=$ENV{SystemRoot}/Fonts;QT_ASSUME_STDERR_HAS_CONSOLE=1;QT_FORCE_STDERR_LOGGING=1")
        add_executable(inkpage_probe EXCLUDE_FROM_ALL tools/probe.cpp)
        target_link_libraries(inkpage_probe PRIVATE inkpage_ui psapi)
    endif()
endif()
