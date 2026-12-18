#!/bin/bash
# Builds SquareDesk (CMake, Release) and installs it in /Applications on this Mac.
#
#     SquareDesk-DEV/install-local.sh
#
#   Only after a successful build:
#     1. the backup, SquareDesk-<version>.app, goes to the Trash
#     2. the installed SquareDesk.app is renamed to SquareDesk-<version>.app
#     3. the new SquareDesk.app is put in its place
#   <version> is that of the installed app; backups of other versions are left alone.
#
#   Settings (environment variables):
#     BUILD_DIR    build directory             (~/build-cmake)
#     QT_PREFIX    where Qt is installed       (/opt/homebrew)
#     CODESIGN_ID  codesign identity           (-, ad hoc)
#     APPS_DIR     where the app is installed  (/Applications)

set -euo pipefail

SRC_DIR="$(cd "$(dirname "${BASH_SOURCE[0]}")" && pwd)"
BUILD_DIR="${BUILD_DIR:-$HOME/build-cmake}"
QT_PREFIX="${QT_PREFIX:-/opt/homebrew}"
CODESIGN_ID="${CODESIGN_ID:--}"
APPS_DIR="${APPS_DIR:-/Applications}"

INSTALLED="$APPS_DIR/SquareDesk.app"
BUILT="$BUILD_DIR/test123/SquareDesk.app"
STAGED="$APPS_DIR/.SquareDesk-new.app"

die() { echo "error: $*" >&2; exit 1; }

check_not_running() {
    if pgrep -x SquareDesk >/dev/null; then
        die "SquareDesk is running. Quit it and run this script again."
    fi
}

check_not_running

echo "==> Building in $BUILD_DIR"
cmake -S "$SRC_DIR" -B "$BUILD_DIR" \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_PREFIX_PATH="$QT_PREFIX" \
    -DSQUAREDESK_CODESIGN_ID="$CODESIGN_ID"
cmake --build "$BUILD_DIR" --target SquareDesk --parallel "$(sysctl -n hw.ncpu)"

[[ -x "$BUILT/Contents/MacOS/SquareDesk" ]] || die "the build made no $BUILT"

# Copy first, so that a failed copy leaves the installed app and its backup as they are.
echo "==> Copying the new app"
trap 'rm -rf "$STAGED"' EXIT
rm -rf "$STAGED"
ditto "$BUILT" "$STAGED"
if [[ -n "$CODESIGN_ID" ]]; then
    codesign --verify "$STAGED"
fi

check_not_running       # the build takes a while

if [[ -e "$INSTALLED" ]]; then
    version="$(/usr/libexec/PlistBuddy -c 'Print CFBundleShortVersionString' "$INSTALLED/Contents/Info.plist")"
    [[ -n "$version" ]] || die "$INSTALLED has no version"
    backup="$APPS_DIR/SquareDesk-$version.app"
    if [[ -e "$backup" ]]; then
        echo "==> Moving $backup to the Trash"
        trash "$backup"
    fi
    echo "==> Renaming the installed app to $backup"
    mv "$INSTALLED" "$backup"
fi

mv "$STAGED" "$INSTALLED"
echo "==> Installed $INSTALLED"
