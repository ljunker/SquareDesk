# Resolving the open issues #11, #12 and #35–#41

Notes from the branch `chore/resolve-open-issues`, which closes all of them.

## Decisions

- **#12, binaries**: the plan was to move the prebuilt VAMP host and plugins (macOS) to
  Git LFS, but GitHub refuses new LFS objects pushed to a public fork. So they stay plain
  Git files, and the fix is documentation only: `local_macosx/vamp/README.md` explains the
  cost, shallow clones, and how to remove the old copies (and the 2017 cuesheet zip) with
  `git filter-repo`. The history was not rewritten.
- **#11, CMake**: CMake builds the macOS bundle too (`cmake/MacBundle.cmake`, the
  counterpart of `deploy_macos.pri`). The qmake build stays for now and is built in CI as a
  separate job. CMake is the main Linux build in CI. There is no macOS
  workflow: the macOS build is checked by hand on a Mac, since hosted macOS runners often
  waited too long to start. The JUCE library on macOS still comes
  from `juce-install`, the same as with qmake. Building it from `JuceLibraryCode` with CMake
  would also work, but this way both builds link the same library. Removing qmake is the
  next step after a release has been built with CMake.
- **#35–#41, TODOs**: every `TODO(#n)` is either implemented or, where the code already did
  it, replaced by a comment that says where that happens. The obsolete ones:
  - the sort order is restored by `loadMusicList()`;
  - `pathStackPlaylists` is cleared at the start;
  - dragging inside a playlist is handled by the reorder branch;
  - waveform peaks are already computed per pixel;
  - focus after pause is already restored;
  - comments on the first SD line work, because the sequence is started before the comment
    is inserted.
- **New settings** go on a new Preferences tab, *Advanced*, so the existing tabs keep their
  layout: patter pause, long-tip second reminder, "break over starts next song", club event
  on the clock, stereo waveform, low-pass before section detection, types without BPM,
  beats per measure, audio output device, and "patter may match cuesheets".

## New testable classes (with unit tests)

| Class | Issue | What |
|---|---|---|
| `FlashCallPicker` | #41 | shuffled flash calls, no repeats within a round |
| `TypeTracker::typePerMinute` | #39 | clock coloring from the time segments |
| `SongMarkers` | #38 | toggle/next/previous marker |
| `CuesheetHtml` | #37 | QTextEdit HTML → semantic cuesheet HTML |
| `DancePaths` | #36 | dance file paths, frame names, ratings |
| `SDCommentSplitter` | #35 | comments around SD calls, both ways |

## Not verifiable on Linux

These need a manual check on a Mac:
- the macOS CMake build and bundle;
- the Eject button after copying to a drive;
- the audio output device switch;
- the long-tip sound;
- WKWebView pages.

The pull request lists them.
