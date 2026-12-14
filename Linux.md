# Building SquareDesk on Linux

The Linux build lives in one place:

- [`SquareDesk-DEV/ci/build-linux.sh`](SquareDesk-DEV/ci/build-linux.sh) does the
  build: KFR, sdlib, TagLib, libJUCEstatic and the app, each in its own folder under
  a build directory of your choice.
- [`.github/workflows/linux-build.yml`](.github/workflows/linux-build.yml) runs that
  script on Ubuntu 24.04 with Qt 6.8 on every push and pull request, starts the app
  once without a display as a smoke test, and runs the unit tests in
  `SquareDesk-DEV/test123/tests`. Its install steps are the up-to-date list of the
  packages the build needs.

If this file and the workflow disagree, the workflow is right.

## Prerequisites

- **Qt 6.8** with the modules `qthttpserver qtwebsockets qtmultimedia qtwebengine
  qtwebchannel qtpositioning`. Ubuntu's own Qt packages (6.4) are too old, so install
  Qt with the online installer or `aqtinstall`, and put its `bin` folder (with `qmake`)
  on your `PATH`.
- **The system packages** from the "Install system packages" step of the `build` job
  in the workflow (compilers, cmake, ninja, clang for KFR, and the `-dev` packages that
  JUCE and the app link against).
- **JUCE** in `/usr/share/juce/modules`, the path in the Projucer-generated Linux
  makefile for libJUCEstatic. A symlink to the `modules` folder of a JUCE checkout is
  enough. Use the version that `SquareDesk-DEV/juce-install` names:

  ```
  JUCE_VERSION=$(sed -n 's/^JUCE_VERSION=\${JUCE_VERSION:-\(.*\)}$/\1/p' SquareDesk-DEV/juce-install)
  git clone --depth 1 --branch "$JUCE_VERSION" https://github.com/juce-framework/JUCE.git ~/code/JUCE
  sudo mkdir -p /usr/share/juce
  sudo ln -sfn ~/code/JUCE/modules /usr/share/juce/modules
  ```

KFR, sdlib and TagLib come from `SquareDesk-DEV/third_party` and are built by the
script; nothing else needs to be cloned.

## Build

```
git clone https://github.com/ljunker/SquareDesk.git ~/code/SquareDesk
cd ~/code/SquareDesk
SquareDesk-DEV/ci/build-linux.sh ~/code/build-squaredesk
```

The app ends up in `~/code/build-squaredesk/test123/SquareDesk`, and the script copies
`sd_calls.dat` to `~/code/build-squaredesk/Resources/`, where the app looks for it.
See the comment at the top of the script for extra qmake arguments (for example
`CONFIG+=asan`), `KFR_PREFIX` and `CCACHE=0`.

## Run

```
~/code/build-squaredesk/test123/SquareDesk
```

Because the app finds `sd_calls.dat` relative to its own binary, it can be started
from any directory.

## Desktop launcher (GNOME, Xfce, ...)

Create `~/.local/share/applications/squaredesk.desktop`:

```
[Desktop Entry]
Type=Application
Name=SquareDesk
Comment=Launch SquareDesk
Exec=/home/<you>/code/build-squaredesk/test123/SquareDesk
Icon=/home/<you>/code/SquareDesk/SquareDesk-DEV/test123/desk1d.icns
```

Replace `<you>` with your user name; `.desktop` files do not expand `~`.
