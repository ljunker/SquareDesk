# CMake build for SquareDesk (issue #11).  Linux only for now; the qmake build
#   (SquareDesk.pro) is still the one for macOS and the one QtCreator users open.
#
#     cmake -S SquareDesk-DEV -B build -G Ninja -DCMAKE_PREFIX_PATH=<Qt>/6.8.3/gcc_64
#     cmake --build build
#     ctest --test-dir build --output-on-failure
#
#   The app ends up in build/test123/SquareDesk, next to build/Resources/sd_calls.dat (the
#   layout ci/build-linux.sh makes, and where sdinterface.cpp looks).
#
#   Options:
#     -DJUCE_MODULES=<path>     the modules folder of a JUCE checkout (/usr/share/juce/modules)
#     -DKFR_PREFIX=<path>       use an installed KFR instead of building third_party/kfr
#     -DSQUAREDESK_ASAN=ON      AddressSanitizer build of the app and the tests (asan.pri)
#     -DSQUAREDESK_UBSAN=ON     UndefinedBehaviorSanitizer build (asan.pri)
#     -DSQUAREDESK_TESTS=OFF    skip the unit tests in test123/tests
#
#   Source files are listed once, in the qmake files: test123/sources.pri, the .pro files of
#   sdlib, taglib and the tests.  CMake reads them (cmake/QmakeLists.cmake), so adding a
#   file there adds it to both builds.

cmake_minimum_required(VERSION 3.21)
project(SquareDesk LANGUAGES C CXX)

if(APPLE)
    message(FATAL_ERROR "The CMake build does not make the macOS app bundle yet (issue #11). "
        "Build with SquareDesk.pro, see README.txt.")
endif()

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
if(NOT CMAKE_BUILD_TYPE AND NOT CMAKE_CONFIGURATION_TYPES)
    # qmake's default on Linux, and what CI builds.
    set(CMAKE_BUILD_TYPE Release CACHE STRING "Debug, Release, RelWithDebInfo, ..." FORCE)
endif()

option(SQUAREDESK_TESTS "Build the unit tests in test123/tests" ON)
option(SQUAREDESK_ASAN "Build with AddressSanitizer" OFF)
option(SQUAREDESK_UBSAN "Build with UndefinedBehaviorSanitizer" OFF)

# The JUCE version, from ../juce-install, the one place it is written down.
file(STRINGS "${CMAKE_CURRENT_SOURCE_DIR}/juce-install" juce_line REGEX "^JUCE_VERSION=")
string(REGEX REPLACE "^JUCE_VERSION=\\$\\{JUCE_VERSION:-(.*)\\}$" "\\1" SQUAREDESK_JUCE_VERSION "${juce_line}")

list(APPEND CMAKE_MODULE_PATH "${CMAKE_CURRENT_SOURCE_DIR}/cmake")
include(QmakeLists)

# Sanitizers: the same flags as asan.pri, for everything built after this point except
#   JUCE, which (like in the qmake build) stays uninstrumented.
set(SANITIZER_FLAGS "")
if(SQUAREDESK_ASAN)
    list(APPEND SANITIZER_FLAGS -fsanitize=address -fno-omit-frame-pointer -fno-optimize-sibling-calls -O1 -g)
    add_compile_definitions(SQUAREDESK_ASAN)
endif()
if(SQUAREDESK_UBSAN)
    list(APPEND SANITIZER_FLAGS -fsanitize=undefined -fno-sanitize=vptr -fno-omit-frame-pointer -g)
    add_compile_definitions(SQUAREDESK_UBSAN)
endif()

find_package(Qt6 6.5 REQUIRED COMPONENTS
    Core Gui Widgets Sql Network PrintSupport Svg SvgWidgets Multimedia HttpServer Concurrent
    WebEngineWidgets Test)

include(ThirdParty)

# --- the app ----------------------------------------------------------------------------
set(SRC "${CMAKE_CURRENT_SOURCE_DIR}/test123")
squaredesk_qmake_list("${SRC}/sources.pri" SOURCES app_sources)
squaredesk_qmake_list("${SRC}/sources.pri" HEADERS app_headers)
squaredesk_qmake_list("${SRC}/sources.pri" FORMS app_forms)
squaredesk_qmake_list("${SRC}/sources.pri" RESOURCES app_resources)

# The conditional parts of sources.pri, for Linux: Qt WebEngine (USE_QWEBENGINE, see
#   test123.pro) with pdf.js's bridge, and no Apple Music.
list(APPEND app_sources
    "${SRC}/mainwindow_applemusic_other.cpp"
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/qpdfjs/src/communicator.cpp")
list(APPEND app_headers "${CMAKE_CURRENT_SOURCE_DIR}/third_party/qpdfjs/src/communicator.h")

add_executable(SquareDesk ${app_sources} ${app_headers} ${app_forms} ${app_resources})
set_target_properties(SquareDesk PROPERTIES
    AUTOMOC ON AUTOUIC ON AUTORCC ON
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/test123")
target_compile_definitions(SquareDesk PRIVATE USE_QWEBENGINE QT_QML_DEBUG_NO_WARNING)
target_include_directories(SquareDesk PRIVATE
    "${SRC}"
    "${CMAKE_CURRENT_SOURCE_DIR}/third_party/qpdfjs"
    "${SRC}/third_party/miniBPM"
    "${SRC}/third_party/soundtouch/include")
target_compile_options(SquareDesk PRIVATE -Wall -Wextra ${SANITIZER_FLAGS})
target_link_options(SquareDesk PRIVATE ${SANITIZER_FLAGS})

find_package(SQLite3 REQUIRED)
find_package(JPEG REQUIRED)
find_package(PNG REQUIRED)
find_package(CURL REQUIRED)
find_package(Freetype REQUIRED)
find_package(Fontconfig REQUIRED)
target_link_libraries(SquareDesk PRIVATE
    Qt6::Core Qt6::Gui Qt6::Widgets Qt6::Sql Qt6::Network Qt6::PrintSupport Qt6::Svg
    Qt6::SvgWidgets Qt6::Multimedia Qt6::HttpServer Qt6::Concurrent Qt6::WebEngineWidgets
    JUCEstatic taglib sdlib kfr
    SQLite::SQLite3 JPEG::JPEG PNG::PNG CURL::libcurl Freetype::Freetype Fontconfig::Fontconfig)

# sdinterface.cpp finds sd_calls.dat in ../Resources, relative to the binary.
add_custom_command(TARGET SquareDesk POST_BUILD
    COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_BINARY_DIR}/Resources"
    COMMAND ${CMAKE_COMMAND} -E copy_if_different "${SRC}/sd_calls.dat" "${CMAKE_BINARY_DIR}/Resources/"
    VERBATIM)

# --- the unit tests ---------------------------------------------------------------------
if(SQUAREDESK_TESTS)
    enable_testing()
    add_subdirectory(test123/tests)
endif()
