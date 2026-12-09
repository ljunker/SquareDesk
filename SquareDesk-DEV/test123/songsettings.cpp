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




void SongSettings::exec(const char *where, QSqlQuery &q)
{
    q.exec();
    debugErrors(where, q);
}

void SongSettings::exec(const char *where, QSqlQuery &q, const QString &str)
{
    q.exec(str);
    if (debugErrors(where, q))
    {
        qInfo() << str;
    }
}


bool SongSettings::debugErrors(const char *where, QSqlQuery & q)
{
    bool hadError = false;
    if (m_db.lastError().type() != QSqlError::NoError)
    {
        hadError = true;
        qDebug() << where << ":" << m_db.lastError();
        qInfo() << where << ":" << m_db.lastError();
    }
    if (q.lastError().type() != QSqlError::NoError)
    {
        hadError = true;
        qDebug() << where << ":" << q.lastError();
        qInfo() << where << ":" << q.lastError();
    }
    return hadError;
}


class RowDefinition {
public:
    RowDefinition(const char *name, const char *definition)
        :
        name(name), definition(definition),
        found(false)
    {}
    const char *name;
    const char *definition;
    bool found;
};

class TableDefinition {
public:
    TableDefinition(const char *name, RowDefinition *rows)
        :
        name(name), rows(rows)
    {}
    const char *name;
    RowDefinition *rows;
};

class IndexDefinition {
public:
    IndexDefinition(const char *name, const char *definition, bool unique = false) :
        name(name), definition(definition), unique(unique)
    {}

    const char *name;
    const char *definition;
    bool unique;
};


void SongSettings::ensureIndex(IndexDefinition *index_definition)
{
    QSqlQuery q(m_db);
    exec("ensureIndex", q, "PRAGMA INDEX_INFO(" + QString(index_definition->name) + ")");
    bool found_any_fields = false;
    while (q.next())
    {
        found_any_fields = true;
    }
    if (!found_any_fields)
    {
        QString sql = "CREATE ";
        sql +=(index_definition->unique ? "UNIQUE " : "");
        sql += "INDEX ";
        sql += index_definition->name;
        sql += " ON ";
        sql += index_definition->definition;
        exec("ensureIndex: create", q, sql);
    }
}

void SongSettings::ensureSchema(TableDefinition *table_definition)
{
    QSqlQuery q(m_db);
    exec("ensureSchema", q, "PRAGMA TABLE_INFO(" + QString(table_definition->name) + ")");

    bool found_any_fields = false;
    vector<QString> alter_statements;

    while (q.next())
    {
        found_any_fields = true;
        /* int column_number = q.value(0).toInt(); */
        QString field_name = q.value(1).toString();
        for (int i = 0; table_definition->rows[i].name; ++i)
        {
            RowDefinition *row = &table_definition->rows[i];
            if (field_name == row->name)
            {
                row->found = true;
            }
        }
    }
    if (found_any_fields)
    {
        for (int i = 0; table_definition->rows[i].name; ++i)
        {
            RowDefinition *row = &table_definition->rows[i];
            if (!row->found)
            {
                QString alter = "ALTER TABLE ";
                alter +=  table_definition->name;
                alter += " ADD COLUMN ";
                alter += row->name;
                alter += " ";
                alter += row->definition;
                alter_statements.push_back(alter);
            }
        }
    }
    else
    {
        QString alter = "CREATE TABLE ";
        alter +=  table_definition->name;
        alter += " (\n";
        for (int i = 0; table_definition->rows[i].name; ++i)
        {
            RowDefinition *row = &table_definition->rows[i];
            alter += "  ";
            alter += row->name;
            alter += " ";
            alter += row->definition;
            if (table_definition->rows[i+1].name)
                alter += ",";
            alter += "\n";
        }
        alter += "\n)\n";

        alter_statements.insert(alter_statements.begin(), alter);
    }
    for (const auto& alter : alter_statements)
    {
        exec("ensureSchema", q, alter);
    }
}


RowDefinition song_rows[] =
{
    RowDefinition("filename", "text PRIMARY KEY"),
    RowDefinition("songname", "text"),
    RowDefinition("name", "text"),
    RowDefinition("pitch", "int"),
    RowDefinition("tempo", "int"),
    RowDefinition("tempoIsPercent", "int"),
    RowDefinition("volume", "int"),
    RowDefinition("introPos", "float"),
    RowDefinition("outroPos", "float"),
    RowDefinition("last_cuesheet", "text"),
    RowDefinition("songLength", "float"),
    RowDefinition("introOutroIsTimeBased", "int"),
    RowDefinition("treble", "int"),
    RowDefinition("bass", "int"),
    RowDefinition("midrange", "int"),
    RowDefinition("mix", "int"),
    RowDefinition("loop", "int"),   // 1 = yes, -1 = no, 0 = not set yet
    RowDefinition("tags", "text"),
    RowDefinition("replayGain", "float"),  // NULL = not set yet, else replayGain in dB

    // Adding a new per-song setting?  This is location 2 out of 6 to change.
    RowDefinition("VSTsettings", "text"),  // NULL = not set yet, else "LoudMax:123,456,789,123;OtherPlugin:a,b,c"

    RowDefinition(nullptr, nullptr), // NULL, NULL),
};

TableDefinition song_table("songs", song_rows);

RowDefinition session_rows[] =
{
    RowDefinition("name", "text"),
    RowDefinition("order_number", "INTEGER DEFAULT 0"),
    RowDefinition("deleted", "INTEGER DEFAULT 0"),
    RowDefinition("day_of_week", "INTEGER DEFAULT -1"),
    RowDefinition("start_minutes", "INTEGER DEFAULT 0"),
    RowDefinition(nullptr, nullptr), // NULL, NULL),
};
TableDefinition session_table("sessions", session_rows);

RowDefinition song_play_rows[] =
{
    RowDefinition("song_rowid", "int references songs(rowid)"),
    // NULL == this play belongs to no session.  Every per-session query here says
    //   "session_rowid = :session_rowid", which never matches NULL, so such a play is invisible in
    //   a session's Age column and shows up only under "Show All Song Ages".  That is the right
    //   answer for a play SquareDesk did not make: see importExternalPlays() (issue #1745).
    RowDefinition("session_rowid", "int references session(rowid)"),
    RowDefinition("played_on", "DATETIME DEFAULT CURRENT_TIMESTAMP"),
    // Where the play event came from: 'squaredesk' for one we played ourselves, 'applemusic' for a
    //   lastPlayedDate imported from Music.app.  Existing rows predate Apple Music import, so the
    //   DEFAULT backfills them correctly when ensureSchema() adds the column (issue #1745).
    RowDefinition("origin", "TEXT DEFAULT 'squaredesk'"),
    RowDefinition(nullptr, nullptr), // NULL, NULL),
};
TableDefinition song_plays_table("song_plays", song_play_rows);


RowDefinition call_taught_on_rows[] =
{
    RowDefinition("dance_program", "TEXT"),
    RowDefinition("call_name", "TEXT"),
    RowDefinition("session_rowid", "INT REFERENCES session(rowid)"),
    RowDefinition("taught_on", "DATETIME DEFAULT CURRENT_TIMESTAMP"),
    RowDefinition(nullptr, nullptr), // NULL, NULL),
};
TableDefinition call_taught_on_table("call_taught_on", call_taught_on_rows);

RowDefinition tag_colors_rows[] =
{
    RowDefinition("tag", "TEXT PRIMARY KEY"),
    RowDefinition("background", "TEXT"),
    RowDefinition("foreground", "TEXT"),
    RowDefinition(nullptr, nullptr), // NULL, NULL),
};

TableDefinition tag_colors_table("tag_colors", tag_colors_rows);

IndexDefinition index_definitions[] = {
    IndexDefinition("songs_songname", "songs(songname)"),
    IndexDefinition("songs_name_idx","songs(name)"),
    IndexDefinition("session_name_idx", "sessions(name)", true),
    IndexDefinition("song_play_song_session_played_idx", "song_plays(song_rowid,session_rowid,played_on)"),
    IndexDefinition("call_taught_on_dance_program_call_name_session","call_taught_on(dance_program, call_name, session_rowid)")
};

// Markers ----------------
//  Any number of markers can be placed in a song, and the user can FF/REW to the next/previous one.
//  This makes playback of tapes, e.g. for C1, much simpler, because frequently we want to re-do the previous sequence, without
//    having to hunt for where that sequence began.
//  Markers can be created or deleted, but not moved or copied.
RowDefinition markers_rows[] =
{
    RowDefinition("song_rowid", "int references songs(rowid)"),
    RowDefinition("markerPos", "float"),  // 0.0 - 1.0 within a song, just like introPos/outroPos
    RowDefinition(nullptr, nullptr), // NULL, NULL),
};
TableDefinition markers_table("markers", markers_rows);

// Cuesheets ----------------
//  Per-cuesheet display settings (#1682).  Keyed by the cuesheet's pathname RELATIVE to the music
//    root dir (see removeRootDirs()), NOT by song, because:
//      - one cuesheet is frequently shared by several recordings of the same song, and the font
//          size the user picked should follow the cuesheet, not each individual recording
//      - a cuesheet can be displayed when there is no songs row at all (patter cuesheets, the
//          lyrics template, or a cuesheet chosen from the dropdown for a never-saved song)
//    Relative keying also means these settings survive a move of the musicRoot.
//  Rows only exist for cuesheets the user has actually customized; once EVERY setting in the row
//    is back to its default, the row is dropped (see deleteCuesheetRowIfAllDefault).
RowDefinition cuesheet_rows[] =
{
    RowDefinition("relative_path", "text PRIMARY KEY"),  // e.g. "/lyrics/BS 2623 - Besame Mucho.html"
    RowDefinition("fontSizeOffset", "int"),              // points, on top of the global zoom level; 0 = default
    RowDefinition("autoScroll", "int"),                  // per-cuesheet auto-scroll (#1724); NULL = follow the Preferences default, 0 = never, 1 = always
    RowDefinition(nullptr, nullptr), // NULL, NULL),
};
TableDefinition cuesheet_table("cuesheets", cuesheet_rows);

// Song durations ----------------
//  The Duration column (#1753).  Keyed by the song's pathname RELATIVE to the music root dir,
//    like the cuesheets table above, so these survive a move of the musicRoot.
//  This is a CACHE, not a setting: every value here can be recomputed from the audio file. It
//    exists because recomputing is expensive -- an MP3 with no Xing header has to be read in
//    full to have its frames counted -- and doing that once per launch is not acceptable.
//  NOT the songs.songLength column, which looks similar but is not a duration: it is written as
//    seekBar->setMaximum(int(FileLength)-1), so it is 1-2 seconds short of the real length, and
//    exportdialog.cpp multiplies intro/outro fractions by it.
//  mtimeMS and fileSize are what make the cache safe. If either has changed, the file on disk is
//    not the one we measured, and the row is ignored (and then overwritten).
RowDefinition song_duration_rows[] =
{
    RowDefinition("relative_path", "text PRIMARY KEY"),  // e.g. "/patter/RIV 842 - Bluegrass Swing.mp3"
    RowDefinition("durationMS", "int"),                  // the song's real length, in milliseconds
    RowDefinition("mtimeMS", "int"),                     // file's last-modified time, ms since epoch
    RowDefinition("fileSize", "int"),                    // file's size in bytes
    RowDefinition(nullptr, nullptr), // NULL, NULL),
};
TableDefinition song_duration_table("song_durations", song_duration_rows);

// Clubs, and the schedule rules that say when each meets (issue #1721) ----------------
//   Edited in Preferences > Clubs.  Nothing reads them yet: Sessions still decide Recent / Age.
RowDefinition club_rows[] =
{
    RowDefinition("name", "TEXT"),
    RowDefinition("color", "TEXT"),                       // "#rrggbb"
    RowDefinition("order_number", "INTEGER DEFAULT 0"),
    RowDefinition("deleted", "INTEGER DEFAULT 0"),
    RowDefinition("session_rowid", "INTEGER"),            // the session this club was seeded from, or NULL
    RowDefinition(nullptr, nullptr),
};
TableDefinition club_table("clubs", club_rows);

RowDefinition club_rule_rows[] =
{
    RowDefinition("club_rowid", "INTEGER REFERENCES clubs(rowid)"),
    RowDefinition("order_number", "INTEGER DEFAULT 0"),
    RowDefinition("kind", "INTEGER DEFAULT 0"),           // ClubRule::Kind
    RowDefinition("weekday", "INTEGER"),                  // 1 = Monday ... 7 = Sunday
    RowDefinition("nth", "INTEGER"),                      // Monthly only: 1..5, or -1 = last
    RowDefinition("start_minutes", "INTEGER"),
    RowDefinition("end_minutes", "INTEGER"),
    RowDefinition("since_date", "TEXT"),                  // "yyyy-MM-dd"
    RowDefinition("until_date", "TEXT"),                  // "yyyy-MM-dd", or NULL = no end
    RowDefinition("label", "TEXT"),
    RowDefinition(nullptr, nullptr),
};
TableDefinition club_rule_table("club_rules", club_rule_rows);

/*
"CREATE TABLE play_history (
 id int auto_increment primary key,
 song_rowid int REFERENCES songs(id),
 audience_id INT REFERENCES play_audiences(id)
 played_on TIMESTAMP,
    );
*/

SongSettings::SongSettings() :
    tagsBackgroundColorString(DEFAULTTAGSBACKGROUNDCOLOR),
    tagsForegroundColorString(DEFAULTTAGSFOREGROUNDCOLOR),
    databaseOpened(false),
    current_session_id(0), // NOTE: invalid current_session_id (this is supposed to be a row number in the sessions table)
    club_for_ages_id(kClubOther),
    seed_club_schedules(true),
    tagColorCacheSet(false)
{
}

void SongSettings::setDefaultTagColors( const QString &background, const QString & foreground)
{
    tagsBackgroundColorString = background;
    tagsForegroundColorString = foreground;
}

static const char *default_session_names[] =
{
    "Practice",
    "Monday",
    "Tuesday",
    "Wednesday",
    "Thursday",
    "Friday",
    "Saturday",
    "Sunday",
    nullptr
//    NULL
};

static const char database_type_name[] = "QSQLITE";
void SongSettings::openDatabase(const QString& path,
                                const QString& root_dir,
                                bool in_memory)
{
    closeDatabase();
    root_directories.clear();
    if (root_dir.length() > 0)
        root_directories.push_back(root_dir);

    m_db = QSqlDatabase::addDatabase(database_type_name);
    if (in_memory)
    {
        m_db.setDatabaseName(":memory:");
    }
    else
    {
        QDir dir(path);

        if (!dir.exists())
        {
            dir.mkpath(".");
        }
        m_db.setDatabaseName(path + "/SquareDesk.sqlite3");
    }

    if (!m_db.open())
    {
        qDebug() << "Error: database fail: " << path << ":" << m_db.lastError();
    }
    else
    {
        databaseOpened = true;
//        qDebug() << "Database: connection ok";
    }
    ensureSchema(&song_table);
    ensureSchema(&session_table);
    ensureSchema(&song_plays_table);
    ensureSchema(&call_taught_on_table);
    ensureSchema(&tag_colors_table);
    ensureSchema(&markers_table);
    ensureSchema(&cuesheet_table);
    ensureSchema(&song_duration_table);
    ensureSchema(&club_table);
    ensureSchema(&club_rule_table);

    for (size_t i = 0; i < sizeof(index_definitions) / sizeof(*index_definitions); ++i)
    {
        ensureIndex(&index_definitions[i]);
    }
    {
        bool sessions_available = false;
        {
            QSqlQuery q(m_db);
            q.prepare("SELECT rowid FROM sessions WHERE NOT deleted");
            exec("openDatabase", q);
            while (q.next())
            {
                sessions_available = true;
            }
        }
        if (!sessions_available)
        {
            QSqlQuery q(m_db);
            q.prepare("INSERT INTO sessions(name,order_number,day_of_week) "
                      " VALUES(:name, :order_number, :day_of_week)");
            for (int id = 0; default_session_names[id]; ++id)
            {
                q.bindValue(":name",default_session_names[id]);
                q.bindValue(":order_number", id);
                q.bindValue(":day_of_week", id);
                exec("openDatabase", q);
            }
        }
    }
    seedClubsFromSessionsIfNeeded();
    retireEmptyPracticeClub();
}

void SongSettings::setTagColors( const QHash<QString,QPair<QString,QString>> &colors)
{
    QHash<QString, QPair<QString,QString> > existingColors = getTagColors(false);
    
    tagColorCache = colors;
    tagColorCacheSet = true;
    {
        QSqlQuery q(m_db);
        q.prepare("BEGIN");
        exec("setTagColors BEGIN", q);
    }
    {
        QSqlQuery q(m_db);
        q.prepare("DELETE FROM tag_colors");
        exec("setTagColors DELETE", q);
    }
    
    {
        QSqlQuery q(m_db);
        q.prepare("INSERT INTO tag_colors(tag,background,foreground) VALUES (:tag,:background,:foreground)");
        for (auto color = colors.cbegin(); color != colors.cend(); ++color)
        {
            existingColors.remove(color.key());
                
            q.bindValue(":tag", color.key());
            q.bindValue(":background", color.value().first);
            q.bindValue(":foreground", color.value().second);
            exec("setTagColors INSERT", q);
        }
    }

    {
        QSqlQuery q(m_db);
        q.prepare("COMMIT");
        exec("setTagColors COMMIT", q);
    }

    {
        QHash<int, QString> updates;
        
        QSqlQuery q(m_db);
        q.prepare("SELECT rowid, tags FROM songs");
        exec("Tag cleanup", q);
        while (q.next())
        {
            int rowid = q.value(0).toInt();
            QString tagstr = q.value(1).toString();
            QStringList tags = tagstr.split(" ");
            bool changed(false);
            for (int i = 0; i < tags.size(); ++i)
            {
                QString tag = tags[i];
                if (existingColors.contains(tag))
                {
                    changed = true;
                    tags.removeAt(i);
                    --i;
                }
            }
            if (changed)
                updates[rowid] = tags.join(" ");
        }
        QSqlQuery qupdate(m_db);
        qupdate.prepare("UPDATE songs SET tags=:tags WHERE rowid=:rowid");
        for (auto update = updates.cbegin(); update != updates.cend(); ++update)
        {
            qupdate.bindValue(":tags", update.value());
            qupdate.bindValue(":rowid", update.key());
            exec("Tag cleanup update", qupdate);
        }
    }
}


void SongSettings::addTags(const QString &str)
{
    QStringList tags = str.split(" ");
    for (const auto& tag : tags)
    {
        if (tagCounts.contains(tag))
        {
            tagCounts[tag] = tagCounts[tag] + 1;
        }
        else
        {
            tagCounts[tag] = 1;
        }
          
    }
}
void SongSettings::removeTags(const QString &str)
{
    QStringList tags = str.split(" ");
    for (const auto& tag : tags)
    {
        if (tagCounts.contains(tag))
        {
            tagCounts[tag] = tagCounts[tag] - 1;
            if (tagCounts[tag] == 0)
                tagCounts.remove(tag);
        }
        else
        {
//            qDebug() << "Trying to remove nonexistent tag " << tag;
        }
    }
}


// #1782: bulk tag edits save one song at a time, and SQLite commits each loose UPDATE on its
//   own.  Bracketing them in one transaction takes 500 songs from ~100 ms to ~1 ms locally,
//   and matters more when the database lives in a cloud-synced music folder.
void SongSettings::beginBulkUpdate()
{
    if (databaseOpened)
        m_db.transaction();
}

void SongSettings::endBulkUpdate()
{
    if (databaseOpened)
        m_db.commit();
}

QPair<QString,QString> SongSettings::getColorForTag(const QString &tag)
{
    if (!tagColorCacheSet)
        getTagColors();
    if (tagColorCache.contains(tag))
        return tagColorCache[tag];
    return QPair<QString,QString>(tagsBackgroundColorString, tagsForegroundColorString);
}


QHash<QString,QPair<QString,QString>> SongSettings::getTagColors(bool loadCache)
{
    QHash<QString, QPair<QString,QString>> colors;
    QSqlQuery q(m_db);
    exec("getTagColors", q, "SELECT tag,background, foreground FROM tag_colors");
    while (q.next())
    {
        colors[q.value(0).toString()] = QPair<QString,QString>(q.value(1).toString(),q.value(2).toString());
    }

    for (auto tag = tagCounts.cbegin(); tag != tagCounts.cend(); ++tag)
    {
        if (tag.value() > 0 && !colors.contains(tag.key()))
        {
            if (tag.key().trimmed().length() > 0)
            {
                colors[tag.key()] = QPair<QString,QString>(tagsBackgroundColorString, tagsForegroundColorString);
            }
        }
    }

    // do this even if we aren't caching.
    if (colors.empty())
    {
        colors["irish"] = QPair<QString,QString>("#44dd44", "#004400");
        colors["xmas"]  = QPair<QString,QString>("#008800", "#ffaaaa");
        colors["teach"] = QPair<QString,QString>("#d9a6e3","#000000");
        colors["closer"] = QPair<QString,QString>("#0000ff","#ffffff");
        colors["Latin"] = QPair<QString,QString>("#099f9d","#bebf23");
        colors["HOT"] = QPair<QString,QString>("#ff0000","#000000");
        colors["Swing"] = QPair<QString,QString>("#ffdd00","#0000ff");
        colors["Bollywood"] = QPair<QString,QString>("#ff8b00","#000000");
        colors["halloween"] = QPair<QString,QString>("#ff8b00","#00ff00");
        colors["DUET"] = QPair<QString,QString>("#ae8eff","#781e19");

        colors["NEW"] = QPair<QString,QString>("#ffffff","#c64434"); // added to default set for Import and Organize

        for (const auto& color : colors)
        {
            tagCounts[color.first] = 1;
        }
        setTagColors(colors);
    }

    // NOTE: the NEW tag is now required, since it's used by Import and Organize.
    //    If the NEW tag is NOT there, then Import and Organize will silently fail to set the NEW tag
    //    So, let's make sure it is there...
    if (!colors.contains("NEW")) {
        colors["NEW"] = QPair<QString,QString>("#ffffff","#c64434");
        tagCounts["NEW"] = 1;
        setTagColors(colors);  // and remember them all
    }
    
    if (loadCache)
    {
        tagColorCache = colors;
        tagColorCacheSet = true;
    }
    
    return colors;
}


int SongSettings::getSongIDFromFilenameAlone(const QString &filename)
{
    int id = -1;

    {
        QSqlQuery q(m_db);
        q.prepare("SELECT rowid FROM songs WHERE filename=:filename");
        q.bindValue(":filename", filename);
        exec("getSongIDFromFilename",q);
        while (q.next())
        {
            id = q.value(0).toInt();
        }
    }
    return id;
}

int SongSettings::getSongIDFromFilename(const QString &filename, const QString &filenameWithPathNormalized)
{
    int id = getSongIDFromFilenameAlone(filenameWithPathNormalized);
    if (-1 == id)
    {
        // The fallback below matches on the bare filename and then RE-KEYS whatever row it finds.
        //   That is right for a song that moved inside the Music Directory, but an Apple Music
        //   track must not do it: Apple Music filenames are things like "01 Track.m4a" and collide
        //   constantly, so this would find some unrelated Music Directory song and drag its row
        //   over to an "applemusic:..." key, losing that song's settings to steal the wrong ones.
        //   An Apple Music track is identified by its persistentID or not at all (issue #1747).
        if (filenameWithPathNormalized.startsWith(kAppleMusicKeyPrefix))
        {
            return -1;
        }

        id = getSongIDFromFilenameAlone(filename);
        if (-1 != id)
        {
            QSqlQuery q(m_db);
            q.prepare("UPDATE songs SET filename=:newfilename, songname=:songname WHERE rowid=:id");
            q.bindValue(":newfilename", filenameWithPathNormalized);
            q.bindValue(":songname", filename);
            q.bindValue(":id", id);
            exec("updatingSongName", q);
        }
    }
    return id;
}

int SongSettings::getSessionIDFromName(const QString &name)
{
    int id = -1;
    {
        QSqlQuery q(m_db);
        q.prepare("SELECT rowid FROM sessions WHERE name=:name");
        q.bindValue(":name", name);
        exec("getSessionIDFromFilename",q);
        while (q.next())
        {
            id = q.value(0).toInt();
        }
    }
    return id;
}


// ---- Apple Music keying (issue #1747) --------------------------------------------------------
//
// A Music Directory song is keyed by its path relative to the music root.  That is stable because
//   the user owns that tree and SquareDesk is told when things move inside it.
//
// An Apple Music track is not.  Music.app renames the FILE when the Title is edited, and moves it
//   when the library is reorganized, so keying on the path means a single metadata edit orphans
//   the song's pitch, tempo, loop, intro/outro, tags and play history.  Music's own persistentID
//   survives all of that.  That is measured rather than assumed: renaming a track in Music.app
//   changed its title and its path and left the persistentID byte-identical.
//
// The key is spelled "applemusic:<16 hex digits>".  It cannot collide with a Music Directory key,
//   because removeRootDirs() always leaves those starting with "/", and no schema change is
//   needed because songs.filename is already a text PRIMARY KEY.
//
// Caveat worth knowing: persistentID is per-library, so rebuilding a Music library from scratch
//   reassigns the ids and orphans these rows.  That is no better and no worse than the path keying
//   it replaces (a rebuild moves the files too), which is why migrateAppleMusicKeys() is written
//   to be re-runnable rather than a one-shot.
//   (kAppleMusicKeyPrefix is defined near the top of this file, because
//    getSongIDFromFilename() above needs it too.)

void SongSettings::setAppleMusicPersistentIDs(const QHash<QString, QString> &idByAbsolutePath)
{
    appleMusicKeyByPath.clear();
    for (auto it = idByAbsolutePath.constBegin(); it != idByAbsolutePath.constEnd(); ++it)
    {
        if (!it.value().isEmpty())
        {
            appleMusicKeyByPath.insert(it.key(), kAppleMusicKeyPrefix + it.value());
        }
    }
}

QString SongSettings::songKeyFor(const QString &filenameWithPath)
{
    auto it = appleMusicKeyByPath.constFind(filenameWithPath);
    if (it != appleMusicKeyByPath.constEnd())
    {
        return it.value();
    }
    return removeRootDirs(filenameWithPath);   // a Music Directory song, or Apple Music sync is off
}

int SongSettings::migrateAppleMusicKeys()
{
    if (!databaseOpened || appleMusicKeyByPath.isEmpty())
    {
        return 0;
    }

    // One transaction: the first run after this ships touches every Apple Music track the user
    //   has ever played, and later runs are all no-ops but still cost one statement each.
    m_db.transaction();

    // The NOT EXISTS is what makes this safe to re-run AND safe against a collision: if a row is
    //   already sitting at the persistentID key, this leaves the path-keyed row alone rather than
    //   violating the primary key.  That can only happen if a row was created under the new key
    //   before the old one was migrated, in which case the new key's row is the current one.
    QSqlQuery q(m_db);
    q.prepare("UPDATE songs SET filename = :newkey"
              " WHERE filename = :oldpath"
              "   AND NOT EXISTS (SELECT 1 FROM songs WHERE filename = :newkey2)");

    int migrated = 0;
    for (auto it = appleMusicKeyByPath.constBegin(); it != appleMusicKeyByPath.constEnd(); ++it)
    {
        q.bindValue(":newkey",  it.value());
        q.bindValue(":oldpath", it.key());
        q.bindValue(":newkey2", it.value());
        exec("migrateAppleMusicKeys", q);
        migrated += qMax(0, q.numRowsAffected());
    }

    m_db.commit();

    return migrated;
}

QString SongSettings::primaryRootDir()
{
    return root_directories[0];
}

QString SongSettings::removeRootDirs(const QString &filenameWithPath)
{
    QString filenameWithPathNormalized(filenameWithPath);
    for (const auto& root_dir : root_directories)
    {
        if (filenameWithPath.startsWith(root_dir))
        {
            filenameWithPathNormalized.remove(0, root_dir.length());
            break;
        }
    }
    return filenameWithPathNormalized;
}

void SongSettings::closeDatabase()
{
    if (databaseOpened)
    {
        QString connection;
        connection = m_db.connectionName();
        m_db.close();
        m_db = QSqlDatabase();
        m_db.removeDatabase(connection);
    }
}


