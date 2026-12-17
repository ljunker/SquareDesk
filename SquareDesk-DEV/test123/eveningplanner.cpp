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

#include "eveningplanner.h"

#include <QHash>
#include <QtGlobal>

#include <algorithm>

namespace {

const qint64 kMinuteMS = 60 * 1000;

// "1:05" for 65 seconds, "-0:30" for -30 seconds
QString minutesAndSeconds(qint64 ms)
{
    const QString sign = ms < 0 ? QStringLiteral("-") : QString();
    const qint64 seconds = (qAbs(ms) + 500) / 1000;
    return sign + QStringLiteral("%1:%2").arg(seconds / 60).arg(seconds % 60, 2, 10, QLatin1Char('0'));
}

// "2:30 h" for two and a half hours
QString hoursAndMinutes(qint64 ms)
{
    const qint64 minutes = (ms + kMinuteMS / 2) / kMinuteMS;
    return QStringLiteral("%1:%2 h").arg(minutes / 60).arg(minutes % 60, 2, 10, QLatin1Char('0'));
}

// "1 tip", "3 tips"
QString counted(qint64 n, const QString &one, const QString &many)
{
    return QString::number(n) + QLatin1Char(' ') + (n == 1 ? one : many);
}

PlanFinding finding(PlanFinding::Severity severity, int tip, int song, const QString &text)
{
    PlanFinding f;
    f.severity = severity;
    f.tip = tip;
    f.song = song;
    f.text = text;
    return f;
}

// The BPM of a tip's first patter that has one; 0 if none does
double patterBpm(const PlannedTip &tip)
{
    for (const PlannedSong &song : tip.songs) {
        if (song.kind == PlannedSong::Patter && song.bpm > 0.0) {
            return song.bpm;
        }
    }
    return 0.0;
}

QString recentText(const QDateTime &lastPlayed, qint64 days)
{
    if (days == 0) {
        return QStringLiteral("Played here earlier today.");
    }
    if (days == 1) {
        return QStringLiteral("Played here yesterday.");
    }
    return QStringLiteral("Played here %1 days ago (%2).")
        .arg(days)
        .arg(lastPlayed.toLocalTime().date().toString(Qt::ISODate));
}

} // namespace

qint64 tipContentMS(const PlannedTip &tip, const PlannerParams &params, int *assumed)
{
    qint64 ms = 0;
    bool hasPatter = false;
    int assumedHere = 0;
    for (const PlannedSong &song : tip.songs) {
        if (song.kind == PlannedSong::Patter) {
            hasPatter = true;
        } else if (song.kind == PlannedSong::Singing) {
            if (song.durationMS > 0) {
                ms += song.durationMS;
            } else {
                ms += params.assumedSingingMinutes * kMinuteMS;
                assumedHere++;
            }
        }
    }
    if (hasPatter) {
        const int patterMinutes = tip.patterMinutes > 0 ? tip.patterMinutes : params.patterMinutes;
        ms += patterMinutes * kMinuteMS; // the patter file's length does not matter: patter is looped
    }
    if (assumed != nullptr) {
        *assumed = assumedHere;
    }
    return ms;
}

PlanSummary checkEveningPlan(const QList<PlannedTip> &tips, qint64 budgetMS, const QDateTime &evening,
                             const PlannerParams &params)
{
    PlanSummary summary;
    summary.budgetMS = budgetMS;
    const qint64 tipMS = params.tipMinutes * kMinuteMS;

    QList<PlanFinding> tipFindings;
    QHash<QString, int> firstTipOfSong; // path -> the tip it is in first

    for (int t = 0; t < tips.size(); t++) {
        const PlannedTip &tip = tips.at(t);
        int patters = 0;
        int singingCalls = 0;

        for (int s = 0; s < tip.songs.size(); s++) {
            const PlannedSong &song = tip.songs.at(s);

            if (!song.hasPlannerTag) {
                tipFindings.append(finding(PlanFinding::Warning, t, s,
                                           QStringLiteral("Not in the planner pool: the song lacks the planner tag.")));
            }

            const auto seen = firstTipOfSong.constFind(song.row.path);
            if (seen != firstTipOfSong.constEnd()) {
                tipFindings.append(finding(PlanFinding::Warning, t, s,
                                           seen.value() == t
                                               ? QStringLiteral("Twice in this tip.")
                                               : QStringLiteral("Already in tip %1.").arg(seen.value() + 1)));
            } else {
                firstTipOfSong.insert(song.row.path, t);
            }

            if (song.kind == PlannedSong::Patter) {
                patters++;
                if (song.bpm <= 0.0) {
                    summary.unknownBpm++;
                }
            } else if (song.kind == PlannedSong::Singing) {
                singingCalls++;
                if (song.lastPlayedHere.isValid() && evening.isValid() && song.lastPlayedHere < evening) {
                    const qint64 days = song.lastPlayedHere.toLocalTime().date().daysTo(evening.toLocalTime().date());
                    if (days < params.recentDays) {
                        tipFindings.append(finding(PlanFinding::Warning, t, s, recentText(song.lastPlayedHere, days)));
                    }
                }
            }
        }

        int assumed = 0;
        const qint64 contentMS = tipContentMS(tip, params, &assumed);
        summary.assumedDurations += assumed;
        summary.plannedMS += qMax(tipMS, contentMS);

        if (tip.songs.isEmpty()) {
            tipFindings.append(finding(PlanFinding::Info, t, -1, QStringLiteral("Empty tip.")));
            continue;
        }
        if (patters == 0) {
            tipFindings.append(finding(PlanFinding::Info, t, -1, QStringLiteral("No patter.")));
        }
        if (singingCalls == 0) {
            tipFindings.append(finding(PlanFinding::Info, t, -1, QStringLiteral("No singing call.")));
        } else if (singingCalls > 1) {
            tipFindings.append(finding(PlanFinding::Info, t, -1, QStringLiteral("%1 singing calls.").arg(singingCalls)));
        }

        const qint64 breakMS = tipMS - contentMS;
        if (breakMS < 0) {
            tipFindings.append(finding(PlanFinding::Warning, t, -1,
                                       QStringLiteral("Runs %1 over its %2 minutes.")
                                           .arg(minutesAndSeconds(-breakMS))
                                           .arg(params.tipMinutes)));
        } else if (breakMS < params.minBreakMinutes * kMinuteMS) {
            tipFindings.append(finding(PlanFinding::Info, t, -1,
                                       QStringLiteral("Only %1 of break.").arg(minutesAndSeconds(breakMS))));
        }
    }

    // Several tips in a row at about the same patter tempo.  A tip whose patter has no BPM ends
    //   a run, since nothing can be said about it.
    auto closeRun = [&](int first, int last) {
        if (first < 0 || last - first + 1 < params.sameTempoTips) {
            return;
        }
        double sum = 0.0;
        for (int t = first; t <= last; t++) {
            sum += patterBpm(tips.at(t));
        }
        tipFindings.append(finding(PlanFinding::Info, first, -1,
                                   QStringLiteral("Tips %1-%2 all have patter at about %3 BPM.")
                                       .arg(first + 1)
                                       .arg(last + 1)
                                       .arg(qRound(sum / (last - first + 1)))));
    };
    int runStart = -1;
    for (int t = 0; t < tips.size(); t++) {
        const double bpm = patterBpm(tips.at(t));
        if (bpm > 0.0 && runStart >= 0 && qAbs(bpm - patterBpm(tips.at(t - 1))) < params.minBpmChange) {
            continue; // the run goes on
        }
        closeRun(runStart, t - 1);
        runStart = bpm > 0.0 ? t : -1;
    }
    closeRun(runStart, int(tips.size()) - 1);

    // The whole evening
    QList<PlanFinding> eveningFindings;
    if (budgetMS > 0) {
        summary.tipsThatFit = int(budgetMS / tipMS);
        if (summary.plannedMS > budgetMS) {
            eveningFindings.append(finding(PlanFinding::Warning, -1, -1,
                                           QStringLiteral("The plan takes %1, the evening has %2.")
                                               .arg(hoursAndMinutes(summary.plannedMS))
                                               .arg(hoursAndMinutes(budgetMS))));
        } else if (budgetMS - summary.plannedMS >= tipMS) {
            const qint64 more = (budgetMS - summary.plannedMS) / tipMS;
            eveningFindings.append(finding(PlanFinding::Info, -1, -1,
                                           QStringLiteral("Room for %1 more %2.")
                                               .arg(more)
                                               .arg(more == 1 ? QStringLiteral("tip") : QStringLiteral("tips"))));
        }
    }
    if (summary.assumedDurations > 0) {
        eveningFindings.append(finding(PlanFinding::Info, -1, -1,
                                       QStringLiteral("%1 of unknown length counted as %2 minutes each.")
                                           .arg(counted(summary.assumedDurations, QStringLiteral("singing call"),
                                                        QStringLiteral("singing calls")))
                                           .arg(params.assumedSingingMinutes)));
    }
    if (summary.unknownBpm > 0) {
        eveningFindings.append(finding(PlanFinding::Info, -1, -1,
                                       QStringLiteral("%1 without a BPM, left out of the tempo check.")
                                           .arg(counted(summary.unknownBpm, QStringLiteral("patter"),
                                                        QStringLiteral("patters")))));
    }

    summary.findings = eveningFindings + tipFindings;
    return summary;
}

QList<PlannedTip> tipsFromPlaylistRows(const QList<PlaylistCsvRow> &rows,
                                       const std::function<PlannedSong(const PlaylistCsvRow &)> &songFor)
{
    QList<PlannedTip> tips;
    for (const PlaylistCsvRow &row : rows) {
        if (isPlaylistMarkerPath(row.path)) {
            PlannedTip tip;
            tip.marker = row;
            tips.append(tip);
            continue;
        }
        if (tips.isEmpty()) {
            tips.append(PlannedTip()); // songs before the first marker
        }
        PlannedSong song = songFor ? songFor(row) : PlannedSong();
        song.row = row;
        tips.last().songs.append(song);
    }
    return tips;
}

QList<PlaylistCsvRow> playlistRowsFromTips(const QList<PlannedTip> &tips)
{
    QList<PlaylistCsvRow> rows;
    for (const PlannedTip &tip : tips) {
        if (!tip.marker.path.isEmpty()) {
            rows.append(tip.marker);
        }
        for (const PlannedSong &song : tip.songs) {
            rows.append(song.row);
        }
    }
    return rows;
}

bool tagsContain(const QString &tags, const QString &tag)
{
    const QString wanted = tag.trimmed();
    if (wanted.isEmpty()) {
        return false;
    }
    const QStringList list = tags.split(QLatin1Char(' '), Qt::SkipEmptyParts);
    for (const QString &t : list) {
        if (t.compare(wanted, Qt::CaseInsensitive) == 0) {
            return true;
        }
    }
    return false;
}

PlannedSong::Kind plannedKindForType(const QString &type, const QStringList &patterTypes,
                                     const QStringList &singingTypes)
{
    const QString t = type.trimmed();
    if (t.isEmpty()) {
        return PlannedSong::Other;
    }
    if (patterTypes.contains(t, Qt::CaseInsensitive)) {
        return PlannedSong::Patter;
    }
    if (singingTypes.contains(t, Qt::CaseInsensitive)) {
        return PlannedSong::Singing;
    }
    return PlannedSong::Other;
}

double plannedBpm(int tempo, bool tempoIsPercent)
{
    return (tempo > 0 && !tempoIsPercent) ? double(tempo) : 0.0;
}

PlannedSong PlannerSongIndex::songFor(const PlaylistCsvRow &row) const
{
    PlannedSong song = byPath.value(row.path);
    song.row = row;
    return song;
}

void PlannerSongIndex::add(const PlannedSong &song)
{
    byPath.insert(song.row.path, song);
    if (song.hasPlannerTag) {
        pool.append(song.row.path);
    }
}

void PlannerSongIndex::sortPool()
{
    std::sort(pool.begin(), pool.end(), [this](const QString &a, const QString &b) {
        const int kindA = int(byPath.value(a).kind);
        const int kindB = int(byPath.value(b).kind);
        if (kindA != kindB) {
            return kindA < kindB; // Patter, Singing, Other
        }
        return a.compare(b, Qt::CaseInsensitive) < 0;
    });
}

QList<PlayedSong> withoutRepeats(const QList<PlayedSong> &plays)
{
    QList<PlayedSong> result;
    for (const PlayedSong &play : plays) {
        if (result.isEmpty() || result.last().path != play.path) {
            result.append(play);
        }
    }
    return result;
}

PlanComparison comparePlanWithPlays(const QList<PlannedTip> &tips, const QList<PlayedSong> &allPlays)
{
    const QList<PlayedSong> plays = withoutRepeats(allPlays);
    PlanComparison result;
    QHash<QString, int> timesPlayed;
    for (const PlayedSong &play : plays) {
        timesPlayed[play.path]++;
    }

    QHash<QString, int> left = timesPlayed; // plays not yet matched to a song in the plan
    for (const PlannedTip &tip : tips) {
        QList<bool> playedHere;
        for (const PlannedSong &song : tip.songs) {
            auto it = left.find(song.row.path);
            const bool played = it != left.end() && it.value() > 0;
            if (played) {
                it.value()--;
                result.playedPlanned++;
            }
            playedHere.append(played);
            result.plannedSongs++;
        }
        result.played.append(playedHere);
    }

    // The plan used the first plays of each song; the ones after those are unplanned.
    QHash<QString, int> usedByPlan;
    for (auto it = timesPlayed.cbegin(); it != timesPlayed.cend(); ++it) {
        usedByPlan.insert(it.key(), it.value() - left.value(it.key()));
    }
    for (const PlayedSong &play : plays) {
        int &used = usedByPlan[play.path];
        if (used > 0) {
            used--;
            continue;
        }
        result.unplanned.append(play);
    }
    return result;
}

QList<PlannedTip> tipsFromPlays(const QList<PlayedSong> &plays,
                                const std::function<PlannedSong(const PlaylistCsvRow &)> &songFor,
                                const std::function<QString(int)> &markerFor)
{
    QList<PlannedTip> tips;
    bool tipHasSinging = false;
    const QList<PlayedSong> played = withoutRepeats(plays);
    for (const PlayedSong &play : played) {
        const PlaylistCsvRow row = {play.path, QStringLiteral("0"), QStringLiteral("0")};
        PlannedSong song = songFor ? songFor(row) : PlannedSong();
        if (song.row.path != play.path) {
            song.row = row;
        }

        if (tips.isEmpty() || (song.kind == PlannedSong::Patter && tipHasSinging)) {
            PlannedTip tip;
            const int number = int(tips.size()) + 1;
            tip.marker = {markerFor ? markerFor(number) : QString(), QStringLiteral("0"), QStringLiteral("0")};
            tips.append(tip);
            tipHasSinging = false;
        }
        if (song.kind == PlannedSong::Singing) {
            tipHasSinging = true;
        }
        tips.last().songs.append(song);
    }
    return tips;
}

void playWindow(const QDateTime &evening, qint64 budgetMS, QDateTime &from, QDateTime &to)
{
    if (budgetMS > 0) {
        from = evening.addSecs(-60 * 60);
        to = evening.addMSecs(budgetMS).addSecs(2 * 60 * 60);
    } else {
        from = QDateTime(evening.date(), QTime(0, 0));
        to = QDateTime(evening.date().addDays(1), QTime(0, 0));
    }
}
