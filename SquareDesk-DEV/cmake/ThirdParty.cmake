# The libraries SquareDesk links, as CMake targets (issue #11).
#
#   sdlib, taglib    built from third_party/, with the file lists of their .pro files
#   JUCEstatic       built from third_party/libJUCEstatic/JuceLibraryCode and the JUCE modules
#                    in JUCE_MODULES, with the defines of the Projucer's Linux makefile
#   kfr              KFR_PREFIX if given, otherwise built from third_party/kfr with clang
#
# Our code in third_party/ is limited to these build descriptions; the trees themselves are
#   not edited (see third_party/README.md).

set(TP "${CMAKE_CURRENT_SOURCE_DIR}/third_party")

# --- sdlib ------------------------------------------------------------------------------
squaredesk_qmake_list("${TP}/sdlib/sdlib.pro" SOURCES sdlib_sources)
add_library(sdlib STATIC ${sdlib_sources})
target_include_directories(sdlib PUBLIC "${TP}/sdlib")
# The same warning classes sdlib.pro silences (issue #1755).
target_compile_options(sdlib PRIVATE -Wno-missing-field-initializers -Wno-switch
    -Wno-deprecated-declarations -Wno-unused-parameter -Wno-unused-const-variable)

# --- taglib -----------------------------------------------------------------------------
squaredesk_qmake_list("${TP}/taglib/taglib/taglib.pro" SOURCES taglib_sources)
squaredesk_qmake_list("${TP}/taglib/taglib/taglib.pro" INCLUDEPATH taglib_includes)
add_library(taglib STATIC ${taglib_sources})
target_include_directories(taglib PRIVATE ${taglib_includes} "${TP}/taglib/taglib")
target_include_directories(taglib PUBLIC
    "${TP}/taglib" "${TP}/taglib/taglib" "${TP}/taglib/taglib/toolkit"
    "${TP}/taglib/taglib/mpeg/id3v2" "${TP}/taglib/taglib/riff" "${TP}/taglib/taglib/riff/wav")
target_compile_definitions(taglib PRIVATE MAKE_TAGLIB_LIB WITH_ASF WITH_MP4)
find_package(ZLIB REQUIRED)
target_link_libraries(taglib PUBLIC ZLIB::ZLIB)

# --- JUCE -------------------------------------------------------------------------------
#   The Projucer's Linux makefile (third_party/libJUCEstatic/Builds/LinuxMakefile) builds the
#   Debug configuration for the app, because test123 is compiled with JUCE_DEBUG (see
#   thirdparty.pri); this does the same, so headers and library agree on JUCE's object
#   layout (test123.pro explains why that matters).
set(JUCE_MODULES "/usr/share/juce/modules" CACHE PATH "The modules folder of a JUCE checkout")
if(NOT EXISTS "${JUCE_MODULES}/juce_core/juce_core.h")
    message(FATAL_ERROR "No JUCE modules in JUCE_MODULES=${JUCE_MODULES}. "
        "Point it at the modules folder of JUCE ${SQUAREDESK_JUCE_VERSION} (see ../Linux.md).")
endif()

find_package(Threads REQUIRED)
find_package(PkgConfig REQUIRED)
pkg_check_modules(JUCE_DEPS REQUIRED IMPORTED_TARGET freetype2 fontconfig libcurl gtk+-x11-3.0)
pkg_check_modules(WEBKIT IMPORTED_TARGET webkit2gtk-4.1)
if(NOT WEBKIT_FOUND)
    pkg_check_modules(WEBKIT REQUIRED IMPORTED_TARGET webkit2gtk-4.0)
endif()

set(juce_defines
    LINUX=1 DEBUG=1 _DEBUG=1 JUCE_PROJUCER_VERSION=0x90002
    JUCE_MODULE_AVAILABLE_juce_audio_basics=1 JUCE_MODULE_AVAILABLE_juce_audio_formats=1
    JUCE_MODULE_AVAILABLE_juce_audio_processors=1
    JUCE_MODULE_AVAILABLE_juce_audio_processors_headless=1 JUCE_MODULE_AVAILABLE_juce_core=1
    JUCE_MODULE_AVAILABLE_juce_data_structures=1 JUCE_MODULE_AVAILABLE_juce_dsp=1
    JUCE_MODULE_AVAILABLE_juce_events=1 JUCE_MODULE_AVAILABLE_juce_graphics=1
    JUCE_MODULE_AVAILABLE_juce_gui_basics=1 JUCE_MODULE_AVAILABLE_juce_gui_extra=1
    JUCE_WEBVIEW_INTEROP_LIBRARY_VERSION="1.0.0" JUCE_GLOBAL_MODULE_SETTINGS_INCLUDED=1
    JUCE_PLUGINHOST_VST=0 JUCE_PLUGINHOST_VST3=1 JUCE_PLUGINHOST_AU=1
    JUCE_STRICT_REFCOUNTEDPOINTER=1 JUCE_STANDALONE_APPLICATION=1 JUCER_LINUX_MAKE_6D53C8B4=1
    JUCE_APP_VERSION=1.0.0 JUCE_APP_VERSION_HEX=0x10000
    JUCE_USE_EXTERNAL_TEMPORARY_SUBPROCESS=1)
# JUCE is not our code: no warnings, and -O0 -g like the makefile's Debug configuration,
#   whatever CMAKE_BUILD_TYPE says (and without its NDEBUG).
set(juce_options -w -O0 -g -UNDEBUG)
set(juce_makefile_dir "${TP}/libJUCEstatic/Builds/LinuxMakefile")

# The makefile's pre-build step: JUCE's web browser component runs a helper program, which
#   is built first and then embedded into the library as binary data.
set(juce_pre_build "${CMAKE_CURRENT_BINARY_DIR}/juce_pre_build")
foreach(helper LinuxSubprocessHelper SimpleBinaryBuilder)
    add_executable(juce_${helper} "${juce_makefile_dir}/make_helpers/juce_${helper}.cpp")
    target_compile_definitions(juce_${helper} PRIVATE ${juce_defines})
    target_compile_options(juce_${helper} PRIVATE ${juce_options})
    target_include_directories(juce_${helper} PRIVATE "${TP}/libJUCEstatic/JuceLibraryCode" "${JUCE_MODULES}")
    target_link_libraries(juce_${helper} PRIVATE PkgConfig::JUCE_DEPS PkgConfig::WEBKIT Threads::Threads ${CMAKE_DL_LIBS} rt)
endforeach()
# JUCE looks the helper up by the makefile's name for it.
set_target_properties(juce_LinuxSubprocessHelper PROPERTIES OUTPUT_NAME juce_linux_subprocess_helper)
add_custom_command(
    OUTPUT "${juce_pre_build}/juce_LinuxSubprocessHelperBinaryData.cpp"
           "${juce_pre_build}/juce_LinuxSubprocessHelperBinaryData.h"
    COMMAND ${CMAKE_COMMAND} -E make_directory "${juce_pre_build}"
    # The builder takes its paths relative to the working directory, as in the makefile.
    COMMAND juce_SimpleBinaryBuilder $<TARGET_FILE_NAME:juce_LinuxSubprocessHelper> juce_pre_build
            juce_LinuxSubprocessHelperBinaryData LinuxSubprocessHelperBinaryData
    WORKING_DIRECTORY "${CMAKE_CURRENT_BINARY_DIR}"
    DEPENDS juce_SimpleBinaryBuilder juce_LinuxSubprocessHelper
    VERBATIM)

file(GLOB juce_sources CONFIGURE_DEPENDS
    "${TP}/libJUCEstatic/JuceLibraryCode/include_*.cpp"
    "${TP}/libJUCEstatic/JuceLibraryCode/include_*.c")
add_library(JUCEstatic STATIC ${juce_sources}
    "${juce_pre_build}/juce_LinuxSubprocessHelperBinaryData.cpp")
target_include_directories(JUCEstatic PRIVATE
    "${TP}/libJUCEstatic/JuceLibraryCode" "${juce_pre_build}"
    "${JUCE_MODULES}/juce_audio_processors_headless/format_types/VST3_SDK")
target_include_directories(JUCEstatic PUBLIC "${JUCE_MODULES}")
target_compile_definitions(JUCEstatic PRIVATE ${juce_defines}
    JucePlugin_Build_VST=0 JucePlugin_Build_VST3=0 JucePlugin_Build_AU=0
    JucePlugin_Build_AUv3=0 JucePlugin_Build_AAX=0 JucePlugin_Build_Standalone=0
    JucePlugin_Build_Unity=0 JucePlugin_Build_LV2=0)
target_compile_definitions(JUCEstatic PUBLIC JUCE_DEBUG)
target_compile_options(JUCEstatic PRIVATE ${juce_options})
target_link_libraries(JUCEstatic
    PRIVATE PkgConfig::JUCE_DEPS PkgConfig::WEBKIT
    PUBLIC Threads::Threads ${CMAKE_DL_LIBS})

# --- KFR --------------------------------------------------------------------------------
#   KFR has to be compiled with clang, so it cannot be an add_subdirectory() of a GCC build.
#   Either give KFR_PREFIX (an install of third_party/kfr, as ci/build-linux.sh makes), or
#   let this build it with ExternalProject, the way build-linux.sh does: one architecture
#   (SSE4.1), so that there is a plain libkfr_dsp.a.
set(KFR_PREFIX "" CACHE PATH "An existing KFR install; empty: build third_party/kfr")
if(NOT KFR_PREFIX)
    include(ExternalProject)
    find_program(CLANGXX NAMES clang++ REQUIRED)
    set(KFR_PREFIX "${CMAKE_BINARY_DIR}/kfr")
    ExternalProject_Add(kfr_build
        SOURCE_DIR "${TP}/kfr"
        CMAKE_ARGS -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=${CLANGXX}
                   -DKFR_ENABLE_MULTIARCH=OFF -DKFR_ARCH=sse41
                   -DCMAKE_INSTALL_PREFIX=${KFR_PREFIX} -DCMAKE_INSTALL_LIBDIR=lib
        BUILD_BYPRODUCTS "${KFR_PREFIX}/lib/libkfr_dsp.a" "${KFR_PREFIX}/lib/libkfr_io.a")
endif()
add_library(kfr INTERFACE)
target_include_directories(kfr INTERFACE "${TP}/kfr/include")
target_link_libraries(kfr INTERFACE "${KFR_PREFIX}/lib/libkfr_dsp.a" "${KFR_PREFIX}/lib/libkfr_io.a")
if(TARGET kfr_build)
    add_dependencies(kfr kfr_build)
endif()
