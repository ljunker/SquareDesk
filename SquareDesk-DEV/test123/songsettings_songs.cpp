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

// SongSettings: per-song settings -- loading and saving them, song durations, markers,
//   and cuesheet font size and auto-scroll.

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

const float markerTolerance = 0.001;  // remember: this is a percentage of the song


SongSetting::SongSetting()
    :
#define SONGSETTING_ELEMENT(type,name) m_##name(), set_##name(false),
#include "songsetting_attributes.h"
#undef SONGSETTING_ELEMENT
    // handle the trailing comma problem.
    dummy(false)
{
    dummy = false;  // remove Mac OS X compiler warning (it doesn't realize that the initializer above DOES use dummy)
}

QDebug operator<<(QDebug dbg, const SongSetting &setting)
{
    QDebugStateSaver stateSaver(dbg);
    dbg.nospace() << "SongSetting(" <<
#define SONGSETTING_ELEMENT(type, name) "\n    " #name ": " << setting.m_##name << "," << setting.set_##name << ";" <<
#include "songsetting_attributes.h"
#undef SONGSETTING_ELEMENT
                     ")";
    return dbg;
}


void SongSettings::saveSettings(const QString &filenameWithPath,
                                const SongSetting &settings)
{
    QString filenameWithPathNormalized = songKeyFor(filenameWithPath);
    int id = getSongIDFromFilename(settings.getFilename(), filenameWithPathNormalized);

//    qDebug() << "saveSettings: id = " << id;

    QStringList fields;
    if (settings.isSetFilename()) { fields.append("songname" ); }
    if (settings.isSetPitch()) { fields.append("pitch" ); }
    if (settings.isSetTempo()) { fields.append("tempo" ); }
    if (settings.isSetTempoIsPercent()) { fields.append("tempoIsPercent" ); }
    if (settings.isSetIntroPos()) { fields.append("introPos" ); }
    if (settings.isSetOutroPos()) { fields.append("outroPos" ); }
    if (settings.isSetVolume()) { fields.append("volume" ); }
    if (settings.isSetSongname()) { fields.append("name" ); }
    if (settings.isSetCuesheetName()) { fields.append("last_cuesheet" ); }  // ADDED ********
    if (settings.isSetSongLength()) { fields.append("songLength" ); }
    if (settings.isSetIntroOutroIsTimeBased()) { fields.append("introOutroIsTimeBased" ); }
    if (settings.isSetTreble()) { fields.append("treble"); }
    if (settings.isSetBass()) { fields.append("bass"); }
    if (settings.isSetMidrange()) { fields.append("midrange"); }
    if (settings.isSetMix()) { fields.append("mix"); }
    if (settings.isSetLoop()) { fields.append("loop"); }
    if (settings.isSetTags()) { fields.append("tags"); }
//    if (settings.isSetReplayGain()) { fields.append("replayGain"); }

    // Adding a new per-song setting?  This is location 3 out of 6 to change.
    if (settings.isSetVSTsettings()) { fields.append("vstSettings"); }

//    qDebug() << "saveSettings: " << fields;

    QSqlQuery q(m_db);
    if (id == -1)
    {
        fields.append("filename");
        QString sql("INSERT INTO songs(");
        {
            bool first = true;
            for (const auto& s : fields)
            {
                if (!first) { sql += ","; }
                first = false;
                sql += s;
            }
        }
        sql += ") VALUES (";
        {
            bool first = true;
            for (const auto& s : fields)
            {
                if (!first) { sql += ","; }
                first = false;
                sql += ":" + s;
            }
        }
        sql += ")";
        q.prepare(sql);
    }
    else
    {
        QString sql("UPDATE songs SET ");
        {
            bool first = true;
            for (const auto& s : fields)
            {
                if (!first) { sql += ","; }
                first = false;
                sql += s + " = :" + s;
            }
        }
        sql += " WHERE rowid = :rowid";
        q.prepare(sql);
        q.bindValue(":rowid", id);
    }

    q.bindValue(":filename", filenameWithPathNormalized);
    q.bindValue(":songname", settings.getFilename() );
    q.bindValue(":pitch", settings.getPitch() );
    q.bindValue(":tempo", settings.getTempo() );
    q.bindValue(":tempoIsPercent", settings.getTempoIsPercent() );
    q.bindValue(":introPos", settings.getIntroPos() );
    q.bindValue(":outroPos", settings.getOutroPos() );
    q.bindValue(":volume", settings.getVolume() );

    QString revisedSongName = settings.getSongname();
    revisedSongName = revisedSongName.replace(QRegularExpression(" \\[L:.*\\]$"), ""); // for safety, remove the " [L: level]"
    // q.bindValue(":name", settings.getSongname() );
    q.bindValue(":name", revisedSongName ); // I don't think the :name is used anymore, but just being safe here.

    q.bindValue(":last_cuesheet", settings.getCuesheetName() );
    q.bindValue(":songLength", settings.getSongLength() );
    q.bindValue(":introOutroIsTimeBased", settings.getIntroOutroIsTimeBased() );
    q.bindValue(":treble", settings.getTreble());
    q.bindValue(":bass", settings.getBass());
    q.bindValue(":midrange", settings.getMidrange());
    q.bindValue(":mix", settings.getMix());
    q.bindValue(":loop", settings.getLoop());
    q.bindValue(":tags", settings.getTags());
//    q.bindValue(":replayGain", settings.getReplayGain());

    // Adding a new per-song setting?  This is location 4 out of 6 to change.
    q.bindValue(":vstSettings", settings.getVSTsettings());

    exec("saveSettings", q);
}


void setSongSettingFromSQLQuery(QSqlQuery &q, SongSetting &settings)
{
    if (!q.value(1).isNull()) { settings.setPitch(q.value(1).toInt()); };
    if (!q.value(2).isNull()) { settings.setTempo(q.value(2).toInt()); };
    if (!q.value(3).isNull()) { settings.setIntroPos(q.value(3).toFloat()); };
    if (!q.value(4).isNull()) { settings.setOutroPos(q.value(4).toFloat()); };
    if (!q.value(5).isNull()) { settings.setVolume(q.value(5).toInt()); };
    if (!q.value(6).isNull()) { settings.setCuesheetName(q.value(6).toString()); };
    if (!q.value(7).isNull()) { settings.setTempoIsPercent(q.value(7).toBool()); };
    if (!q.value(8).isNull()) { settings.setSongLength(q.value(8).toFloat()); };
    if (!q.value(9).isNull()) { settings.setIntroOutroIsTimeBased(q.value(9).toBool()); };

    if (!q.value(10).isNull()) { settings.setTreble(q.value(10).toInt()); }
    if (!q.value(11).isNull()) { settings.setBass(q.value(11).toInt()); }
    if (!q.value(12).isNull()) { settings.setMidrange(q.value(12).toInt()); }
    if (!q.value(13).isNull()) { settings.setMix(q.value(13).toInt()); }
    if (!q.value(14).isNull()) { settings.setLoop(q.value(14).toInt()); }
    if (!q.value(15).isNull()) { settings.setTags(q.value(15).toString()); }
//    if (!q.value(16).isNull()) { settings.setReplayGain(q.value(16).toFloat()); }

    // Adding a new per-song setting?  This is location 5 out of 6 to change.
    if (!q.value(16).isNull()) { settings.setVSTsettings(q.value(16).toString()); }
}

bool SongSettings::loadSettings(const QString &filenameWithPath,
                                SongSetting &settings)
{
//    QString baseSql = "SELECT filename, pitch, tempo, introPos, outroPos, volume, last_cuesheet,tempoIsPercent,songLength,introOutroIsTimeBased, treble, bass, midrange, mix, loop, tags, replayGain FROM songs WHERE ";
    // Adding a new per-song setting?  This is location 6 out of 6 to change.
    QString baseSql = "SELECT filename, pitch, tempo, introPos, outroPos, volume, last_cuesheet,tempoIsPercent,songLength,introOutroIsTimeBased, treble, bass, midrange, mix, loop, tags, VSTsettings FROM songs WHERE ";
    QString filenameWithPathNormalized = songKeyFor(filenameWithPath);

//    qDebug() << "********* DEBUG get/setSongMarkers **********";

//    QMap<float,int> markers;
//    qDebug() << "0. No Markers for: " << filenameWithPathNormalized << " are " << markers;

//    getSongMarkers(filenameWithPathNormalized, markers);
//    qDebug() << "1. Markers found for: " << filenameWithPathNormalized << " are " << markers;

//    markers.insert(0.6, 1);
//    markers.insert(0.26, 1); // note out of order
//    markers.insert(0.16, 1); // note out of order
//    qDebug() << "2. Markers after insertion for: " << filenameWithPathNormalized << " are " << markers;

//    setSongMarkers(filenameWithPathNormalized, markers);
//    qDebug() << "3. Markers after set for: " << filenameWithPathNormalized << " are " << markers;

//    getSongMarkers(filenameWithPathNormalized, markers);
//    qDebug() << "4. Updated Markers after get for: " << filenameWithPathNormalized << " are " << markers;

//    addMarker(0.4, markers);
//    addMarker(0.2, markers);
//    addMarker(0.3, markers);
//    qDebug() << "5. Markers after addMarkers: " << markers;

//    deleteNearbyMarker(0.4, markers);
//    qDebug() << "6. Markers after deleteNearbyMarker: " << markers;

//    deleteNearbyMarker(0.2005, markers);
//    qDebug() << "7. Markers after deleteNearbyMarker: " << markers;

//    qDebug() << "********* END DEBUG get/setSongMarkers **********";

    bool foundResults = false;
    {
        QSqlQuery q(m_db);
        q.prepare(baseSql + "filename=:filename");
        q.bindValue(":filename", filenameWithPathNormalized);
        exec("loadSettings", q);

        while (q.next())
        {
            foundResults = true;
            setSongSettingFromSQLQuery(q, settings);
        }
    }
    if (!foundResults && settings.isSetFilename())
    {
        QSqlQuery q(m_db);
        q.prepare(baseSql + " filename=:filename");
        q.bindValue(":filename", settings.getFilename());
        exec("loadSettings", q);

        while (q.next())
        {
            foundResults = true;
            setSongSettingFromSQLQuery(q, settings);
        }
    }
    if (!foundResults && settings.isSetSongname())
    {
        QSqlQuery q(m_db);
        q.prepare(baseSql + " name=:name");

        QString revisedSongName = settings.getSongname();
        revisedSongName = revisedSongName.replace(QRegularExpression(" \\[L:.*\\]$"), ""); // for safety, remove the " [L: level]"
        // q.bindValue(":name", settings.getSongname());
        q.bindValue(":name", revisedSongName);  // I don't think the :name is used anymore, but just being safe here.

        exec("loadSettings", q);
        while (q.next())
        {
            foundResults = true;
            setSongSettingFromSQLQuery(q, settings);
        }
    }
    if (foundResults && settings.isSetTags() && !settings.getTags().isNull())
    {
        addTags(settings.getTags());
    }
    return foundResults;
}

// Batch version of loadSettings(): loads the settings rows for ALL songs in one
// query, keyed by the songs.filename column (normally the path relative to the
// music root dir -- see removeRootDirs()). Used at startup by loadMusicList(),
// where one big SELECT is much faster than one SELECT per song (Issue #1669).
// Unlike loadSettings(), this does NOT call addTags() -- the caller already does.
void SongSettings::loadSettingsForAllSongs(QHash<QString, SongSetting> &settingsByFilename)
{
    // Adding a new per-song setting?  Update this SELECT along with the one in loadSettings()
    // (the column order here must stay in sync, for setSongSettingFromSQLQuery()).
    QSqlQuery q(m_db);
    q.prepare("SELECT filename, pitch, tempo, introPos, outroPos, volume, last_cuesheet,tempoIsPercent,songLength,introOutroIsTimeBased, treble, bass, midrange, mix, loop, tags, VSTsettings FROM songs");
    exec("loadSettingsForAllSongs", q);
    while (q.next())
    {
        SongSetting settings;
        setSongSettingFromSQLQuery(q, settings);
        settingsByFilename.insert(q.value(0).toString(), settings);
    }
}

// Every song duration we have already worked out (issue #1753), in one query.
//   The caller checks each row's mtimeMS/fileSize against the file on disk before trusting it.
void SongSettings::loadSongDurations(QHash<QString, SongDuration> &durationsByFilename)
{
    if (!databaseOpened) {
        return;
    }

    QSqlQuery q(m_db);
    q.prepare("SELECT relative_path, durationMS, mtimeMS, fileSize FROM song_durations");
    exec("loadSongDurations", q);
    while (q.next())
    {
        SongDuration duration;
        duration.durationMS = q.value(1).toLongLong();
        duration.mtimeMS    = q.value(2).toLongLong();
        duration.fileSize   = q.value(3).toLongLong();
        durationsByFilename.insert(q.value(0).toString(), duration);
    }
}

// Write back the durations we just measured.  One transaction, because SQLite commits every
//   loose INSERT on its own, and the first run of a big Music Directory writes ~1800 rows.
void SongSettings::saveSongDurations(const QHash<QString, SongDuration> &durationsByFilename)
{
    if (!databaseOpened || durationsByFilename.isEmpty()) {
        return;
    }

    m_db.transaction();

    QSqlQuery q(m_db);
    q.prepare("INSERT INTO song_durations(relative_path, durationMS, mtimeMS, fileSize)"
              " VALUES (:relative_path,:durationMS,:mtimeMS,:fileSize)"
              " ON CONFLICT(relative_path) DO UPDATE SET"
              " durationMS=:durationMS2, mtimeMS=:mtimeMS2, fileSize=:fileSize2");

    for (auto it = durationsByFilename.constBegin(); it != durationsByFilename.constEnd(); ++it)
    {
        q.bindValue(":relative_path", it.key());
        q.bindValue(":durationMS",  it.value().durationMS);
        q.bindValue(":mtimeMS",     it.value().mtimeMS);
        q.bindValue(":fileSize",    it.value().fileSize);
        q.bindValue(":durationMS2", it.value().durationMS);
        q.bindValue(":mtimeMS2",    it.value().mtimeMS);
        q.bindValue(":fileSize2",   it.value().fileSize);
        exec("saveSongDurations", q);
    }

    m_db.commit();
}

// MARKERS ---------------
// TODO: typedef the QMap to "markerSet"
void SongSettings::getSongMarkers(const QString &filename, QMap<float,int> &markers)
{
    markers.clear(); // clear out whatever was in the QMap before
    int song_rowid = getSongIDFromFilenameAlone(filename);

    QSqlQuery q(m_db);
    q.prepare("SELECT markerPos FROM markers WHERE song_rowid=:song_rowid");
    q.bindValue(":song_rowid", song_rowid);
    exec("getSongMarkers", q);

    while (q.next())
    {
        float markerPos = q.value(0).toFloat();
//        qDebug() << "MARKER for: " << filename << " = " << markerPos;

        if (markerPos >= 0.0 && markerPos <= 1.0) {  // a little bit of error checking, to prevent weird corruption
            // only allow getting of valid markerPositions
            markers[markerPos] = 0; // keys are automatically kept sorted, but values (0) are ignored
        }
    }
}

void SongSettings::setSongMarkers(const QString &filename, const QMap<float,int> &markers)
{
    int song_rowid = getSongIDFromFilenameAlone(filename);

    {
        // start transaction -------
        QSqlQuery q(m_db);
        q.prepare("BEGIN");
        exec("setSongMarkers BEGIN", q);
    }

    {
        // delete old markers for this song -------
        QSqlQuery q(m_db);
        q.prepare("DELETE FROM markers WHERE song_rowid=:song_rowid");
        q.bindValue(":song_rowid", song_rowid);
        exec("setSongMarkers DELETE", q);
    }

    {
        // insert new markers for this song --------
        QSqlQuery q(m_db);
        q.prepare("INSERT INTO markers(song_rowid, markerPos) VALUES (:song_rowid,:markerPos)");
        for (QMap<float, int>::const_iterator markerPosition = markers.cbegin(); markerPosition != markers.cend(); ++markerPosition)
        {
            if (markerPosition.key() >= 0.0 && markerPosition.key() <= 1.0) {  // a little bit of error checking, to prevent weird corruption
                // only allow storing of valid markerPositions into DB
                q.bindValue(":song_rowid", song_rowid);             // key is song's rowid
                q.bindValue(":markerPos", markerPosition.key());    // key in QMap is the markerPosition, QMap value is ignored
                exec("setSongMarkers INSERT", q);
            }
        }
    }

    {
        // end transaction --------
        QSqlQuery q(m_db);
        q.prepare("COMMIT");
        exec("setSongMarkers COMMIT", q);
    }
}

// add a marker position to a set of markers
void SongSettings::addMarker(const float markerPos, QMap<float,int> &markers)
{
    markers[markerPos] = 1;  // value is ignored
}
                                      // typical song = 5 min = 300 sec, so 0.001 * 300 = 0.3sec either side

// what is the exact marker position of the nearest marker to markerPos (within tolerance)
float SongSettings::getNearbyMarker(const float markerPos, QMap<float,int> &markers)
{
    for (QMap<float, int>::iterator markerPosition = markers.begin(); markerPosition != markers.end(); ++markerPosition)
    {
        if (abs(markerPos - markerPosition.key()) <= markerTolerance ) {
            return(markerPosition.key());
        }
    }
    return(-1.0);  // no nearby marker found
}

// delete a marker that is "close enough to" (within tolerance of) a marker in the set
//   This is so we can delete markers via the GUI, later on...
//   It also takes care of the tolerance problem with matching floats exactly.
//   Passing in exact values is fine, too -- it will do the Right Thing.
void SongSettings::deleteNearbyMarker(const float markerPos, QMap<float,int> &markers)
{
    // Idiom: https://stackoverflow.com/questions/11689465/how-to-remove-values-from-a-qmap
    for (QMap<float, int>::iterator markerPosition = markers.begin(); markerPosition != markers.end(); /* no increment here */)
    {
        if (abs(markerPos - markerPosition.key()) <= markerTolerance ) {
            // it's close enough, so get rid of this one.
            markerPosition = markers.erase(markerPosition); // erase this one, and point at next one
        } else {
            // this is not the droid you're looking for...
            ++markerPosition; // normal increment
        }
    }
}

// CUESHEETS ---------------
// Per-cuesheet display settings (#1682).  filenameWithPath is the ABSOLUTE pathname of the
//   cuesheet; it is normalized to a musicRoot-relative pathname here, so that callers don't
//   have to think about it (and so that these settings survive a move of the musicRoot).

// returns the persisted font size offset (in points, on top of the global zoom level) for a
//   cuesheet, or 0 if this cuesheet has never been customized
int SongSettings::getCuesheetFontOffset(const QString &filenameWithPath)
{
    if (filenameWithPath.isEmpty() || !databaseOpened) {
        return 0;  // no cuesheet is loaded (or no DB yet), so no offset
    }

    QSqlQuery q(m_db);
    q.prepare("SELECT fontSizeOffset FROM cuesheets WHERE relative_path=:relative_path");
    q.bindValue(":relative_path", removeRootDirs(filenameWithPath));
    exec("getCuesheetFontOffset", q);

    if (q.next())
    {
        return q.value(0).toInt();
    }
    return 0;  // no row for this cuesheet yet
}

void SongSettings::setCuesheetFontOffset(const QString &filenameWithPath, int offset)
{
    if (filenameWithPath.isEmpty() || !databaseOpened) {
        return;  // no cuesheet is loaded (or no DB yet), so there's nothing to remember it against
    }

    QSqlQuery q(m_db);
    if (offset == 0)
    {
        // back to the default.  NOTE: we can't just delete the row here, because it may still be
        //   carrying this cuesheet's auto-scroll override (#1724); only drop it if EVERYTHING is
        //   back to default.
        q.prepare("UPDATE cuesheets SET fontSizeOffset=0 WHERE relative_path=:relative_path");
        q.bindValue(":relative_path", removeRootDirs(filenameWithPath));
        exec("setCuesheetFontOffset ZERO", q);
        deleteCuesheetRowIfAllDefault(removeRootDirs(filenameWithPath));
        return;
    }

    // NOTE: a real UPSERT here (rather than INSERT OR REPLACE), so that any per-cuesheet columns
    //   added to this table later aren't silently wiped when only the font size is being written.
    q.prepare("INSERT INTO cuesheets(relative_path, fontSizeOffset) VALUES (:relative_path,:fontSizeOffset)"
              " ON CONFLICT(relative_path) DO UPDATE SET fontSizeOffset=:fontSizeOffset2");
    q.bindValue(":relative_path", removeRootDirs(filenameWithPath));
    q.bindValue(":fontSizeOffset", offset);
    q.bindValue(":fontSizeOffset2", offset);
    exec("setCuesheetFontOffset UPSERT", q);
}

// returns this cuesheet's auto-scroll override: -1 = follow the global default from Preferences
//   (the common case -- most cuesheets are never overridden), 0 = never, 1 = always
int SongSettings::getCuesheetAutoScroll(const QString &filenameWithPath)
{
    if (filenameWithPath.isEmpty() || !databaseOpened) {
        return -1;  // no cuesheet is loaded (or no DB yet), so follow the default
    }

    QSqlQuery q(m_db);
    q.prepare("SELECT autoScroll FROM cuesheets WHERE relative_path=:relative_path");
    q.bindValue(":relative_path", removeRootDirs(filenameWithPath));
    exec("getCuesheetAutoScroll", q);

    if (q.next() && !q.value(0).isNull())
    {
        return q.value(0).toInt();
    }
    return -1;  // no row for this cuesheet yet, or the column is NULL: follow the default
}

void SongSettings::setCuesheetAutoScroll(const QString &filenameWithPath, int state)
{
    if (filenameWithPath.isEmpty() || !databaseOpened) {
        return;  // no cuesheet is loaded (or no DB yet), so there's nothing to remember it against
    }

    QSqlQuery q(m_db);
    if (state < 0)
    {
        // back to following the default.  As above, the row might still be carrying a font size
        //   offset, so NULL the column out and only then consider dropping the row.
        q.prepare("UPDATE cuesheets SET autoScroll=NULL WHERE relative_path=:relative_path");
        q.bindValue(":relative_path", removeRootDirs(filenameWithPath));
        exec("setCuesheetAutoScroll NULL", q);
        deleteCuesheetRowIfAllDefault(removeRootDirs(filenameWithPath));
        return;
    }

    // NOTE: a real UPSERT here (rather than INSERT OR REPLACE), so that this cuesheet's font size
    //   offset isn't silently wiped when only the auto-scroll state is being written.
    q.prepare("INSERT INTO cuesheets(relative_path, autoScroll) VALUES (:relative_path,:autoScroll)"
              " ON CONFLICT(relative_path) DO UPDATE SET autoScroll=:autoScroll2");
    q.bindValue(":relative_path", removeRootDirs(filenameWithPath));
    q.bindValue(":autoScroll", state);
    q.bindValue(":autoScroll2", state);
    exec("setCuesheetAutoScroll UPSERT", q);
}

// A cuesheets row is pure user customization, so it should not linger once the user has put
//   everything back the way it was.  Every per-cuesheet setting has to be checked together --
//   deleting on just the one being written would silently discard the others (#1682, #1724).
void SongSettings::deleteCuesheetRowIfAllDefault(const QString &relativePath)
{
    if (relativePath.isEmpty() || !databaseOpened) {
        return;
    }

    QSqlQuery q(m_db);
    q.prepare("DELETE FROM cuesheets WHERE relative_path=:relative_path"
              " AND IFNULL(fontSizeOffset,0)=0 AND autoScroll IS NULL");
    q.bindValue(":relative_path", relativePath);
    exec("deleteCuesheetRowIfAllDefault", q);
}
