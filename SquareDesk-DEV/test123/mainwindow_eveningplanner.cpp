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

// The evening planner's view of the music folder (issue #47): for one club, what each song is
//   (patter, singing call, ...), its length, BPM, when it was last played at this club, and
//   whether it has the planner tag.  The checks themselves are in eveningplanner.cpp.

#include "mainwindow.h"

#include "eveningplanner.h"
#include "eveningplannerdialog.h"
#include "playlist_constants.h"

#include <QMessageBox>

// Clubs > Plan Evening...
void MainWindow::on_actionPlan_Evening_triggered()
{
    const QList<ClubInfo> clubs = songSettings.getClubInfo();
    bool anyClub = false;
    for (const ClubInfo &club : clubs) {
        anyClub = anyClub || club.id > 0;
    }
    if (!anyClub) {
        QMessageBox::information(this, "Plan Evening",
                                 "An evening is planned for a club.  Set up your clubs first, in Preferences > Clubs"
                                 " (or with Clubs > Suggest Clubs from Play History...).");
        return;
    }

    EveningPlannerDialog::Hooks hooks;
    hooks.songsFor = [this](int clubID) { return collectPlannerSongs(clubID); };
    hooks.paramsFor = [this](int clubID) { return plannerParams(clubID); };
    hooks.saveTimes = [this](int tipMinutes, int patterMinutes) {
        prefsManager.SetplannerTipMinutes(tipMinutes);
        prefsManager.SetplannerPatterMinutes(patterMinutes);
    };
    hooks.playlistSaved = [this](const QString &) {
        updateTreeWidget(); // the new playlist shows up under Playlists > Plans
    };
    hooks.playsBetween = [this](const QDateTime &from, const QDateTime &to) {
        // A song's key is its path relative to the music folder, as playlists write it (an Apple
        //   Music track's key is its persistentID, which no plan names, so it shows as unplanned).
        QList<PlayedSong> plays;
        const QList<QPair<QString, QDateTime>> rows = songSettings.playsBetween(from, to);
        for (const auto &row : rows) {
            plays.append({row.first, row.second});
        }
        return plays;
    };

    EveningPlannerDialog dialog(clubs, clubForAges.effective(), musicRootPath + "/playlists",
                                prefsManager.GetplannerTag(), hooks, this);
    dialog.exec();
}

PlannerSongIndex MainWindow::collectPlannerSongs(int clubID)
{
    PlannerSongIndex index;
    if (pathStack == nullptr) {
        return index;
    }

    const QString plannerTag = prefsManager.GetplannerTag();

    // two queries for all songs, as loadMusicList() does
    QHash<QString, SongSetting> settingsByKey;
    songSettings.loadSettingsForAllSongs(settingsByKey);
    const QHash<QString, QDateTime> lastPlayed = songSettings.lastPlayedAtClub(clubID);

    QList<PlannedSong> songs;
    QStringList absolutePaths;      // parallel to songs
    QStringList poolSingingCalls;   // the ones whose lengths the planner needs

    for (const QString &entry : std::as_const(*pathStack)) {
        const QStringList parts = entry.split(PATH_SEPARATOR); // "type#!#<absolute path>"
        if (parts.size() < 2) {
            continue;
        }
        const QString &type = parts[0];
        const QString &absolutePath = parts[1];
        const QString key = songSettings.songKeyFor(absolutePath);
        const SongSetting settings = settingsByKey.value(key);

        PlannedSong song;
        QString relativePath = absolutePath;
        relativePath.replace(musicRootPath, ""); // as playlists_save.cpp writes it

        const int pitch = settings.isSetPitch() ? settings.getPitch() : 0;
        const int tempo = settings.isSetTempo() ? settings.getTempo() : 0;
        const bool tempoIsPercent = settings.isSetTempoIsPercent() && settings.getTempoIsPercent();
        song.row = {relativePath, QString::number(pitch), QString::number(tempo) + (tempoIsPercent ? "%" : "")};

        song.kind = plannedKindForType(type, songTypeNamesForPatter, songTypeNamesForSinging);
        song.bpm = plannedBpm(tempo, tempoIsPercent);
        song.lastPlayedHere = lastPlayed.value(key);
        song.hasPlannerTag = settings.isSetTags() && tagsContain(settings.getTags(), plannerTag);

        if (song.kind == PlannedSong::Singing && song.hasPlannerTag) {
            poolSingingCalls.append(absolutePath);
        }
        songs.append(song);
        absolutePaths.append(absolutePath);
    }

    // Lengths: everything measured before comes from the DB; the pool's singing calls that were
    //   never measured are measured now, once ever (patter length doesn't matter: it is looped).
    warmDurationCache(poolSingingCalls);
    for (int i = 0; i < songs.size(); i++) {
        if (songs[i].kind == PlannedSong::Singing) {
            songs[i].durationMS = cachedSongDurationMS(absolutePaths[i]);
        }
        index.add(songs[i]);
    }
    index.sortPool();
    return index;
}

// The planner's settings, with the evening's club
PlannerParams MainWindow::plannerParams(int clubID)
{
    PlannerParams params;
    params.tipMinutes = qMax(1, prefsManager.GetplannerTipMinutes());
    params.patterMinutes = qMax(0, prefsManager.GetplannerPatterMinutes());
    const QList<ClubInfo> clubs = songSettings.getClubInfo();
    for (const ClubInfo &club : clubs) {
        if (club.id == clubID) {
            params.recentDays = club.recent_days;
            break;
        }
    }
    return params;
}
