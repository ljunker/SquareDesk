#!/usr/bin/env bash
#
# Runs clang-tidy (settings in .clang-tidy) on the .cpp files of SquareDesk-DEV/test123 that
#   changed since <base>, and prints what it finds (issue #9).
#
#     SquareDesk-DEV/ci/tidy-changed.sh <base commit> <build dir with compile_commands.json>
#
# A report only: it exits 0 whatever clang-tidy finds.  CI runs it after the CMake build, which
#   writes compile_commands.json (CMAKE_EXPORT_COMPILE_COMMANDS).

set -uo pipefail

BASE=$1
BUILD=$2
cd "$(git rev-parse --show-toplevel)"

mapfile -t files < <(git diff --name-only --diff-filter=AM "$BASE" -- 'SquareDesk-DEV/test123/*.cpp' \
                     | grep -v '/tests/')
if [ ${#files[@]} -eq 0 ]; then
    echo "clang-tidy: no changed .cpp files in SquareDesk-DEV/test123."
    exit 0
fi

echo "clang-tidy on ${#files[@]} changed file(s): ${files[*]}"
# The build used gcc, so some of its warning flags are unknown to clang.
clang-tidy -p "$BUILD" --quiet --extra-arg=-Wno-unknown-warning-option --extra-arg=-Wno-unused-command-line-argument \
    "${files[@]}" 2>&1 | grep -v "^[0-9]* warnings\? generated" || true
exit 0
