/****************************************************************************
**
** Copyright (C) 2016-2026 Mike Pogue, Dan Lyke
** Contact: mpogue @ zenstarstudio.com
**
** This file is part of the SquareDesk application.
**
** $SQUAREDESK_BEGIN_LICENSE$
**
** Commercial License Usage
** For commercial licensing terms and conditions, contact the authors via the
** email address above.
**
** GNU General Public License Usage
** This file may be used under the terms of the GNU
** General Public License version 2.0 or (at your option) the GNU General
** Public license version 3 or any later version approved by the KDE Free
** Qt Foundation. The licenses are as published by the Free Software
** Foundation and appear in the file LICENSE.GPL2 and LICENSE.GPL3
** included in the packaging of this file.
**
** $SQUAREDESK_END_LICENSE$
**
****************************************************************************/

// The evening planner (issue #47), without the dialog that shows it, so that it can be unit tested.
//
// A plan is a playlist with a marker row (see isPlaylistMarkerPath()) at the start of each tip:
//
//   "/xtras/--- Tip 1 ---.mp3",0,0
//   "/patter/RIV 307 - Going to Ceili.mp3",0,125
//   "/singing/ESP 1041 - All Of Me.mp3",-1,100%
//   "/xtras/--- Tip 2 ---.mp3",0,0
//   ...
//
// checkEveningPlan() looks at a plan for one evening at one club and says what to look at:
//   songs that are not in the planner pool (they lack the planner tag), singing calls played at
//   this club too recently, the same song twice, tips without patter or singing call, several
//   tips in a row at the same patter tempo, and whether the tips fit the evening.
//
// Time model: a tip is a slot of tipMinutes (15).  The patter takes patterMinutes (7, or the
//   tip's own value), not the length of the patter file, because patter is looped and stopped
//   when the caller wants.  Then the singing call, at its real length (or an assumed one, if it
//   isn't known), and the break fills the rest of the slot.
//
// Everything about a song that comes from the database or the music folder (its kind, length,
//   BPM, when it was last played at this club, whether it has the planner tag) is put into
//   PlannedSong by the caller; nothing here reads files or the database.

#ifndef EVENINGPLANNER_H
#define EVENINGPLANNER_H

#include <QDateTime>
#include <QHash>
#include <QList>
#include <QString>
#include <QStringList>

#include <functional>

#include "playlistcsv.h"

struct PlannedSong {
    enum Kind { Patter, Singing, Other };

    PlaylistCsvRow row;       // path relative to the music folder, pitch, tempo
    Kind kind = Other;
    qint64 durationMS = 0;    // 0 = unknown
    double bpm = 0.0;         // 0 = unknown
    QDateTime lastPlayedHere; // last play at this club; invalid = never
    bool hasPlannerTag = false;
};

struct PlannedTip {
    PlaylistCsvRow marker;    // the marker row that starts the tip; an empty path = none (songs
                              //   before the first marker of a playlist)
    int patterMinutes = 0;    // this tip's patter; 0 = PlannerParams::patterMinutes
    QList<PlannedSong> songs;
};

struct PlannerParams {
    int recentDays = 28;            // a singing call played at this club fewer days ago is "recent"
    int tipMinutes = 15;            // one tip slot: patter + singing call + break
    int patterMinutes = 7;          // planned patter length
    int assumedSingingMinutes = 4;  // for a singing call whose length is unknown
    int minBreakMinutes = 2;        // a shorter break gets a note
    double minBpmChange = 2.0;      // neighbouring tips closer than this are "the same tempo"
    int sameTempoTips = 3;          // this many tips in a row at the same tempo get a note
};

struct PlanFinding {
    enum Severity { Info, Warning };

    Severity severity = Info;
    int tip = -1;   // index into the plan's tips; -1 = the whole evening
    int song = -1;  // index into that tip's songs; -1 = the whole tip
    QString text;

    bool operator==(const PlanFinding &other) const
    {
        return severity == other.severity && tip == other.tip && song == other.song && text == other.text;
    }
};

struct PlanSummary {
    qint64 plannedMS = 0;      // the tips' slots, each one longer if what is in it doesn't fit
    qint64 budgetMS = 0;       // the evening's length; 0 = unknown
    int tipsThatFit = -1;      // tips of tipMinutes in the budget; -1 = unknown
    int assumedDurations = 0;  // singing calls counted at assumedSingingMinutes
    int unknownBpm = 0;        // patter songs without a BPM (left out of the tempo check)
    QList<PlanFinding> findings;
};

// evening: when the evening starts.  Plays before it count for "recently played"; plays at or
//   after it (looking back at an evening that is over) do not.
PlanSummary checkEveningPlan(const QList<PlannedTip> &tips, qint64 budgetMS, const QDateTime &evening,
                             const PlannerParams &params = PlannerParams());

// The time a tip takes: its patter, if it has one, plus its singing calls (assumed length when
//   unknown); *assumed counts the assumed ones.  Not including the break.
qint64 tipContentMS(const PlannedTip &tip, const PlannerParams &params = PlannerParams(), int *assumed = nullptr);

// Playlist rows <-> plan.  Marker rows start a new tip; rows before the first marker make a tip
//   without a marker.  songFor fills in what the playlist doesn't know about a song.  Only the
//   first tip may lack a marker: one further on would join the tip before it on the way back.
QList<PlannedTip> tipsFromPlaylistRows(const QList<PlaylistCsvRow> &rows,
                                       const std::function<PlannedSong(const PlaylistCsvRow &)> &songFor);
QList<PlaylistCsvRow> playlistRowsFromTips(const QList<PlannedTip> &tips);

// --- What the planner knows about songs -----------------------------------------------------

// Whether a song's tags, as SongSetting keeps them (separated by spaces), hold this tag.
//   Case is ignored; an empty tag is in no song.
bool tagsContain(const QString &tags, const QString &tag);

// A song's kind from its type (the music folder it is in), with the type names from
//   Preferences > Music.  Case is ignored.  Vocals ("called") and extras are Other.
PlannedSong::Kind plannedKindForType(const QString &type, const QStringList &patterTypes,
                                     const QStringList &singingTypes);

// The BPM a song's saved tempo gives: the tempo itself, if it is in BPM; 0 (unknown) if it is in
//   percent or not set (tempo <= 0).
double plannedBpm(int tempo, bool tempoIsPercent);

// Every song the planner can know about, for one club, by its path relative to the music
//   folder (as playlists write it), and the pool: the songs with the planner tag.
struct PlannerSongIndex {
    QHash<QString, PlannedSong> byPath;
    QStringList pool; // patter first, then singing calls, then the rest; each by path

    // The song a playlist row names, with the row's pitch and tempo; a song that is not in the
    //   music folder (any more) comes back as Other, without the planner tag.
    PlannedSong songFor(const PlaylistCsvRow &row) const;

    // Adds a song; it goes into the pool if it has the planner tag.  Call sortPool() when done.
    void add(const PlannedSong &song);
    void sortPool();
};

// --- Looking back: the plan against what was played --------------------------------------------

struct PlayedSong {
    QString path;   // relative to the music folder, as playlists write it
    QDateTime when;
};

struct PlanComparison {
    QList<QList<bool>> played;       // per tip, per song: was it played that evening
    QList<PlayedSong> unplanned;     // played, but not in the plan; in the order they were played
    int plannedSongs = 0;            // songs in the plan (markers not counted)
    int playedPlanned = 0;           // ...of which were played
};

// plays: the evening's plays, in the order they were played.  A song in the plan more than once
//   counts as played as often as it was played (the first ones in the plan first).  The same song
//   played again right after itself (loaded twice) counts once, as in tipsFromPlays().
PlanComparison comparePlanWithPlays(const QList<PlannedTip> &tips, const QList<PlayedSong> &plays);

// The evening as it was played, as a plan: a new tip starts with a patter that comes after a
//   singing call (or with the first song).  The same song played again right after itself (loaded
//   twice) counts once.  New tips get markers made by markerFor(tip number, from 1).
QList<PlannedTip> tipsFromPlays(const QList<PlayedSong> &plays,
                                const std::function<PlannedSong(const PlaylistCsvRow &)> &songFor,
                                const std::function<QString(int)> &markerFor);

// The plays without a song's repeats right after itself
QList<PlayedSong> withoutRepeats(const QList<PlayedSong> &plays);

// The time to look for an evening's plays in: from an hour before the event to two hours after it
//   (dances start early and run late; plays outside the club's times are kept as Other, so the
//   club's own count would miss them).  Without an event, the whole day.
void playWindow(const QDateTime &evening, qint64 budgetMS, QDateTime &from, QDateTime &to);

#endif // EVENINGPLANNER_H
