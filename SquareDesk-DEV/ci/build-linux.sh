#!/usr/bin/env bash
#
# Builds SquareDesk on Linux, all the way to a linked binary (issue #21).  Used by
#   .github/workflows/linux-build.yml, and runnable by hand:
#
#     SquareDesk-DEV/ci/build-linux.sh <build dir> [extra qmake arguments...]
#
#   e.g.  ci/build-linux.sh ~/build-asan CONFIG+=asan
#
# Needs: Qt 6 (qmake on PATH), the JUCE modules at /usr/share/juce/modules (the path the
#   Projucer wrote into third_party/libJUCEstatic/Builds/LinuxMakefile, and the one
#   test123/thirdparty.pri looks in), clang (for KFR), cmake, ninja, and the -dev packages
#   listed in the workflow.
#
# Builds, in this order, each in its own folder under <build dir>:
#   kfr/                                   KFR, installed there (skipped if already there;
#                                          set KFR_PREFIX to use another install)
#   third_party/sdlib                      SD engine
#   third_party/taglib                     TagLib
#   third_party/libJUCEstatic              JUCE, the Debug configuration, because the app is
#                                          compiled with JUCE_DEBUG (see test123/test123.pro)
#   test123/SquareDesk                     the app
# and copies sd_calls.dat to Resources/, where the app looks for it (sdinterface.cpp).
#
# Set CCACHE=0 to build without ccache.

set -euo pipefail

if [ $# -lt 1 ]; then
    echo "usage: $0 <build dir> [extra qmake arguments...]" >&2
    exit 2
fi

SRC=$(cd "$(dirname "$0")/.." && pwd)    # SquareDesk-DEV
mkdir -p "$1"
BUILD=$(cd "$1" && pwd)
shift
JOBS=${JOBS:-$(nproc)}
KFR_PREFIX=${KFR_PREFIX:-$BUILD/kfr}

if [ "${CCACHE:-1}" != 0 ] && command -v ccache >/dev/null; then
    CC_WRAPPED="ccache gcc"
    CXX_WRAPPED="ccache g++"
else
    CC_WRAPPED="gcc"
    CXX_WRAPPED="g++"
fi
QMAKE_COMPILERS=("QMAKE_CC=$CC_WRAPPED" "QMAKE_CXX=$CXX_WRAPPED")

step() { echo; echo "=== $* ==="; }

if [ ! -f "$KFR_PREFIX/lib/libkfr_dsp.a" ]; then
    step "KFR -> $KFR_PREFIX"
    # One architecture (SSE4.1) instead of KFR's per-CPU libraries, so that there is a plain
    #   libkfr_dsp.a for thirdparty.pri to link, and it runs on any x86-64 CPU of the last 15 years.
    cmake -S "$SRC/third_party/kfr" -B "$BUILD/kfr-build" -G Ninja \
        -DCMAKE_BUILD_TYPE=Release -DCMAKE_CXX_COMPILER=clang++ \
        -DKFR_ENABLE_MULTIARCH=OFF -DKFR_ARCH=sse41 \
        -DCMAKE_INSTALL_PREFIX="$KFR_PREFIX"
    ninja -C "$BUILD/kfr-build" -j"$JOBS" install
fi

step "sdlib"
mkdir -p "$BUILD/third_party/sdlib"
( cd "$BUILD/third_party/sdlib" && qmake "$SRC/third_party/sdlib" "${QMAKE_COMPILERS[@]}" && make -j"$JOBS" )

step "taglib"
mkdir -p "$BUILD/third_party/taglib/taglib"
( cd "$BUILD/third_party/taglib/taglib" && qmake "$SRC/third_party/taglib/taglib" "${QMAKE_COMPILERS[@]}" && make -j"$JOBS" )

step "libJUCEstatic (Debug)"
# The Projucer's makefile builds next to itself, so build a copy of it in the build folder.
mkdir -p "$BUILD/third_party/libJUCEstatic"
cp -R "$SRC/third_party/libJUCEstatic/Builds" "$SRC/third_party/libJUCEstatic/JuceLibraryCode" \
    "$BUILD/third_party/libJUCEstatic/"
make -C "$BUILD/third_party/libJUCEstatic/Builds/LinuxMakefile" -j"$JOBS" CONFIG=Debug \
    CC="$CC_WRAPPED" CXX="$CXX_WRAPPED"

step "SquareDesk $*"
mkdir -p "$BUILD/test123"
( cd "$BUILD/test123" && \
  qmake "$SRC/test123/test123.pro" "${QMAKE_COMPILERS[@]}" "KFR_PREFIX=$KFR_PREFIX" "$@" && \
  make -j"$JOBS" )

mkdir -p "$BUILD/Resources"
cp "$SRC/test123/sd_calls.dat" "$BUILD/Resources/"

step "done: $BUILD/test123/SquareDesk"
