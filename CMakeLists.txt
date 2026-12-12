cmake_minimum_required(VERSION 3.21)
project(YYMarkdownReader VERSION 0.4.0 LANGUAGES CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)
set(CMAKE_AUTOMOC ON)
if(MSVC)
    add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:/utf-8;/W4;/permissive->")
else()
    add_compile_options("$<$<COMPILE_LANGUAGE:CXX>:-Wall;-Wextra;-Wpedantic>")
endif()

find_package(Qt6 6.8 REQUIRED COMPONENTS Widgets Svg)
find_program(CARGO_EXECUTABLE cargo REQUIRED)

# The native module uses a C ABI. It can be built by MSVC Rust even for MinGW Qt.
set(render_name "${CMAKE_SHARED_LIBRARY_PREFIX}inkpage_render${CMAKE_SHARED_LIBRARY_SUFFIX}")
if(WIN32)
    set(render_name "inkpage_render.dll")
endif()
set(render_dir "${CMAKE_CURRENT_BINARY_DIR}/cargo-target")
set(render_module "${render_dir}/release/${render_name}")
if(WIN32)
    set(render_flags -- -Ctarget-feature=+crt-static)
endif()
add_custom_command(OUTPUT "${render_module}"
    COMMAND "${CARGO_EXECUTABLE}" rustc --lib --release --locked
            --target-dir "${render_dir}" ${render_flags}
    WORKING_DIRECTORY "${CMAKE_CURRENT_SOURCE_DIR}/native"
    DEPENDS native/Cargo.toml native/Cargo.lock native/src/lib.rs
    VERBATIM)
add_custom_target(inkpage_native
    COMMAND "${CMAKE_COMMAND}" -E copy_if_different "${render_module}" "$<TARGET_FILE_DIR:YYMarkdownReader>"
    DEPENDS "${render_module}" VERBATIM)

add_library(inkpage_ui STATIC
    src/documentfile.cpp src/documentfile.h
    src/appearance.cpp src/appearance.h
    src/preferences.cpp src/preferences.h
    src/editor.cpp src/editor.h
    src/expressions.cpp src/expressions.h
    src/graphics.cpp src/graphics.h
    src/preview.cpp src/preview.h
    src/liveedit.cpp src/liveedit.h
    src/liveblocks.cpp
    src/livemap.cpp src/livemap.h
    src/livetable.cpp src/livetable.h
    src/mainwindow.cpp src/mainwindow.h
)
target_include_directories(inkpage_ui PUBLIC src)
target_link_libraries(inkpage_ui PUBLIC Qt6::Widgets PRIVATE Qt6::Svg)
target_compile_definitions(inkpage_ui PUBLIC INKPAGE_VERSION="${PROJECT_VERSION}"
    PRIVATE INKPAGE_RENDER_MODULE="${render_name}")
qt_add_resources(inkpage_ui guide PREFIX "/" BASE assets FILES assets/example.md)
qt_add_resources(inkpage_ui examples PREFIX "/" BASE docs FILES docs/graphics.md docs/editing.md)

qt_add_executable(YYMarkdownReader WIN32 MACOSX_BUNDLE src/main.cpp)
target_link_libraries(YYMarkdownReader PRIVATE inkpage_ui)
add_dependencies(YYMarkdownReader inkpage_native)
if(WIN32)
    enable_language(RC)
    configure_file(assets/InkPage.rc.in YYMarkdownReader.rc @ONLY)
    target_sources(YYMarkdownReader PRIVATE "${CMAKE_CURRENT_BINARY_DIR}/YYMarkdownReader.rc")
endif()
set_target_properties(YYMarkdownReader PROPERTIES
    MACOSX_BUNDLE_BUNDLE_NAME "YY Markdown Reader"
    MACOSX_BUNDLE_GUI_IDENTIFIER "com.yydaniel.inkpage"
    MACOSX_BUNDLE_BUNDLE_VERSION "${PROJECT_VERSION}"
)
install(TARGETS YYMarkdownReader BUNDLE DESTINATION . RUNTIME DESTINATION .)
if(NOT APPLE)
    install(FILES "${render_module}" DESTINATION .)
endif()

include(CTest)
if(BUILD_TESTING)
    find_package(Qt6 6.8 REQUIRED COMPONENTS Test)
    qt_add_executable(inkpage_tests tests/test_inkpage.cpp)
    target_link_libraries(inkpage_tests PRIVATE inkpage_ui Qt6::Test)
    add_dependencies(inkpage_tests inkpage_native)
    add_test(NAME inkpage_tests COMMAND inkpage_tests -platform offscreen)
    set_tests_properties(inkpage_tests PROPERTIES TIMEOUT 45)
    if(WIN32)
        set_tests_properties(inkpage_tests PROPERTIES ENVIRONMENT "QT_QPA_FONTDIR=$ENV{SystemRoot}/Fonts;QT_ASSUME_STDERR_HAS_CONSOLE=1;QT_FORCE_STDERR_LOGGING=1")
        add_executable(inkpage_probe EXCLUDE_FROM_ALL tools/probe.cpp)
        target_link_libraries(inkpage_probe PRIVATE inkpage_ui psapi)
        add_dependencies(inkpage_probe inkpage_native)
    endif()
endif()
