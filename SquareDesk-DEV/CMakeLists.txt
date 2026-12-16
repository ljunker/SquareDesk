# CMake build for SquareDesk (issue #11), Linux and macOS.  The qmake build (SquareDesk.pro)
#   still works next to it, until it is removed.
#
#     cmake -S SquareDesk-DEV -B build -G Ninja -DCMAKE_PREFIX_PATH=<Qt>/6.8.3/gcc_64
#     cmake --build build
#     ctest --test-dir build --output-on-failure
#
#   Linux: the app ends up in build/test123/SquareDesk, next to build/Resources/sd_calls.dat
#   (the layout ci/build-linux.sh makes, and where sdinterface.cpp looks).
#
#   macOS (Apple silicon): -DCMAKE_PREFIX_PATH=<Qt>/6.8.3/macos makes build/test123/SquareDesk.app,
#   the bundle deploy_macos.pri makes (cmake/MacBundle.cmake), signed with SQUAREDESK_CODESIGN_ID.
#   Run ../juce-install first: it builds the JUCE library this links (JUCE_ROOT).
#
#   Options:
#     -DJUCE_MODULES=<path>     the modules folder of JUCE (Linux: /usr/share/juce/modules,
#                               macOS: /Applications/JUCE/modules)
#     -DJUCE_ROOT=<path>        macOS: the libJUCEstatic project (~/JUCEProjects/libJUCEstatic)
#     -DSQUAREDESK_WEBENGINE=ON Qt WebEngine and pdf.js (default on Linux; macOS uses WKWebView)
#     -DSQUAREDESK_CODESIGN_ID=<identity>  macOS: codesign identity, "-" ad hoc, "" no signing
#     -DCMAKE_OSX_SYSROOT=<sdk> macOS: the SDK (qmake's MAC_SDK); default: the one xcrun finds
#     -DKFR_PREFIX=<path>       use an installed KFR instead of building third_party/kfr
#     -DSQUAREDESK_ASAN=ON      AddressSanitizer build of the app and the tests (asan.pri)
#     -DSQUAREDESK_UBSAN=ON     UndefinedBehaviorSanitizer build (asan.pri)
#     -DSQUAREDESK_TESTS=OFF    skip the unit tests in test123/tests
#
#   Source files are listed once, in the qmake files: test123/sources.pri, the .pro files of
#   sdlib, taglib and the tests.  CMake reads them (cmake/QmakeLists.cmake), so adding a
#   file there adds it to both builds.

cmake_minimum_required(VERSION 3.21)
# test123.pro: QMAKE_MACOSX_DEPLOYMENT_TARGET; Apple silicon only, like juce-install's build
set(CMAKE_OSX_DEPLOYMENT_TARGET "13.0" CACHE STRING "Minimum macOS version")
set(CMAKE_OSX_ARCHITECTURES "arm64" CACHE STRING "macOS architectures")
project(SquareDesk LANGUAGES C CXX)
if(APPLE)
    enable_language(OBJCXX)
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
# test123.pro: macOS shows web pages with WKWebView unless CONFIG+=webengine
if(APPLE)
    option(SQUAREDESK_WEBENGINE "Use Qt WebEngine (and pdf.js) for web pages" OFF)
else()
    option(SQUAREDESK_WEBENGINE "Use Qt WebEngine (and pdf.js) for web pages" ON)
endif()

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

set(qt_components Core Gui Widgets Sql Network PrintSupport Svg SvgWidgets Multimedia HttpServer
    Concurrent Test)
if(SQUAREDESK_WEBENGINE)
    list(APPEND qt_components WebEngineWidgets)
endif()
find_package(Qt6 6.5 REQUIRED COMPONENTS ${qt_components})

include(ThirdParty)

# --- the app ----------------------------------------------------------------------------
set(SRC "${CMAKE_CURRENT_SOURCE_DIR}/test123")
squaredesk_qmake_list("${SRC}/sources.pri" SOURCES app_sources)
squaredesk_qmake_list("${SRC}/sources.pri" HEADERS app_headers)
squaredesk_qmake_list("${SRC}/sources.pri" FORMS app_forms)
squaredesk_qmake_list("${SRC}/sources.pri" RESOURCES app_resources)

# The conditional parts of sources.pri: Qt WebEngine (USE_QWEBENGINE, see test123.pro) with
#   pdf.js's bridge, or WKWebView; Apple Music and the other Objective-C++ parts on macOS.
if(SQUAREDESK_WEBENGINE)
    list(APPEND app_sources "${CMAKE_CURRENT_SOURCE_DIR}/third_party/qpdfjs/src/communicator.cpp")
    list(APPEND app_headers "${CMAKE_CURRENT_SOURCE_DIR}/third_party/qpdfjs/src/communicator.h")
else()
    list(APPEND app_sources "${SRC}/sdwebview.mm")
endif()
if(APPLE)
    squaredesk_qmake_list("${SRC}/sources.pri" OBJECTIVE_SOURCES app_objc_sources)
    list(APPEND app_sources ${app_objc_sources})
else()
    list(APPEND app_sources "${SRC}/mainwindow_applemusic_other.cpp" "${SRC}/remoteqrcode_other.cpp")
endif()

add_executable(SquareDesk ${app_sources} ${app_headers} ${app_forms} ${app_resources})
set_target_properties(SquareDesk PROPERTIES
    AUTOMOC ON AUTOUIC ON AUTORCC ON
    RUNTIME_OUTPUT_DIRECTORY "${CMAKE_BINARY_DIR}/test123")
target_compile_definitions(SquareDesk PRIVATE QT_QML_DEBUG_NO_WARNING)
if(SQUAREDESK_WEBENGINE)
    target_compile_definitions(SquareDesk PRIVATE USE_QWEBENGINE)
    target_include_directories(SquareDesk PRIVATE "${CMAKE_CURRENT_SOURCE_DIR}/third_party/qpdfjs")
endif()
target_include_directories(SquareDesk PRIVATE
    "${SRC}"
    "${SRC}/third_party/miniBPM"
    "${SRC}/third_party/soundtouch/include")
target_compile_options(SquareDesk PRIVATE -Wall -Wextra ${SANITIZER_FLAGS})
target_link_options(SquareDesk PRIVATE ${SANITIZER_FLAGS})

list(TRANSFORM qt_components PREPEND "Qt6::" OUTPUT_VARIABLE qt_targets)
list(REMOVE_ITEM qt_targets Qt6::Test)
target_link_libraries(SquareDesk PRIVATE ${qt_targets} JUCEstatic taglib sdlib kfr)

if(APPLE)
    # test123.pro and thirdparty.pri
    target_compile_definitions(SquareDesk PRIVATE QT_NO_USE_NODISCARD_FILE_OPEN)
    target_link_libraries(SquareDesk PRIVATE
        "-framework CoreFoundation" "-framework AppKit" "-framework MediaPlayer"
        "-framework QuartzCore" "-framework CoreImage" "-framework Security" "-framework Accelerate" "-framework WebKit"
        "-framework AudioToolbox" "-framework CoreAudioKit" "-framework iTunesLibrary")
    # the VAMP dylibs sit next to the executable (sources.pri's rpaths)
    set_target_properties(SquareDesk PROPERTIES
        BUILD_RPATH "@loader_path/../;@executable_path/../")
    include(MacBundle)
    squaredesk_mac_bundle(SquareDesk)
else()
    find_package(SQLite3 REQUIRED)
    find_package(JPEG REQUIRED)
    find_package(PNG REQUIRED)
    find_package(CURL REQUIRED)
    find_package(Freetype REQUIRED)
    find_package(Fontconfig REQUIRED)
    target_link_libraries(SquareDesk PRIVATE
        SQLite::SQLite3 JPEG::JPEG PNG::PNG CURL::libcurl Freetype::Freetype Fontconfig::Fontconfig)

    # sdinterface.cpp finds sd_calls.dat in ../Resources, relative to the binary.
    add_custom_command(TARGET SquareDesk POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E make_directory "${CMAKE_BINARY_DIR}/Resources"
        COMMAND ${CMAKE_COMMAND} -E copy_if_different "${SRC}/sd_calls.dat" "${CMAKE_BINARY_DIR}/Resources/"
        VERBATIM)
endif()

# --- the unit tests ---------------------------------------------------------------------
if(SQUAREDESK_TESTS)
    enable_testing()
    add_subdirectory(test123/tests)
endif()
