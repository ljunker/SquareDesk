# Contributing to SquareDesk

This is the one guide for working on SquareDesk: how to build it, how the code is
organized, how to test and debug it, and the conventions for changes. It replaces
`WARP.md` and the overview in `SquareDesk-DEV/AGENTS.md` (issue #20); tool-specific files such
as `AGENTS.md` only point here.

- [Building](#building)
- [Where things are](#where-things-are)
- [Tests and CI](#tests-and-ci)
- [Debugging](#debugging)
- [Conventions](#conventions)

## Building

SquareDesk is a Qt 6 / C++17 application. macOS (ARM64) is the main platform; Linux is
built and tested in CI. Windows is no longer supported.

### Getting the code

The history holds every version of the prebuilt macOS VAMP binaries, so a full clone is
large. `git clone --depth 1` is enough for building; see
[`SquareDesk-DEV/local_macosx/vamp/README.md`](SquareDesk-DEV/local_macosx/vamp/README.md)
for why they are not in Git LFS and how the old copies could be removed (issue #12).

### macOS

The full steps are in [`SquareDesk-DEV/README.txt`](SquareDesk-DEV/README.txt). In short:

1. Install Qt 6 with QtCreator (with WebEngine, WebChannel, WebSockets, Positioning and
   Multimedia) and Xcode.
2. Run `zsh SquareDesk-DEV/juce-install` once, and again whenever a pull changes the
   JUCE version. It installs JUCE and builds `libJUCEstatic`.
3. Build SoundTouch once: `cd SquareDesk-DEV/test123/third_party/soundtouch && cmake . && make -j`.
4. Open `SquareDesk-DEV/SquareDesk.pro` in QtCreator, give the Debug and Release
   configurations their own build directories (not QtCreator's default ones), and build.

Machine-specific settings are qmake variables, set in QtCreator under *Projects > Build &
Run > Build > qmake step > Additional arguments*, never by editing `test123.pro`:

| Variable | Default |
|---|---|
| `MAC_SDK` | the SDK of the active Xcode (`xcrun --sdk macosx --show-sdk-version`), e.g. `macosx26.0` |
| `JUCE_ROOT` | `~/JUCEProjects/libJUCEstatic` |
| `JUCE_MODULES` | `/Applications/JUCE` |
| `CODESIGN_ID` | the maintainer's certificate; use `CODESIGN_ID=-` to sign ad hoc |

After changing `MAC_SDK`, delete `.qmake.stash` at the top of the build directory.

Releases (signing, notarization, DMG) are made with `releaseSquareDesk.command` from the
Release build's `test123` directory; see `README.txt`.

The CMake build makes the same `SquareDesk.app` (issue #11), after steps 1 to 3:

```
cmake -S SquareDesk-DEV -B ~/build-cmake -G Ninja -DCMAKE_PREFIX_PATH=<Qt>/6.8.3/macos
cmake --build ~/build-cmake
ctest --test-dir ~/build-cmake --output-on-failure
open ~/build-cmake/test123/SquareDesk.app
```

Its settings match the qmake variables above: `JUCE_ROOT`, `JUCE_MODULES` (the `modules`
folder itself, default `/Applications/JUCE/modules`), `SQUAREDESK_CODESIGN_ID` (`-` signs
ad hoc, empty skips signing) and `CMAKE_OSX_SYSROOT` for the SDK. The bundle is put together
by [`SquareDesk-DEV/cmake/MacBundle.cmake`](SquareDesk-DEV/cmake/MacBundle.cmake), the
counterpart of `test123/deploy_macos.pri`; the release scripts are copied next to it as before.

### Linux

[`Linux.md`](Linux.md) has the prerequisites (Qt 6.8, the packages, JUCE in
`/usr/share/juce/modules`). Then either:

```
SquareDesk-DEV/ci/build-linux.sh ~/build-squaredesk          # qmake, what CI builds
~/build-squaredesk/test123/SquareDesk
```

or, with CMake (issue #11), the build CI makes first:

```
cmake -S SquareDesk-DEV -B ~/build-cmake -G Ninja -DCMAKE_PREFIX_PATH=<Qt>/6.8.3/gcc_64
cmake --build ~/build-cmake
ctest --test-dir ~/build-cmake --output-on-failure
~/build-cmake/test123/SquareDesk
```

The CMake build reads its file lists from the qmake files (`test123/sources.pri`, the
`.pro` files of sdlib, TagLib and the tests), so a new source file is added in one place
and both builds pick it up. Its options are listed at the top of
[`SquareDesk-DEV/CMakeLists.txt`](SquareDesk-DEV/CMakeLists.txt).

## Where things are

```
SquareDesk-DEV/
├── SquareDesk.pro, CMakeLists.txt   the two builds
├── test123/                         the app (the name is historical)
│   ├── test123.pro                  build configuration; sources.pri, thirdparty.pri,
│   │                                  deploy_macos.pri and asan.pri hold the rest
│   ├── mainwindow*.cpp              MainWindow, split by topic (see below)
│   ├── tests/                       unit tests (Qt Test)
│   └── third_party/                 vendored files that have to sit next to the app
├── third_party/                     vendored libraries: sdlib, TagLib, KFR, qpdfjs,
│                                      libJUCEstatic, Taminations (see its README.md)
├── ci/                              the scripts CI runs; they work by hand, too
├── local_macosx/                    prebuilt macOS binaries (VAMP), see its README.md
└── juce-install                     installs JUCE; also names the JUCE version
```

### MainWindow

`MainWindow` is one class whose member functions are spread over many
`mainwindow_*.cpp` files, one topic each: the Music tab (playback, loop points, the song
table, scanning the music folder), the Cuesheet tab, the SD tab, and the rest. The
authoritative list of which file holds what is the comment at the top of
[`test123/mainwindow.h`](SquareDesk-DEV/test123/mainwindow.h); keep it up to date when you
add a file. Globals and helpers shared by these files are declared in
`mainwindow_internal.h`, `mainwindow_sd_internal.h` and `mainwindow_cuesheets_internal.h`.

New logic that does not need the window goes into its own class, so that it can be unit
tested: `SDOutputParser`, `CuesheetMatcher`, `LabelParser`, `PlaylistCsv` and
`EmbeddedServer` are examples.

### The other parts

- **Audio**: `flexible_audio`, `audiodecoder*`, `playerthread.h` (Qt Multimedia
  everywhere), SoundTouch for pitch and tempo, KFR filters, JUCE for the LoudMax plugin,
  and VAMP (`vamp-simple-host`) for beat, bar and section detection.
- **SD** (the choreography engine): `third_party/sdlib`, driven from its own thread by
  `sdinterface.cpp`; `SDOutputParser` reads what it prints, `squaredancerscene` draws the
  dancers.
- **Taminations**: `embeddedserver` serves the vendored web app to the Taminations tab.
- **Settings**: `prefsmanager` for preferences local to one machine, `songsettings` for
  per-song data in `<music folder>/.squaredesk/SquareDesk.sqlite3`, which is shared
  between a user's machines.
- **Dance programs**: `danceprograms.cpp` holds the call lists that are written to the
  music folder's `reference/` folder.

## Tests and CI

The unit tests are in `SquareDesk-DEV/test123/tests`, one folder per class. With qmake:

```
mkdir build-tests && cd build-tests
qmake ../SquareDesk-DEV/test123/tests/tests.pro && make -j && QT_QPA_PLATFORM=offscreen make check
```

or `ctest` in a CMake build. To add a test, add a folder with a `.pro` file like the
others and list it in `tests.pro`; the CMake build finds it from there.

[`.github/workflows/linux-build.yml`](.github/workflows/linux-build.yml) runs on every push
and pull request:

- **clang-format** on the changed lines (`ci/check-format.sh`),
- the **CMake build** with `ctest`, a 20-second **smoke test** without a display
  (`ci/smoke-test.sh`) and a **clang-tidy** report on the changed files (it does not fail
  the job),
- the **qmake build** (`ci/build-linux.sh`) and its smoke test, as long as qmake is kept,
- the qmake build with **ASan and UBSan**, its unit tests and smoke test,
- the **unit tests** built with qmake.

[`.github/workflows/macos-build.yml`](.github/workflows/macos-build.yml) builds the macOS
bundle with CMake on Apple silicon (ad hoc signed) and runs the unit tests. It is marked
`continue-on-error` until it has been seen to work.

## Debugging

- **Logs**: `<music folder>/.squaredesk/debug.log` (the folder is hidden; Cmd-Shift-. in
  Finder shows it). Release builds log only serious errors.
- **Logging categories**: debug output that is worth keeping uses
  `qCDebug(<category>)` with a category from `test123/logging.h`, not a commented-out
  `qDebug()`. Switch it on at runtime:

  ```
  QT_LOGGING_RULES="squaredesk.sd.levels.debug=true" SquareDesk
  QT_LOGGING_RULES="squaredesk.*.debug=true" SquareDesk
  ```

- **The database**: "DB Browser for SQLite" opens `.squaredesk/SquareDesk.sqlite3`.
- **Crashes and hangs**: read [`SquareDesk-DEV/ASAN.md`](SquareDesk-DEV/ASAN.md) before
  spending long on one, especially at quit time. Build with `CONFIG+=asan` (qmake) or
  `-DSQUAREDESK_ASAN=ON` (CMake). In issues #1686 and #1266 the crash reports named an
  innocent destructor; ASan named the real cause in one run. `ASAN.md` also describes two
  things that look like hangs and are not: JUCE assertions stopping the process under
  lldb, and QtCreator's QML debug server blocking at shutdown.

## Conventions

- **Formatting**: `.clang-format` in the repository root. Format what you change with
  `git clang-format origin/master`; CI checks the changed lines only, so there is no need
  to reformat code you did not touch. `.clang-tidy` lists the checks of the tidy report.
- **Vendored code** in `third_party/` and `test123/third_party/` is not edited; see
  [`SquareDesk-DEV/third_party/README.md`](SquareDesk-DEV/third_party/README.md) for how to
  update it.
- **TODOs** name their issue: `// TODO(#123): ...`. Open an issue for a new one rather
  than leaving a bare `TODO`.
- **Debug output**: a logging category (see above), not a commented-out `qDebug()`.
- **Dead code** is deleted, not commented out; Git keeps it.
- **Branches** are named after what they do (`fix/cuesheet-download`,
  `docs/contributing`), and changes go to `master` through pull requests that CI has
  checked.
- **Commit messages**: a short summary line in the imperative, then what changed and why.
  Reference the issue (`Closes #123`, `Refs #123`).
- **Planning notes**: notes and plans made while working on something (by hand or with
  an assistant) go into a `history/` folder, not the repository root.
