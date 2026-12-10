#!/usr/bin/env bash
#
# Fails if the lines changed since <base> are not formatted per .clang-format (issue #9).
#
#     SquareDesk-DEV/ci/check-format.sh <base commit>      e.g. origin/master
#
# Only the CHANGED lines of SquareDesk's own code (SquareDesk-DEV/test123) are checked, so code
#   nobody touched does not have to be reformatted first.  To fix what it reports:
#
#     git clang-format <base commit>
#
# Uses git-clang-format, which comes with clang-format.

set -uo pipefail

BASE=$1
cd "$(git rev-parse --show-toplevel)"

out=$(git clang-format --diff --extensions cpp,h,mm "$BASE" -- SquareDesk-DEV/test123 2>&1)

if [ -z "$out" ] || [[ "$out" == *"no modified files to format"* ]] || [[ "$out" == *"did not modify any files"* ]]; then
    echo "clang-format: the changed lines are formatted."
    exit 0
fi

echo "$out"
echo
echo "clang-format: the changed lines above are not formatted per .clang-format." >&2
echo "  Fix them with:  git clang-format $BASE" >&2
exit 1
