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

// SongSettings: play history -- marking songs played, importing plays, song ages,
//   and calls taught.

#include <QtSql/QSqlDatabase>
#include <QtSql/QSqlQuery>
#include <QtSql/QSqlError>
#include <QVariant>
#include <QDebug>
#include <QDateTime>
#include <QTimeZone>
#include <QFileInfo>
#include <QSet>
#include <algorithm>
#include <vector>
#include <map>
#include <utility>

#include "songsettings.h"
#include "sessioninfo.h"
#include "clubinfo.h"
#include "default_colors.h"

// The songs.filename prefix that marks a row as keyed by Apple Music's persistentID rather
//   than by a path relative to the music root.  See setAppleMusicPersistentIDs() below for why
//   an Apple Music track cannot be keyed by its path (issue #1747).
static const QString kAppleMusicKeyPrefix = "applemusic:";

using namespace std;


void SongSettings::markSongPlayed(const QString &filename, const QString &filenameWithPath)
{
    QString filenameWithPathNormalized = songKeyFor(filenameWithPath);
    int song_rowid = getSongIDFromFilename(filename, filenameWithPathNormalized);

    // #1684: a song only gets a songs row when saveSettings() runs (Import & Organize, or a
    //   settings change/song switch).  A song that was just dropped into the music directory and
    //   played right away has no row yet, so the lookup above returns -1.  Inserting -1 here would
    //   record the play against a song_rowid that matches nothing, and it would be invisible in
    //   Song Play History forever.  So: create the minimal row now, and use it.
    if (-1 == song_rowid)
    {
        QSqlQuery insertQ(m_db);
        insertQ.prepare("INSERT OR IGNORE INTO songs(filename, songname) VALUES (:filename, :songname)");
        insertQ.bindValue(":filename", filenameWithPathNormalized);
        insertQ.bindValue(":songname", filename);
        exec("markSongPlayed_addSong", insertQ);

        song_rowid = getSongIDFromFilenameAlone(filenameWithPathNormalized);
    }

    QSqlQuery q(m_db);
    q.prepare("INSERT INTO song_plays(song_rowid,session_rowid) VALUES (:song_rowid, :session_rowid)");
    q.bindValue(":song_rowid", song_rowid);
    q.bindValue(":session_rowid", current_session_id);
    exec("markSongPlayed", q);
}

// #1745: fold plays that happened somewhere else -- today, Apple Music's lastPlayedDate -- into
//   song_plays, so the Age and Recent columns can see them.  Those columns need no changes at all
//   for this: getSongAges() already does max(played_on) per song, keyed by the same normalized
//   path that loadMusicList() looks each row up by, and Recent is derived from Age.
//
//   Three things make this safe to run on every resync:
//     - session_rowid is NULL, because an Apple Music play belongs to no session (see the schema
//       comment above).  It is also exactly the shape #1721 wants, where a play event carries no
//       session and gets attributed to a club dynamically.  Recording these as "Practice" instead
//       would be lossy: nothing downstream could ever tell them from real Practice plays again.
//     - played_on is normalized to the same "yyyy-MM-dd HH:mm:ss" UTC spelling CURRENT_TIMESTAMP
//       writes.  The ISO 8601 form Music gives us ("...T14:03:22Z") would parse fine in
//       julianday(), but the de-dupe below compares played_on as a string, so the spellings have
//       to agree or every resync would insert the same play over again.
//     - the insert is a no-op when this song already has a play at this exact instant, which is
//       what makes resyncing idempotent.  Music gives one lastPlayedDate per track, never a
//       history, so a track contributes at most one row until it is played in Music again.
//
//   Returns the number of plays actually inserted.
int SongSettings::importExternalPlays(const QHash<QString, QString> &lastPlayedByPath,
                                      const QString &origin)
{
    if (!databaseOpened || lastPlayedByPath.isEmpty())
    {
        return 0;
    }

    // One transaction: SQLite commits every loose INSERT on its own, and the first sync of a large
    //   Apple Music library can insert thousands of rows.  Later syncs insert nearly none, but the
    //   de-dupe SELECT below still runs once per track, so it wants to be in here too.
    m_db.transaction();

    QSqlQuery insertQ(m_db);
    insertQ.prepare("INSERT INTO song_plays(song_rowid,session_rowid,played_on,origin)"
                    " SELECT :song_rowid, NULL, :played_on, :origin"
                    " WHERE NOT EXISTS (SELECT 1 FROM song_plays"
                    "                    WHERE song_rowid = :song_rowid2 AND played_on = :played_on2)");

    int inserted = 0;

    for (auto it = lastPlayedByPath.constBegin(); it != lastPlayedByPath.constEnd(); ++it)
    {
        const QDateTime lastPlayed = QDateTime::fromString(it.value(), Qt::ISODate);
        if (!lastPlayed.isValid())
        {
            continue;   // never played, or a date we can't read -- nothing to record either way
        }
        const QString playedOn = lastPlayed.toUTC().toString("yyyy-MM-dd HH:mm:ss");

        const QString filenameWithPathNormalized = songKeyFor(it.key());
        const QString songname = QFileInfo(it.key()).fileName();

        // Deliberately getSongIDFromFilenameAlone() and not getSongIDFromFilename(): the latter
        //   falls back to matching on the bare filename and then REWRITES that row's path to the
        //   one we passed in.  That is right when a song moved inside the Music Directory, but
        //   here it would repoint a Music Directory song at an Apple Music path whenever the two
        //   happen to share a base name.
        int song_rowid = getSongIDFromFilenameAlone(filenameWithPathNormalized);

        // Same reasoning as markSongPlayed(): a song only gets a songs row when saveSettings()
        //   runs, and an Apple Music track that has never been played in SquareDesk has none.  The
        //   join in getSongAges() would drop the play silently, so create the minimal row now.
        if (-1 == song_rowid)
        {
            QSqlQuery addQ(m_db);
            addQ.prepare("INSERT OR IGNORE INTO songs(filename, songname) VALUES (:filename, :songname)");
            addQ.bindValue(":filename", filenameWithPathNormalized);
            addQ.bindValue(":songname", songname);
            exec("importExternalPlays_addSong", addQ);

            song_rowid = getSongIDFromFilenameAlone(filenameWithPathNormalized);
            if (-1 == song_rowid)
            {
                continue;   // couldn't make one; don't record a play against a rowid that matches nothing
            }
        }

        insertQ.bindValue(":song_rowid",  song_rowid);
        insertQ.bindValue(":played_on",   playedOn);
        insertQ.bindValue(":origin",      origin);
        insertQ.bindValue(":song_rowid2", song_rowid);
        insertQ.bindValue(":played_on2",  playedOn);
        exec("importExternalPlays", insertQ);

        inserted += qMax(0, insertQ.numRowsAffected());
    }

    m_db.commit();

    return inserted;
}

QString SongSettings::getCallTaughtOn(const QString &program, const QString &call_name)
{
    QSqlQuery q(m_db);
    q.prepare("SELECT date(taught_on, 'localtime') FROM call_taught_on WHERE dance_program= :dance_program AND call_name = :call_name AND session_rowid = :session_rowid");
    q.bindValue(":session_rowid", current_session_id);
    q.bindValue(":dance_program", program);
    q.bindValue(":call_name", call_name);
    exec("getCallTaughtOn", q);
    if (q.next())
    {
        return q.value(0).toString();
    }
    return QString("");
}

void SongSettings::setCallTaught(const QString &program, const QString &call_name)
{
    QSqlQuery q(m_db);
    q.prepare("INSERT INTO call_taught_on(dance_program, call_name, session_rowid) VALUES (:dance_program, :call_name, :session_rowid)");
    q.bindValue(":session_rowid", current_session_id);
    q.bindValue(":dance_program", program);
    q.bindValue(":call_name", call_name);
    exec("setCallTaught", q);
}
// Change the date a call was taught, e.g. when it's checked off after the fact (#1766).
//   taught_on is stored in UTC and shown as date(taught_on, 'localtime'), so store local
//   noon converted to UTC, which displays back as exactly this date in any time zone.
//   Updates every matching row, since older databases can have duplicates.
void SongSettings::setCallTaughtOn(const QString &program, const QString &call_name, const QDate &date)
{
    QSqlQuery q(m_db);
    q.prepare("UPDATE call_taught_on SET taught_on = datetime(:taught_date || ' 12:00:00', 'utc') WHERE dance_program = :dance_program AND call_name = :call_name AND session_rowid = :session_rowid");
    q.bindValue(":taught_date", date.toString("yyyy-MM-dd"));
    q.bindValue(":session_rowid", current_session_id);
    q.bindValue(":dance_program", program);
    q.bindValue(":call_name", call_name);
    exec("setCallTaughtOn", q);
}
void SongSettings::deleteCallTaught(const QString &program, const QString &call_name)
{
    QSqlQuery q(m_db);
    q.prepare("DELETE FROM call_taught_on WHERE dance_program = :dance_program AND call_name = :call_name AND session_rowid = :session_rowid");
    q.bindValue(":session_rowid", current_session_id);
    q.bindValue(":dance_program", program);
    q.bindValue(":call_name", call_name);
    exec("deleteCallTaught", q);
}

void SongSettings::clearTaughtCalls(const QString &program)
{
    QSqlQuery q(m_db);
    q.prepare("DELETE FROM call_taught_on WHERE session_rowid = :session_rowid AND dance_program = :dance_program");
    q.bindValue(":session_rowid", current_session_id);
    q.bindValue(":dance_program", program);
    exec("clearTaughtCalls", q);
}


// played_on, "yyyy-MM-dd HH:mm:ss" in UTC, taken apart by hand: QDateTime::fromString() is slow, and
//   this runs on every play there has ever been
static QDateTime playedOnUtc(const QString &text)
{
    if (text.size() < 19) {
        return QDateTime();
    }
    QStringView v(text);
    return QDateTime(QDate(v.mid(0, 4).toInt(), v.mid(5, 2).toInt(), v.mid(8, 2).toInt()),
                     QTime(v.mid(11, 2).toInt(), v.mid(14, 2).toInt(), v.mid(17, 2).toInt()),
                     QTimeZone::UTC);
}

void SongSettings::getSongPlayHistory(SongPlayEvent &event,
                            int clubID,
                            bool omitStartDate,
                            QString startDate,
                            bool omitEndDate,
                            QString endDate)
{
    // #1684: song_plays is the driving table here, and the join to songs is a LEFT JOIN, so that a
    //   play whose song_rowid matches no song (written by older versions, which recorded -1 when the
    //   song was not yet in the songs table) still shows up, rather than silently disappearing.
    //
    // The club filter (issue #1721) counts plays exactly as Age and Recent do; see getSongAgesForClub().
    QString sql("SELECT COALESCE(songs.name,'<song not recorded>'), played_on, datetime(played_on,'localtime'), COALESCE(songs.filename,''), pitch, tempo, last_cuesheet FROM song_plays LEFT JOIN songs ON songs.rowid=song_plays.song_rowid");
    QStringList whereClause;

    const ClubPlayMatcher matcher = clubPlayMatcher(getClubInfo(), clubID, QDate::currentDate());
    if (!matcher.all)
    {
        whereClause.append("COALESCE(song_plays.origin,'squaredesk') = 'squaredesk'");
    }
    if (!omitStartDate)
    {
        whereClause.append("played_on > :start_date");
    }
    if (!omitEndDate)
    {
        whereClause.append("played_on < :end_date");
    }
    if (!whereClause.empty())
    {
        sql += " WHERE " + whereClause.join(" AND ");
    }
    // #1745: this used to have no ORDER BY at all, and came back in rowid order, which was
    //   chronological only because every play was appended as it happened.  Imported Apple Music
    //   plays are back-dated, so rowid order is no longer play order -- say what we actually mean.
    sql += " ORDER BY played_on";
    QSqlQuery q(m_db);
    q.prepare(sql);
    if (!omitStartDate)
    {
        q.bindValue(":start_date", startDate);
    }
    if (!omitEndDate)
    {
        q.bindValue(":end_date", endDate);
    }
    exec("songplayhistory", q);
    while (q.next())
    {
        if (!matcher.all && !matcher.matches(playedOnUtc(q.value(1).toString())))
        {
            continue;
        }
        event(q.value(0).toString(), // name
              q.value(1).toString(), // UTC time
              q.value(2).toString(), // local time
              q.value(3).toString(), // filename
              q.value(4).toString(), // pitch (NOTE: current pitch, not necessarily the pitch at playback time - FIX)
              q.value(5).toString(), // tempo (NOTE: current tempo, not necessarily the tempo at playback time - FIX)
              removeRootDirs(q.value(6).toString())  // last_cuesheet (NOTE: current last_cuesheet, not necessarily the last_cuesheet at playback time - FIX)
              );
    }
}

// lastPlayed (issue #1783) comes from the same max(played_on) as the age, so the Age and Date Last
//   Played columns can never disagree.  played_on is UTC for every origin -- CURRENT_TIMESTAMP for
//   SquareDesk's own plays, and importExternalPlays() normalizes Apple Music's to the same spelling
//   -- so it is an absolute instant, and is converted to whatever time zone the computer is in now.
//
// All (issue #1721) is every play, of every origin, as Show All Song Ages used to be.  Any other
//   club, and Other, go through getSongAgesForClub().
void SongSettings::getSongAges(QHash<QString,QString> &ages, QHash<QString,QDateTime> *lastPlayed)
{
    if (club_for_ages_id != kClubAll) {
        getSongAgesForClub(club_for_ages_id, ages, lastPlayed);
        return;
    }

    QString sql("SELECT filename, julianday('now') - julianday(max(played_on)), max(played_on) FROM songs JOIN song_plays ON song_plays.song_rowid=songs.rowid");
    sql += " GROUP BY songs.rowid";
    QSqlQuery q(m_db);
    q.prepare(sql);

    exec("songAges", q);
    while (q.next())
    {
//        int age = q.value(1).toInt();
//        QString str(QString("%1").arg(age, 3));
        QString str = q.value(1).toString();  // leave it as a float string
        ages[q.value(0).toString()] = str;

        if (lastPlayed != nullptr)
        {
            QDateTime when = QDateTime::fromString(q.value(2).toString(), "yyyy-MM-dd HH:mm:ss");
            if (when.isValid())
            {
                when.setTimeZone(QTimeZone::UTC);
                lastPlayed->insert(q.value(0).toString(), when.toLocalTime());
            }
        }
    }
}

// A play counts for a club when it happened during one of the club's events, and for Other when it
//   happened during none (issue #1721), whatever session it was recorded under.  So editing a rule,
//   or adding a one-off, changes Age and Recent for past plays too.  played_on is written about a
//   second after playback starts.
//
// There's no index on played_on, so rather than join the plays against hundreds of events in SQL,
//   read every play once and look each one up in the (sorted) event windows.
//
// Only SquareDesk's own plays count, for now: imported Apple Music plays are left out.  They still
//   show under All.
QList<QPair<QString, QDateTime>> SongSettings::playsBetween(const QDateTime &from, const QDateTime &to)
{
    QList<QPair<QString, QDateTime>> plays;
    QSqlQuery q(m_db);
    q.setForwardOnly(true);
    q.prepare("SELECT songs.filename, song_plays.played_on FROM songs JOIN song_plays ON song_plays.song_rowid=songs.rowid"
              " WHERE COALESCE(song_plays.origin,'squaredesk') = 'squaredesk'"
              " AND song_plays.played_on >= :from AND song_plays.played_on < :to"
              " ORDER BY song_plays.played_on, song_plays.rowid");
    q.bindValue(":from", from.toUTC().toString("yyyy-MM-dd HH:mm:ss"));
    q.bindValue(":to", to.toUTC().toString("yyyy-MM-dd HH:mm:ss"));
    exec("playsBetween", q);
    while (q.next()) {
        const QDateTime when = playedOnUtc(q.value(1).toString());
        if (when.isValid()) {
            plays.append({q.value(0).toString(), when.toLocalTime()});
        }
    }
    return plays;
}

QHash<QString, QDateTime> SongSettings::lastPlayedAtClub(int clubID)
{
    QHash<QString, QString> ages;
    QHash<QString, QDateTime> lastPlayed;
    getSongAgesForClub(clubID, ages, &lastPlayed);
    return lastPlayed;
}

void SongSettings::getSongAgesForClub(int clubID, QHash<QString, QString> &ages, QHash<QString, QDateTime> *lastPlayed)
{
    const QDateTime nowUtc = QDateTime::currentDateTimeUtc();
    const ClubPlayMatcher matcher = clubPlayMatcher(getClubInfo(), clubID, QDate::currentDate());
    if (matcher.inside && matcher.windows.isEmpty()) {
        return;   // a club with no events: nothing can count
    }

    QSqlQuery q(m_db);
    q.setForwardOnly(true);
    QString sql("SELECT songs.filename, song_plays.played_on FROM songs JOIN song_plays ON song_plays.song_rowid=songs.rowid"
                " WHERE COALESCE(song_plays.origin,'squaredesk') = 'squaredesk'");
    if (matcher.inside) {
        sql += " AND song_plays.played_on >= :since";   // nothing before the first event can count
    }
    q.prepare(sql);
    if (matcher.inside) {
        q.bindValue(":since", matcher.windows.first().start.toString("yyyy-MM-dd HH:mm:ss"));
    }
    exec("songAgesForClub", q);

    QHash<QString, QDateTime> latest;   // filename -> its latest play that counts (UTC)
    while (q.next())
    {
        const QDateTime when = playedOnUtc(q.value(1).toString());
        if (!when.isValid() || !matcher.matches(when)) {
            continue;
        }
        const QString filename = q.value(0).toString();
        auto it = latest.find(filename);
        if (it == latest.end()) {
            latest.insert(filename, when);
        } else if (when > it.value()) {
            it.value() = when;
        }
    }

    for (auto it = latest.cbegin(); it != latest.cend(); ++it) {
        // fractional days, as julianday('now') - julianday(played_on) gives it in getSongAges()
        ages[it.key()] = QString::number(double(it.value().secsTo(nowUtc)) / 86400.0, 'f', 10);
        if (lastPlayed != nullptr) {
            lastPlayed->insert(it.key(), it.value().toLocalTime());
        }
    }
}

// When every song was played, oldest first: SquareDesk's own plays, as Age and Recent count them
//   (Apple Music's imported plays are left out).  For Clubs > Suggest Clubs from Play History
//   (issue #1814), which works out clubs from the times alone.
QList<QDateTime> SongSettings::getPlayTimesUtc()
{
    QList<QDateTime> plays;
    QSqlQuery q(m_db);
    q.setForwardOnly(true);
    q.prepare("SELECT played_on FROM song_plays WHERE COALESCE(origin,'squaredesk') = 'squaredesk' ORDER BY played_on");
    exec("playTimesUtc", q);
    while (q.next()) {
        const QDateTime when = playedOnUtc(q.value(0).toString());
        if (when.isValid()) {
            plays.append(when);
        }
    }
    return plays;
}

QString SongSettings::getSongAge(const QString &filename, const QString &filenameWithPath, bool show_all_sessions)
{
    Q_UNUSED(filename)
    Q_UNUSED(filenameWithPath)
    Q_UNUSED(show_all_sessions)

    // return(QString("999")); // I don't think the return value is actually used anywhere nowadays, so let's avoid making 2 sqlite queries per songTable entry
    //                         // Using "999" in case this shows up somewhere.  (So far, I don't see any...)
#if 1
    QString filenameWithPathNormalized = songKeyFor(filenameWithPath);
    QString sql = "SELECT julianday('now') - julianday(played_on) FROM song_plays JOIN songs ON songs.rowid = song_plays.song_rowid WHERE ";
    if (!show_all_sessions)
    {
        sql += "session_rowid = :session_rowid AND ";
    }

    sql += "songs.filename = :filename ORDER BY played_on DESC LIMIT 1";

    {
        QSqlQuery q(m_db);
        q.prepare(sql);
        q.bindValue(":filename", filenameWithPathNormalized);
        q.bindValue(":session_rowid", current_session_id);
        exec("getSongAge", q);

        if (q.next())
        {
//            int age = q.value(0).toInt();
//            QString str(QString("%1").arg(age, 3));
            QString str = q.value(0).toString();  // leave it as a float string
            return str;
        }
    }

    {
        QSqlQuery q(m_db);
        q.prepare(sql);
        q.bindValue(":filename", filename);
        q.bindValue(":session_rowid", current_session_id);
        exec("getSongAge", q);

        if (q.next())
        {
//            int age = q.value(0).toInt();
//            QString str(QString("%1").arg(age, 3));
QString str = q.value(0).toString(); // leave it as a float string
return str;
        }
    }
    return QString("");
#endif
}
