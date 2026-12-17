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

// SongSettings: sessions and clubs.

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


int SongSettings::currentSessionIDByClubs(const QDateTime &now, int *clubID)
{
    QList<SessionInfo> sessions = getSessionInfo();
    int sessionID = 1;   // wrong, if there are deleted rows in Sessions table
    for (const auto &s : std::as_const(sessions)) {
        if (s.order_number == 0) {   // with no club event on, the first session (Practice): plays for Other are recorded there
            sessionID = s.id;
        }
    }

    // Read-only: this runs once a minute, even while the Preferences dialog is open, so it must
    //   not add sessions (the dialog's OK would delete them again).  ensureSessionsForClubs() does.
    QList<ClubInfo> clubs = getClubInfo();
    int club = currentClubIndex(clubs, now);
    if (clubID != nullptr) {
        *clubID = (club >= 0) ? clubs[club].id : -1;
    }
    if (club >= 0) {
        for (const auto &s : std::as_const(sessions)) {
            if (s.name == clubs[club].name) {
                sessionID = s.id;
                break;
            }
        }
    }
    return sessionID;
}

void SongSettings::ensureSessionsForClubs()
{
    QList<SessionInfo> sessions = getSessionInfo();
    QSet<QString> names;
    int nextOrder = 0;
    for (const auto &s : std::as_const(sessions)) {
        names.insert(s.name);
        nextOrder = std::max(nextOrder, s.order_number + 1);
    }

    QSqlQuery q(m_db);
    q.prepare("INSERT INTO sessions(deleted, name, order_number, day_of_week) "
              " VALUES (0, :name, :order_number, 0)");   // no day, so the day-and-time mode never picks it
    const QList<ClubInfo> clubs = getClubInfo();
    for (const auto &club : clubs) {
        if (!names.contains(club.name)) {
            q.bindValue(":name", club.name);
            q.bindValue(":order_number", nextOrder++);
            exec("ensureSessionsForClubs", q);
            names.insert(club.name);
        }
    }
}


QList<SessionInfo> SongSettings::getSessionInfo()
{
    QList<SessionInfo> sessions;
    
    QString sql = "SELECT name, order_number, rowid, day_of_week, start_minutes FROM sessions WHERE NOT deleted ORDER BY order_number, rowid";
    QSqlQuery q(m_db);
    q.prepare(sql);
    exec("getSessionInfo", q);
    
    while (q.next())
    {
        SessionInfo session;
        session.name = q.value(0).toString();
        session.order_number = q.value(1).toInt();
        session.id = q.value(2).toInt();
        session.day_of_week = q.value(3).toInt();
        if (session.day_of_week < 0)
            session.day_of_week = session.id - 1;
        session.start_minutes = q.value(4).toInt();
        sessions.append(session);
    }
    return sessions;
}

void SongSettings::setSessionInfo(const QList<SessionInfo> &sessions)
{
    QList<SessionInfo> currentSessions(getSessionInfo());
    QHash<int, SessionInfo> sessionsById;
    QHash<QString, SessionInfo> sessionsByName;

    for (auto session : currentSessions)
    {
        sessionsById[session.id] = session;
        sessionsByName[session.name] = session;
    }
    
    {
        QSqlQuery q(m_db);
        q.prepare("BEGIN");
        exec("SessionInfo BEGIN", q);
    }

    {
        QSqlQuery q(m_db);
        exec("SessionInfo DELETE", q, "UPDATE sessions SET deleted = 1,name = 'GarbageValueForUniquifier' || rowid");
    }

    {
        QSqlQuery q_insert(m_db);
        QSqlQuery q_update(m_db);
        q_insert.prepare("INSERT INTO sessions(deleted,name,order_number,day_of_week,start_minutes) "
                         " VALUES (0, :name, :order_number, :day_of_week, :start_minutes)");
        q_update.prepare("UPDATE sessions SET deleted=0,name=:name,order_number=:order_number, "
                         " day_of_week=:day_of_week,start_minutes=:start_minutes"
                         " WHERE rowid=:id");
        for (const auto& session : sessions)
        {
            QSqlQuery *pq;
            if (session.id > 0)
            {
                pq = &q_update; 
                pq->bindValue(":id", session.id);
            }
            else
            {
                pq = &q_insert;
            }
            pq->bindValue(":name", session.name);
            pq->bindValue(":order_number", session.order_number);
            pq->bindValue(":day_of_week", session.day_of_week);
            pq->bindValue(":start_minutes", session.start_minutes);
            exec("SessionInfo UPDATE/INSERT", *pq);
        }
    }


    {
        QSqlQuery q(m_db);
        q.prepare("COMMIT");
        exec("SessionInfo COMMIT", q);
    }
}

// CLUBS (issue #1721) ---------------

// The very first time (the clubs table has never had a row in it), the clubs are made from the
//   sessions (see clubsSeededFromSessions()).
// After that, Clubs and Sessions are independent: a user who deletes every club is not re-seeded.
void SongSettings::seedClubsFromSessionsIfNeeded()
{
    {
        QSqlQuery q(m_db);
        exec("seedClubs COUNT", q, "SELECT COUNT(*) FROM clubs");
        if (!q.next() || q.value(0).toInt() > 0) {
            return;
        }
    }

    QList<ClubInfo> clubs = clubsSeededFromSessions(getSessionInfo(), seed_club_schedules);
    setClubInfo(clubs);
}

// The club that was seeded from the Practice session (the first one, with no day), as long as it
//   still has no rules, has no events and so could only ever show an empty Age column.  Other does
//   its job now (issue #1721), so it goes.  Clubs seeded from now on leave Practice out anyway.
void SongSettings::retireEmptyPracticeClub()
{
    QSqlQuery q(m_db);
    q.prepare("UPDATE clubs SET deleted = 1 WHERE NOT deleted"
              " AND session_rowid IN (SELECT rowid FROM sessions WHERE NOT deleted AND order_number = 0 AND day_of_week = 0)"
              " AND NOT EXISTS (SELECT 1 FROM club_rules WHERE club_rules.club_rowid = clubs.rowid)");
    exec("retireEmptyPracticeClub", q);
}

QList<ClubInfo> SongSettings::getClubInfo()
{
    seedClubsFromSessionsIfNeeded();

    QList<ClubInfo> clubs;
    QHash<int, int> indexById;
    {
        QSqlQuery q(m_db);
        q.prepare("SELECT rowid, name, color, order_number, session_rowid, recent_days FROM clubs WHERE NOT deleted ORDER BY order_number, rowid");
        exec("getClubInfo", q);
        while (q.next()) {
            ClubInfo club;
            club.id = q.value(0).toInt();
            club.name = q.value(1).toString();
            club.color = q.value(2).toString();
            club.order_number = q.value(3).toInt();
            club.session_rowid = q.value(4).isNull() ? -1 : q.value(4).toInt();
            const int recentDays = q.value(5).toInt();   // 0 for NULL
            club.recent_days = recentDays > 0 ? recentDays : kDefaultClubRecentDays;
            indexById[club.id] = clubs.size();
            clubs.append(club);
        }
    }
    {
        QSqlQuery q(m_db);
        q.prepare("SELECT club_rowid, kind, weekday, nth, start_minutes, end_minutes, since_date, until_date, label "
                  " FROM club_rules ORDER BY club_rowid, order_number, rowid");
        exec("getClubInfo rules", q);
        while (q.next()) {
            auto it = indexById.constFind(q.value(0).toInt());
            if (it == indexById.constEnd()) {
                continue;   // a rule of a deleted club
            }
            ClubRule rule;
            rule.kind = q.value(1).toInt();
            rule.weekday = q.value(2).toInt();
            rule.nth = q.value(3).toInt();
            rule.start_minutes = q.value(4).toInt();
            rule.end_minutes = q.value(5).toInt();
            rule.since = QDate::fromString(q.value(6).toString(), Qt::ISODate);
            rule.until = q.value(7).isNull() ? QDate() : QDate::fromString(q.value(7).toString(), Qt::ISODate);
            rule.label = q.value(8).toString();
            clubs[it.value()].rules.append(rule);
        }
    }
    return clubs;
}

// Same shape as setSessionInfo(): every club is marked deleted, then the ones still in the list
//   are brought back (by rowid) or inserted.  Clubs keep their rowids because later work will
//   point at them.  Rules have nothing pointing at them, so they are simply rewritten.
void SongSettings::setClubInfo(const QList<ClubInfo> &clubs)
{
    {
        QSqlQuery q(m_db);
        exec("ClubInfo BEGIN", q, "BEGIN");
    }
    {
        QSqlQuery q(m_db);
        exec("ClubInfo DELETE", q, "UPDATE clubs SET deleted = 1");
    }
    {
        QSqlQuery q(m_db);
        exec("ClubInfo DELETE rules", q, "DELETE FROM club_rules");
    }
    {
        QSqlQuery q_insert(m_db);
        QSqlQuery q_update(m_db);
        QSqlQuery q_rule(m_db);
        q_insert.prepare("INSERT INTO clubs(deleted, name, color, order_number, session_rowid, recent_days) "
                         " VALUES (0, :name, :color, :order_number, :session_rowid, :recent_days)");
        q_update.prepare("UPDATE clubs SET deleted=0, name=:name, color=:color, order_number=:order_number, "
                         " session_rowid=:session_rowid, recent_days=:recent_days WHERE rowid=:id");
        q_rule.prepare("INSERT INTO club_rules(club_rowid, order_number, kind, weekday, nth, start_minutes, end_minutes, since_date, until_date, label) "
                       " VALUES (:club_rowid, :order_number, :kind, :weekday, :nth, :start_minutes, :end_minutes, :since_date, :until_date, :label)");

        for (int i = 0; i < clubs.size(); ++i) {
            const ClubInfo &club = clubs[i];
            QSqlQuery *pq = (club.id > 0) ? &q_update : &q_insert;
            if (club.id > 0) {
                pq->bindValue(":id", club.id);
            }
            pq->bindValue(":name", club.name);
            pq->bindValue(":color", club.color);
            pq->bindValue(":order_number", i);
            pq->bindValue(":session_rowid", club.session_rowid > 0 ? QVariant(club.session_rowid) : QVariant(QMetaType(QMetaType::Int)));
            pq->bindValue(":recent_days", club.recent_days > 0 ? club.recent_days : kDefaultClubRecentDays);
            exec("ClubInfo UPDATE/INSERT", *pq);

            int clubId = (club.id > 0) ? club.id : pq->lastInsertId().toInt();
            for (int r = 0; r < club.rules.size(); ++r) {
                const ClubRule &rule = club.rules[r];
                q_rule.bindValue(":club_rowid", clubId);
                q_rule.bindValue(":order_number", r);
                q_rule.bindValue(":kind", rule.kind);
                q_rule.bindValue(":weekday", rule.weekday);
                q_rule.bindValue(":nth", rule.nth);
                q_rule.bindValue(":start_minutes", rule.start_minutes);
                q_rule.bindValue(":end_minutes", rule.end_minutes);
                q_rule.bindValue(":since_date", rule.since.toString(Qt::ISODate));
                q_rule.bindValue(":until_date", rule.until.isValid() ? QVariant(rule.until.toString(Qt::ISODate)) : QVariant(QMetaType(QMetaType::QString)));
                q_rule.bindValue(":label", rule.label);
                exec("ClubInfo rule INSERT", q_rule);
            }
        }
    }
    {
        QSqlQuery q(m_db);
        exec("ClubInfo COMMIT", q, "COMMIT");
    }
}
