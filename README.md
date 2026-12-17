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

## Evening planner
*Clubs > Plan Evening...* plans a dance at one of your clubs as a list of tips (this fork,
issue #47). It needs clubs with a schedule (*Preferences > Clubs*): the club's event on the
chosen day gives the time the evening has.

- **The pool.** Only songs with the tag `planner` can be planned; give it to them with *Edit
  Tags...* (right-click a song in the song table), and search for `#planner` to see the pool. The planner lists them
  as patter (with BPM, from the tempo you saved for the song) and singing calls (with their
  length), each with when it was last played at this club.
- **The plan.** Double-click a song, or choose *Add to Tip*, to put it into the selected tip;
  *New Tip*, *Remove*, *Up* and *Down* arrange the evening.
- **The checks.** As you plan, the list on the right shows what to look at: singing calls
  played at this club too recently (*Preferences > Clubs* sets how long that is for each club,
  4 weeks by default), a song twice, a tip without patter or singing call, three or more tips
  in a row at about the same patter tempo, songs without the tag, and the time.
- **The time.** A tip is a slot of 15 minutes: 7 minutes of patter (the patter file's length
  doesn't count, since patter is looped), then the singing call, and the break fills the rest.
  Both numbers can be changed at the top. The bar shows the planned time against the evening.
- **As a playlist.** *Save as Playlist* saves the plan as `playlists/Plans/<Club> <date>.csv`,
  one marker row per tip, so it loads into a palette slot like any other playlist. *Open
  Playlist...* opens one as a plan again.
- **Afterwards.** Open the plan of an evening that is over, and the planner marks each song as
  played or not, and lists what was played but not planned. *Take What Was Played* turns the
  plan into the evening as it was played, a new tip at each patter after a singing call.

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
