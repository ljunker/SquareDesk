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
