[![Linux build](https://github.com/ljunker/SquareDesk/actions/workflows/linux-build.yml/badge.svg?branch=master)](https://github.com/ljunker/SquareDesk/actions/workflows/linux-build.yml)

# About this fork
This is a fork of [mpogue2/SquareDesk](https://github.com/mpogue2/SquareDesk), the
SquareDesk app by Mike Pogue and Dan Lyke. The app and its features are theirs; this
fork works on the engineering around it:

- a Linux build that CI compiles, links and starts on every push and pull request,
  also under AddressSanitizer and UndefinedBehaviorSanitizer,
- unit tests (Qt Test) for the logic that does not need the main window, with some of
  that logic moved out of `MainWindow` into classes of its own,
- clang-format and clang-tidy checks, and a CMake build next to the qmake one,
- fixes found along the way (cuesheet downloads, cuesheet matching, the embedded
  Taminations server, SD resolve hints).

Changes here are made on branches and merged into `master` through pull requests. Upstream
changes come in by merging `mpogue2/SquareDesk`'s `master`; changes from here that make
sense upstream can be offered there as pull requests.

# Building
On macOS, follow [`SquareDesk-DEV/README.txt`](SquareDesk-DEV/README.txt): Qt 6 with
QtCreator, Xcode, `juce-install`, then open `SquareDesk-DEV/SquareDesk.pro`.

On Linux, with the prerequisites from [`Linux.md`](Linux.md):

```
SquareDesk-DEV/ci/build-linux.sh ~/build-squaredesk
~/build-squaredesk/test123/SquareDesk
```

[`CONTRIBUTING.md`](CONTRIBUTING.md) covers the rest: the CMake build, where things are
in the code, tests, debugging and conventions.

# Introduction
SquareDesk is a super-powerful Open Source tool for for Modern Western Square 
Dance callers with MacOS computers.  It includes a music player, 
a cuesheet editor, and a powerful graphical version of the SD checker mover program.

And, SquareDesk is under an Open Source license, so any programmer can modify
SquareDesk itself to add cool new features or fix bugs!

# How to get it
Released versions come from upstream: the Quick Reference Manual in the upstream wiki
explains how to get started.
https://github.com/mpogue2/SquareDesk/wiki/SquareDesk-Quick-Reference-Manual

# Music playback tab
The MUSIC tab is the main tab for playback of MP3 files.  Automatic
timers mean that you don't have to remember to press a Start Timer button!
Automatic section detection allows you to find the best
possible loop points, while automatic beat and measure detection 
makes it really easy to create seamless loops for patter.

SquareDesk has two primary viewing modes, DARK MODE:

![image](https://raw.githubusercontent.com/mpogue2/SquareDesk/master/SquareDesk-DEV/test123/docs/graphics/DarkMusicTab.png)

and LIGHT MODE:

![LightModeMusicTab](https://github.com/user-attachments/assets/23e0c20c-1619-4ba9-9b24-13f5aa9bf4e6)

## Phone remote control
A phone can control playback while you walk around the hall (this fork, issue #44): play,
pause, fade out, volume, tempo, pitch, and the next or previous song, with the title, the
time left and the patter timer on screen. Turn it on in *Preferences > Advanced*, then choose
*Music > Pair Remote Control...* and scan the QR code with the phone. The phone and the Mac
have to be on the same network; on a club night, put the Mac on the iPhone's Personal
Hotspot. In Safari, *Share > Add to Home Screen* keeps the remote one tap away.

# Cuesheet editor tab
A built-in cuesheet editor provides a super-simple way to edit lyrics.
Singing calls are automatically matched with cuesheets by name, so no more
"marrying" step required.  And, the cuesheets you make are self-contained, so
you can send them to your fellow callers and they'll look the same on all computers.
Cuesheets can also be automatically scrolled during singing call playback, 
to make it easy to learn or perform a song.

DARK MODE:

![Lyrics Editor](https://mpogue2.github.io/images/lyricseditor_DARK.png)

LIGHT MODE:

![Lyrics Editor](https://mpogue2.github.io/images/lyricseditor.png)

# SD Sequence Designer tab
You can quickly design new sequences with a built-in copy of SD, with a clean
graphical front-end, supporting automatic group/station annotation (aka "relationship
calling").

DARK MODE:

![SD](https://mpogue2.github.io/images/sd_DARK.png)
