# Evening planner per club (#47) — plan

Status: all six steps done on `feature/evening-planner`; the user docs are the *Evening planner*
section in README.md.

Still open, not done in this branch:
- Checked only with unit tests and a probe (made-up clubs, songs and plays); not yet in the
  running app with real music, clubs and play history.
- Per-tip patter minutes: the logic has them (`PlannedTip::patterMinutes`), the dialog and the
  playlist file do not.
- Songs cannot be dragged in from the main song table; they come from the pool only.
- The planner tag has no field in Preferences (hidden preference `plannerTag`).
- BPM only from a song's saved tempo in BPM; no ID3 TBPM or beat detection.
- Apple Music tracks are keyed by persistentID, so their plays always show as unplanned.

Step 2 as built: `ClubInfo::recent_days` (default `kDefaultClubRecentDays` = 28), column
`clubs.recent_days INTEGER DEFAULT 28` (added to existing databases on open), read and written
by `getClubInfo()`/`setClubInfo()`, and a spin box in weeks in Preferences > Clubs below the
name. A value that is not whole weeks is shown rounded and only changed when edited. Not
checked in the running app yet.

Step 3 as built: `MainWindow::collectPlannerSongs(clubID)` (`mainwindow_eveningplanner.cpp`)
returns a `PlannerSongIndex`: every song of `pathStack` by its playlist path, and the pool
(songs with the planner tag, patter first). Kind from the folder type, BPM from the song's
saved tempo when it is in BPM (not percent; no ID3/beat detection), length of singing calls
from the duration cache (the pool's unmeasured ones are measured, once ever), last play at the
club from the new `SongSettings::lastPlayedAtClub()`. `plannerParams(clubID)` gives the
settings with the club's `recent_days`. The planner tag and the tip and patter minutes are
hidden preferences for now (`plannerTag` = "planner", `plannerTipMinutes` = 15,
`plannerPatterMinutes` = 7).

Step 4 as built: *Clubs > Plan Evening...* opens `EveningPlannerDialog` (built in code; data
only through `Hooks`). Club and date at the top (the club Age is shown for, else the club that
dances next; its next event's date; the event's times give the budget), Tip and Patter minutes
there too (saved to the hidden preferences, so these are where they are shown). Left the pool
(patter / singing calls, BPM or length, last played here; too recent ones in gray, filter box),
songs added with double-click or *Add to Tip* into the selected tip. Middle the plan as a tree
(New Tip, Remove, Up/Down; a song moves on into the next tip at the end), each tip with its
time, warnings red with ⚠, hints with ⓘ, the texts as tooltips; a time bar with its text in a
label (macOS draws no text on a progress bar). Right the findings; clicking one selects its row.
*Save as Playlist* writes `playlists/Plans/<Club> <yyyy-MM-dd>.csv` and refreshes the tree;
*Open Playlist...* reads any playlist as a plan and takes club and date from such a name.
Closing with an unsaved plan asks to save. New tips get markers `/xtras/--- Tip N ---.mp3`,
renumbered when tips move; markers from an opened playlist keep their names.
Differences from the plan above: no dragging from the main song table (songs come only from the
pool, which is the planner-tag rule anyway); per-tip patter minutes are not in the UI.
Checked with a probe (made-up clubs and songs, screenshots), not in the running app with real
music.

Step 5 as built: once the evening has begun, the dialog loads its plays
(`SongSettings::playsBetween()`, SquareDesk's own plays only) from an hour before the event to two
hours after it, or the whole day without an event (`playWindow()`), whatever club the plays
were counted for. `comparePlanWithPlays()` marks each planned song ✓/– in a *Played* column and
lists the songs played but not planned on the right, with the time; the same song loaded twice
in a row counts once. *Take What Was Played* (`tipsFromPlays()`) replaces the plan with the
evening as played, a new tip at each patter after a singing call; saving it keeps it. Nothing
is written to the history: the plays are recorded already when songs are played. Checked with
the probe and unit tests, not with real plays.

Step 1 as built: `eveningplanner.{h,cpp}` with `checkEveningPlan()`, `tipContentMS()`,
`tipsFromPlaylistRows()`/`playlistRowsFromTips()`; `isPlaylistMarkerPath()` in
`playlistcsv.{h,cpp}` (MainWindow::isPlaylistMarker() calls it); `tests/tst_eveningplanner`.
A tip's own patter length (`PlannedTip::patterMinutes`) is not stored in the playlist CSV yet;
the dialog (step 4) has to decide where it goes (e.g. in the marker's name).

## Goal

Plan an evening for a club as a sequence of tips (patter + singing call), see right away
which singing calls are too recent at this club, whether the tempo alternates, and
whether the evening fits its time; one click turns the plan into a playlist, and after the
dance, plan and reality can be compared.

## What already exists (and is reused)

| Need | Already there |
|---|---|
| Clubs with dates and times | `ClubInfo`/`ClubRule` (`clubinfo.h`), rules with `start_minutes`/`end_minutes` → **time budget of an evening** |
| Which club is tonight | `currentClubIndex()`, `clubOccurrencesBetween()` |
| Last played per club | `SongSettings::getSongAgesForClub()` / `getSongAges(ages, &lastPlayed)` with `setClubForAges(clubID)` |
| Recording what was played | `SongSettings::markSongPlayed()` already writes every play into `play_history` → **"what was actually played goes into the history" happens on its own** |
| Play history per club and period | `getSongPlayHistory(event, clubID, …)` |
| Song duration | `loadSongDurations()` (#1753), table `song_durations` |
| BPM | ID3/analysis (`mainwindow_metadata.cpp`), tempo column in the song table |
| Patter vs. singing | `songTypeNamesForPatter` / `songTypeNamesForSinging` (folder types from Preferences) |
| Tips in a playlist | marker rows (`isPlaylistMarker()`, `===`/`---` in the name) and tip numbers (#1714) |
| Song tags | column `songs.tags` (text, tags separated by spaces), set with *Edit Tags* / the tag menu (`mainwindow_tags.cpp`), search in the song table with `#tag` |
| Playlist format | `PlaylistCsv` (relpath, pitch, tempo), unit tested |

So the planner needs **no new database table**: a plan *is* a playlist with one marker
row per tip. That makes "one click to a playlist" trivial and lets you edit plans with the
palette tools you already know.

## Design

### 1. `EveningPlanner` — logic without a window (new, unit tested)

`test123/eveningplanner.{h,cpp}`, like `PlaylistCsv`/`ClubSuggester`: no MainWindow, no
widgets.

```cpp
struct PlannedSong {
    QString relPath;
    enum Kind { Patter, Singing, Other } kind;
    qint64 durationMS;        // 0 = unknown
    double bpm;               // 0 = unknown
    QDateTime lastPlayedHere; // at this club; invalid = never
    bool hasPlannerTag;       // the song has the planner tag (setting PlannerTag)
};
struct PlannedTip { QString label; QList<PlannedSong> songs; };

struct PlannerParams {
    int recentDays = 28;            // from the club (ClubInfo::recent_days); a singing call played
                                    //   here within this time counts as "recent"
    int tipMinutes = 15;            // one tip slot: patter + singing call + break
    int patterMinutes = 7;          // planned patter length (7-8 min is usual); can be set per tip
    double minBpmChange = 2.0;      // two tips in a row with less difference count as "same tempo"
};

struct PlanFinding {               // one note on the plan
    enum Severity { Info, Warning } severity;
    int tip;                        // -1 = the whole evening
    int song;                       // -1 = the whole tip
    QString text;
};

struct PlanSummary {
    qint64 plannedMS, budgetMS;     // budget 0 = unknown
    QList<PlanFinding> findings;
};

PlanSummary checkEveningPlan(const QList<PlannedTip> &tips, qint64 budgetMS,
                             const QDateTime &evening, const PlannerParams &p = {});

// Playlist <-> plan: markers split the rows into tips
QList<PlannedTip> tipsFromPlaylistRows(const QList<PlaylistCsvRow> &rows, ...);
QList<PlaylistCsvRow> playlistRowsFromTips(const QList<PlannedTip> &tips);
```

Checks (first version):
- **Pool:** song without the planner tag → warning.
- **Recency:** singing call played at this club within `recentDays` → warning with date
  ("played here 2 weeks ago"). Same for the same song twice in one plan.
- **Tip structure:** tip without patter or without singing call, two singing calls in a
  row → info.
- **Tempo:** patter BPM of neighbouring tips nearly equal across several tips in a row →
  info ("three tips in a row at about 126 BPM"). Songs without BPM are skipped and counted
  ("BPM unknown for 3 songs").
- **Time:** see the time model below.

### Time model

That's how callers plan: **one tip is a fixed 15-minute slot.** In it come about 7–8
minutes of patter, then the singing call, and the break fills the rest up to 15 minutes.

- **Patter:** the patter file's length does **not** count, because patter is looped and
  stopped when the caller wants. What counts is the planned patter length: default
  `patterMinutes` (7), editable per tip (e.g. 8).
- **Singing call:** its real length from `song_durations`. If it is unknown, assume about
  4 minutes and mark it as an assumption.
- **Break:** `tipMinutes − patter − singing call`. If that comes out under about 2 minutes,
  show an info ("tip 4: only 1 minute of break"). If it is negative, show a warning (the tip
  is longer than its slot).
- **Evening:** number of tips × `tipMinutes` against the budget (club rule end − start).
  The window shows how many tips fit ("2.5 h = 10 tips, 9 planned"). If the plan is over
  budget, that is a warning.
- `tipMinutes` and `patterMinutes` are settings, default 15 and 7. Maybe later per club,
  but not in the first version.

`isPlaylistMarker()` moves from `MainWindow` into a free function (e.g. in
`playlistcsv.h`) so that the planner and the tests can use it.

### 2. Planner window (UI)

An own dialog (decided), *Clubs > Plan Evening...*:
- At the top: pick the club and date; preset is the next date from `clubOccurrencesBetween()`;
  the budget comes from its rule.
- On the left, the tips (list of marker + songs); songs are added by drag and drop from the
  song table, as in the palette (`SongDragInfo`), "New tip" adds a marker.
- On the right / below: the findings from `checkEveningPlan()`, live after every change;
  clicking one selects the song. Per song: last played here, BPM, duration.
- A bar: planned vs. available time.
- **"Save as playlist"** → `playlistRowsFromTips()` → CSV in the subfolder `playlists/Plans/`
  (decided), name `<Club> <yyyy-MM-dd>.csv`; the folder is created when needed. Optionally
  load it straight into a palette slot. Because it is an ordinary subfolder, the plans show
  up in the playlist tree on the left as well.
- **"Open playlist as plan"**: an existing playlist with markers can be loaded and checked
  as well.

Built in code (like `ClubsTab`), its own class `EveningPlannerDialog`, so that
`mainwindow*.cpp` only gets the menu entry and data gathering
(`mainwindow_eveningplanner.cpp`, enter it in the list in `mainwindow.h`).

### Only songs with the planner tag

Decided: the planner uses **only songs that have a certain tag**, so that the caller
decides which songs are in the pool for an evening.

- Giving the tag needs nothing new: *Edit Tags* and the tag menu already exist; the song
  table search `#planner` shows which songs are in the pool.
- The tag name is a setting (`PlannerTag`, default `planner`), in Preferences next to
  `tipMinutes`/`patterMinutes`.
- `PlannedSong` gets `bool hasPlannerTag`; the logic gets the tag result, not the tag
  string, so it stays testable without the database.
- **Dialog:** next to the tips, its own song list with only the tagged songs (patter and
  singing calls separate, with "last played here" and BPM). Songs come into the plan from
  there. A song without the tag that is dropped in from the main song table is refused,
  with a note on how to tag it ("add the tag `planner` to use it").
- **Opening an existing playlist as plan:** songs without the tag stay in the plan, but
  each gets a warning ("not in the planner pool"), so that nothing disappears silently.
- An empty pool (nobody has tagged anything yet) shows a hint in the dialog instead of an
  empty list.

### "Recently played" per club

Decided: the time after which a singing call is no longer "recent" is set **per club**
(a club that dances once a month needs a longer window than a weekly one).

- `ClubInfo` gets `int recent_days = 28`.
- The `clubs` table gets a column `recent_days INTEGER DEFAULT 28`; `songsettings.cpp`
  adds missing columns with `ALTER TABLE ... ADD COLUMN` itself, so existing databases
  just get it. `getClubInfo()`/`setClubInfo()` read and write it.
- Preferences > Clubs (`ClubsTab`): a field "Singing calls count as recent for [4] weeks"
  in the club's details. The UI shows weeks, stored are days.
- The clubs AI export/import (`clubsai`) does not need it in the first version; an unknown
  field is simply missing there, and the default applies.

### 3. After the dance: plan vs. reality

The plays are recorded already (`markSongPlayed`). New: when a plan is opened whose date is
in the past, the window shows next to each song whether it was played that evening (from
`getSongPlayHistory(clubID, date, date)`) and lists songs that were played but not planned.
A button "Update plan to what was played" writes the playlist as it really was. No second
recording of history, so no duplicates.

## Order of the work (one PR each)

1. **Logic + tests:** `eveningplanner.{h,cpp}`, move `isPlaylistMarker()` out,
   `tests/tst_eveningplanner` (recency boundary, tips without singing call, BPM gaps,
   unknown durations, round trip playlist ↔ tips). Enter it in `tests.pro`, `sources.pri`,
   CMake.
2. **Per-club "recent" setting:** `ClubInfo::recent_days`, DB column, field in
   `ClubsTab`.
3. **Gather data in MainWindow:** a function that builds `PlannedSong` for a club from
   paths (type from the folder, duration from `song_durations`, BPM, `lastPlayedHere`
   via `getSongAgesForClub`, `hasPlannerTag` from `songs.tags`) and the pool (all songs
   with the tag) — without UI, callable from the dialog.
4. **Dialog** with club/date, tips, findings, time bar, save to `playlists/Plans/`.
5. **Plan vs. reality** (section 3).
6. Docs: README/user section, this note updated with what was decided.

## Decisions (2026-12-17)

1. **Own dialog**, *Clubs > Plan Evening...*, not inside the palette slot.
2. **No style check** for now; only tempo. It can come later (e.g. from SquareDesk tags).
3. **Time model:** 15-minute tip slot, 7–8 min patter, the singing call, the break fills
   the rest (see above).
4. **"Recently played" per club**, set in Preferences > Clubs, default 4 weeks.
5. **Plans are saved to `playlists/Plans/`.**
6. **Only songs with the planner tag** (setting, default `planner`) are used.

## Risks

- The duration exists only for singing calls that were measured once (#1753); for the rest,
  the assumed 4 minutes is marked as an assumption. Patter does not need its duration.
- BPM is often missing or wrong for singing calls; that is why the tempo check uses only patter.
- `play_history` is assigned to a club by time windows (`ClubPlayMatcher`); plays outside the
  rule (dance started late) then end up in "Other" — section 3 should therefore look at the
  whole day as well.
