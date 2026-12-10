#!/usr/bin/env bash
#
# Starts SquareDesk without a display, lets it run, and fails if it crashed (issue #21).
#
#     SquareDesk-DEV/ci/smoke-test.sh <path to SquareDesk binary> [seconds, default 20]
#
# The app has no "start, then quit" switch, so this runs it under timeout: still running when
#   the time is up (exit status 124) is a pass; any other exit -- a crash (134, 139), a
#   sanitizer report, or quitting early -- is a failure.  It runs with an empty HOME, i.e. as a
#   first start with no settings and no music folder.

set -uo pipefail

APP=$1
SECONDS_TO_RUN=${2:-20}

FAKE_HOME=$(mktemp -d)
LOG=$(mktemp)

QT_QPA_PLATFORM=offscreen HOME="$FAKE_HOME" timeout --signal=TERM "$SECONDS_TO_RUN" "$APP" >"$LOG" 2>&1
status=$?

cat "$LOG"
echo
if [ $status -eq 124 ]; then
    echo "smoke test passed: SquareDesk was still running after ${SECONDS_TO_RUN}s"
    exit 0
fi
echo "smoke test FAILED: SquareDesk exited with status $status within ${SECONDS_TO_RUN}s" >&2
exit 1
