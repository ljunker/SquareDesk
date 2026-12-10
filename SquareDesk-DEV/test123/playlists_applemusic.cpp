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

// MainWindow, playlists: reading the Apple Music library and its playlists, and
//   the local playlist files.

// Disable warning, see: https://github.com/llvm/llvm-project/issues/48757
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Welaborated-enum-base"
#include "mainwindow.h"
#pragma clang diagnostic pop

#include "ui_mainwindow.h"
#include "mainwindow_internal.h"
#include "utility.h"
#include "playlist_constants.h"
#include "mainwindow_applemusic.h"
#include "applemusicfilter.h"
#include <algorithm>
#include <functional>
#include <utility>
#include <QElapsedTimer>



#ifdef NEWAPPLEMUSICINTEGRATION
// getAppleMusicInfo(): start the Apple Music playlists and per-path lookups from nothing
void MainWindow::clearAppleMusicImportState()
{
    pathStackApplePlaylists->clear();
    pathStackNewApplePlaylists->clear();
    allAppleMusicPlaylists.clear();
    allAppleMusicPlaylistNames.clear();
    allAppleMusicSmartPlaylistNames.clear();
    appleMusicTitleByPath.clear();
    appleMusicTypeByPath.clear();
    appleMusicTypeReasonByPath.clear();
    appleMusicLabelByPath.clear();
    appleMusicLabelReasonByPath.clear();
    appleMusicPersistentIDByPath.clear();
    appleMusicMetaByPath.clear();
    appleMusicAllTracks.clear();
}

// getAppleMusicInfo(): one playlist membership of one track, for the Apple Music playlists, the
//   per-path lookups (title, metadata, Label, Type and why), and the treeWidget's pathStack.
//   Smart and static Apple Music playlists are imported identically.
void MainWindow::addAppleMusicPlaylistEntry(const PlaylistTrack &t, const QString &absolutePath,
                                            const AppleMusicTrackMeta &meta, const QString &songType,
                                            QHash<QString, int> &nextItemNumber,
                                            const AppleMusicFilter &appleMusicFilter)
{
    // APPLE PLAYLIST ENTRY looks like:    "Type$!$currentItemNumber$!$Title#!#AbsolutePath"
    //   and goes into:                     allAppleMusicPlaylists.append(entryString);
    //   and the playlistName goes into:    pathStackApplePlaylists->append(playlistName);
    QString hierPlaylistName  = t.playlistName.c_str();
    QStringList playlistParts = hierPlaylistName.split("/");
    QString playlistName      = playlistParts.last();

    // Zero-pad to a fixed 3 digits, e.g. "001", "099", "100".  This is the same convention
    //   that local SquareDesk playlists use (see updateTreeWidget()), and
    //   dedupePlaylistEntriesByPath() compares these as strings, so a fixed width is what
    //   keeps them in numeric order.  (The # column itself sorts on the number; issue #1799.)
    //   The old scheme padded to 2 digits and prefixed a '!' at 100+, which sorted the
    //   100+ items BEFORE the rest ('!' is 0x21, '0' is 0x30) and showed up in the Type
    //   column as "Hello !100" (issue #1740).
    int curItemNumInt = ++nextItemNumber[hierPlaylistName];
    QString currentItemNumber = (curItemNumInt < 10 ? "0" : "");
    currentItemNumber        += (curItemNumInt < 100 ? "0" : "");
    currentItemNumber        += QString::number(curItemNumInt);

    QString title             = t.title.c_str();
    QString absPath           = absolutePath;

    QString playlistEntryString = playlistName + "$!$" + currentItemNumber + "$!$" + title + "#!#" + absPath;

    allAppleMusicPlaylistNames.append(playlistName);
    pathStackApplePlaylists->append(playlistEntryString);

    QStringList strList;
    strList << hierPlaylistName << title << absPath;
    allAppleMusicPlaylists.append(strList); // needed to load Apple Music playlist into a slot
    appleMusicTitleByPath.insert(absPath, title); // so any table row can recover the real title
    appleMusicMetaByPath.insert(absPath, meta);   // ...and the metadata for its extra columns

    // The Label its metadata says it is, for someone who keeps "HH-1234" in Album rather
    //   than in the filename.  Nothing is inserted when no Label field has been chosen, or
    //   when this track's copy of that field is empty -- in both cases the song table
    //   parses the filename instead, exactly as it does for a Music Directory song
    //   (issue #1747).
    const AppleMusicLabel trackLabel = appleMusicFilter.labelOf(meta);
    if (!trackLabel.isEmpty()) {
        appleMusicLabelByPath.insert(absPath, trackLabel);

        // Why that Label, for the tooltip on the Label cell -- the same courtesy the Type
        //   cell gets, and the thing that makes a surprising Label self-diagnosing.
        appleMusicLabelReasonByPath.insert(
            absPath,
            QString("Apple Music: %1 = \"%2\"")
                .arg(appleMusicFieldDisplay(appleMusicFilter.labelFieldKey))
                .arg(appleMusicFieldValue(meta, appleMusicFilter.labelFieldKey).trimmed()));
    }
    if (!songType.isEmpty()) {
        appleMusicTypeByPath.insert(absPath, songType); // ...and the Type its metadata says it is

        // Why that Type, for the tooltip on the Type cell -- there is otherwise no way
        //   to see why a track came out the Type it did.
        const QString fieldValue = appleMusicFieldValue(meta, appleMusicFilter.typeFieldKey);
        appleMusicTypeReasonByPath.insert(
            absPath,
            QString("Apple Music: %1 = \"%2\", so Type is %3")
                .arg(appleMusicFieldDisplay(appleMusicFilter.typeFieldKey))
                .arg(fieldValue.trimmed().isEmpty() ? QString("(empty)") : fieldValue)
                .arg(songType));
    }

    // ------------------------------------------------------
    // The pathStack behind the treeWidget's "Apple Music" section (issue #1751).

    // NOTE: playlistName is NOT hierarchical, hierPlaylistName is hierarchical
    // Item should look like: "SquareDeskPlaylistName%!%pitch,tempo,currentPlaylistLineNumber#!#FullPathname"
    // The playlist name goes in PLAIN, with no Apple symbol in front of it.  It used to
    //   carry one, back when these entries lived in pathStackPlaylists alongside the local
    //   playlists and needed something to tell the two apart in a shared namespace.  They
    //   have their own top-level treeWidget item and their own pathStack now, so there is
    //   nothing left for the marker to disambiguate -- and it has to go, because the tree
    //   shows these names verbatim and the Apple symbol belongs on the "Apple Music" item
    //   alone (issue #1751).  Anything downstream that needs to know a track came from
    //   Apple Music asks appleMusicTitleByPath, which is keyed by path and doesn't care
    //   what the playlist is called.
    QString newPlaylistItem = hierPlaylistName + "%!%" + "0" + "," + QString::number(t.beatsPerMinute) + "," + currentItemNumber + "#!#" + absPath;
    // qDebug() << "newItem:" << newPlaylistItem;
    pathStackNewApplePlaylists->append(newPlaylistItem);

    // Remember which ones are smart, so the treeWidget can explain in a tooltip that
    //   their contents are maintained by Music and can change between resyncs.
    if (t.playlistType == "smart") {
        allAppleMusicSmartPlaylistNames.insert(hierPlaylistName);
    }
}

// getAppleMusicInfo(): tell the database how to key the Apple Music tracks, and re-key old rows
void MainWindow::migrateAppleMusicSongKeys()
{
    songSettings.setAppleMusicPersistentIDs(appleMusicPersistentIDByPath);
    int migrated = songSettings.migrateAppleMusicKeys();
    if (migrated > 0) {
        qDebug() << "getAppleMusicInfo: re-keyed" << migrated
                 << "Apple Music song row(s) from pathname to persistentID";
    }
}

// getAppleMusicInfo(): fold Music.app's own lastPlayedDate into song_plays (issue #1745)
void MainWindow::importAppleMusicLastPlayedDates()
{
    QHash<QString, QString> lastPlayedByPath;
    for (auto it = appleMusicMetaByPath.constBegin(); it != appleMusicMetaByPath.constEnd(); ++it) {
        const std::string &lastPlayed = it.value().lastPlayedDate;
        if (!lastPlayed.empty()) {
            lastPlayedByPath.insert(it.key(), QString::fromStdString(lastPlayed));
        }
    }
    if (!lastPlayedByPath.isEmpty()) {
        int inserted = songSettings.importExternalPlays(lastPlayedByPath, "applemusic");
        if (inserted > 0) {
            qDebug() << "getAppleMusicInfo: imported" << inserted << "Apple Music play(s) into song_plays";
        }
    }
}

#ifdef DEBUGAPPLEMUSICIMPORT
// getAppleMusicInfo(): DIAGNOSTIC: say what was dropped from each playlist, and why (issue #1740)
void MainWindow::reportAppleMusicImportDrops(const std::vector<PlaylistTrack> &tracks,
                                             const QHash<QString, bool> &fileExists,
                                             const AppleMusicFilter &appleMusicFilter, bool applyFilter)
{
    struct Counts { int imported = 0; int missing = 0; int unsupported = 0; int filtered = 0; };
    QMap<QString, Counts> counts; // QMap, so the report comes out sorted by playlist name

    for (const PlaylistTrack &t : tracks) {
        QString absolutePath = t.absolutePath.c_str();
        Counts &c = counts[QString::fromStdString(t.playlistName)];
        const AppleMusicTrackMeta meta = appleMusicMetaOf(t);
        if (!appleMusicIsPlayableFormat(absolutePath)) {
            c.unsupported++;                            // .m4p (DRM), .aiff, video, ...
        } else if (!fileExists.value(absolutePath, false)) {
            c.missing++;                                // not downloaded, moved, or deleted
        } else if ((applyFilter && !appleMusicFilter.passes(meta))
                   || (appleMusicFilter.typeComesFromMetadata()
                       && appleMusicFilter.typeOf(meta).isEmpty())) {
            c.filtered++;                               // not square dance music, per Preferences
        } else {
            c.imported++;
        }
    }

    int totalImported = 0;
    int totalSkipped  = 0;
    for (auto it = counts.constBegin(); it != counts.constEnd(); ++it) {
        const Counts &c = it.value();
        totalImported += c.imported;
        totalSkipped  += c.missing + c.unsupported + c.filtered;

        if (c.missing == 0 && c.unsupported == 0 && c.filtered == 0) {
            continue; // nothing was dropped here, so don't say anything about it
        }

        QString why;
        if (c.missing > 0) {
            why += QString(", %1 skipped (file not found)").arg(c.missing);
        }
        if (c.unsupported > 0) {
            why += QString(", %1 skipped (DRM or unsupported format)").arg(c.unsupported);
        }
        if (c.filtered > 0) {
            why += QString(", %1 skipped (not square dance music, per Preferences)").arg(c.filtered);
        }
        qDebug().noquote() << QString("Apple Music: \"%1\" - %2 imported%3").arg(it.key()).arg(c.imported).arg(why);
    }

    qDebug().noquote() << QString("Apple Music: %1 playlists, %2 songs imported, %3 skipped")
                              .arg(counts.size()).arg(totalImported).arg(totalSkipped);
}
#endif

void MainWindow::getAppleMusicInfo() {
    // This is the new integration with Apple Music (much faster, more powerful)
    // qDebug() << "getAppleMusicInfo =============";

    QElapsedTimer importTimer;   // for the one-line summary at the end (issue #1784)
    importTimer.start();

    std::string error;
    const std::vector<PlaylistTrack> tracks = readAllPlaylists(error); // get all the info
    const qint64 readMS = importTimer.elapsed();

    if (!error.empty()) {
        qDebug() << "Error in readAllPlaylists: " << error << "\n";
    }
    appleMusicImportError = QString::fromStdString(error);

    // qDebug() << tracks.size() << " tracks found.";

    // start PLAYLISTS from nothing -----------------
    clearAppleMusicImportState();
    appleMusicAllTracks.reserve(tracks.size());
    QSet<QString> inAllTracks;          // absolute paths already in appleMusicAllTracks (issue #1784)

    // qDebug() << "type,name,itemnumber,title,artist,title,genre,BPM,rating,year,grouping,work,modifiedDate";
    // int trackCount = 0;
    // Apple Music playlists can contain files that SquareDesk cannot play (.aiff, .m4p, video, ...).
    //   Those are dropped here, BEFORE item numbers are handed out, so that the numbers SquareDesk
    //   shows are contiguous.  Numbering them first and filtering later left gaps in the Type
    //   column, e.g. "Hello 001, 002, 003, 005" (issue #1740).
    QHash<QString, int> nextItemNumber; // hierarchical playlist name -> next number to hand out
    QHash<QString, bool> fileExists;    // absolute path -> does it exist (a song can be in many playlists)

    // The user's square dance filter and Type mapping from Preferences > Apple Music.  This is
    //   the same class the Preferences dialog runs for its live preview, so what was previewed
    //   there is what gets imported here (issue #1740, item 6).
    AppleMusicFilter appleMusicFilter;
    appleMusicFilter.loadFrom(prefsManager);

    // Every track readAllPlaylists() returns is, by definition, inside a playlist.  So when the
    //   user has turned "Apply these rules to tracks inside playlists too" OFF, playlist
    //   membership wins outright and the rules don't gate anything here.
    const bool applyFilter = appleMusicFilter.filterEnabled && appleMusicFilter.appliesInsidePlaylists;

    for (const PlaylistTrack &t : tracks) {

        // NOTE: Apple's own built-in playlists (Library, Music, Purchased, Recently Added, ...) are
        //   already filtered out by readAllPlaylists(), which tests distinguishedKind/isPrimary
        //   rather than matching on English playlist names (issue #1740).

        QString absolutePath = t.absolutePath.c_str();

        if (!appleMusicIsPlayableFormat(absolutePath)) {
            continue; // SquareDesk can't play it, so don't number it and don't show it
        }

        // Apple Music lists tracks whose file isn't on this Mac: an iCloud track that was never
        //   downloaded, or one whose file was moved or deleted out from under it.  Those used to
        //   appear in the song table and then fail with "ERROR: File does not exist" on
        //   double-click, so drop them here too, before numbering (issue #1740).
        auto exists = fileExists.constFind(absolutePath);
        if (exists == fileExists.constEnd()) {
            exists = fileExists.insert(absolutePath, QFileInfo::exists(absolutePath));
        }
        if (!exists.value()) {
            continue;
        }

        // Music's own id for this track, which is what the songs table keys it on (issue #1747).
        //   Recorded BEFORE the square dance filter below, so that the key map -- and therefore
        //   migrateAppleMusicKeys() -- covers every track SquareDesk could see, not just the ones
        //   the filter admits today.  A user who tightens their filter should not strand the
        //   settings of the songs it now excludes.
        if (!t.persistentID.empty()) {
            appleMusicPersistentIDByPath.insert(absolutePath, QString::fromStdString(t.persistentID));
        }

        // Is this square dance music at all, and if so what Type is it?  Both questions are
        //   answered BEFORE the item number is handed out below, for the same reason the two
        //   checks above are: numbering first and filtering later leaves visible gaps in the
        //   # column, e.g. 1, 2, 3, 5 (issue #1740, #1799).
        const AppleMusicTrackMeta meta = appleMusicMetaOf(t);

        // Every playable, present song, once, BEFORE the filter -- this is the list the
        //   Preferences > Apple Music preview filters, so it doesn't have to read Apple Music
        //   again itself (issue #1784).
        if (!inAllTracks.contains(absolutePath)) {
            inAllTracks.insert(absolutePath);
            appleMusicAllTracks.push_back(meta);
        }

        if (applyFilter && !appleMusicFilter.passes(meta)) {
            continue; // not square dance music, by the user's own rules
        }

        // The Type mapping only has an opinion when the user has actually chosen a metadata
        //   field to read it from.  With no field chosen, Apple Music tracks keep the Type
        //   column and the color they have always had, so turning Apple Music sync on doesn't
        //   silently relabel anybody's song table.
        QString songType;
        if (appleMusicFilter.typeComesFromMetadata()) {
            songType = appleMusicFilter.typeOf(meta);
            if (songType.isEmpty()) {
                continue; // its Type maps to "Don't import"
            }
        }

        // trackCount++;
        // qDebug() << t.playlistType
        //          << "," << t.playlistName
        //          << "," << t.itemNumber
        //          << "," << t.title
        //          << "," << t.artist
        //          << "," << t.genre
        //          << "," << t.beatsPerMinute
        //          << "," << t.rating
        //          << "," << t.year
        //          << "," << t.grouping
        //          << "," << t.work
        //          << "," << t.modifiedDate;
        // if (trackCount > 10) {
        //     trackCount = 0;
        //     // break;  // FIX: only show the first 10 lines for now
        // }

        // Smart and static Apple Music playlists are imported identically.  ITLibrary resolves a
        //   smart playlist's rules for us and hands back the resulting track list, so from here
        //   down there is nothing to tell them apart (issue #1740).  Both are read-only, because
        //   ITLibrary has no write API.
        addAppleMusicPlaylistEntry(t, absolutePath, meta, songType, nextItemNumber, appleMusicFilter);
    }

    allAppleMusicPlaylistNames.sort(Qt::CaseInsensitive);   // Sort (case INsensitive)
    allAppleMusicPlaylistNames.removeDuplicates();          // Remove duplicates

    // ---- Tell the database how to key these tracks, then move any rows that are still keyed by
    //   an absolute path over to their persistentID (issue #1747).  Both happen here, before
    //   anything below reads or writes a song row, so that the plays imported further down land
    //   on the new keys rather than creating a second row under the old ones.
    migrateAppleMusicSongKeys();

    // ---- Fold Music.app's own lastPlayedDate into song_plays, so a track last played in Music
    //   rather than in SquareDesk still gets a sensible Age and Recent (issue #1745).  Those two
    //   columns need no changes for this: getSongAges() takes max(played_on) per song, and Recent
    //   is derived from Age.  The imported plays carry session_rowid = NULL, because a Music play
    //   belongs to no session, which means they show up only under "Show All Song Ages" and never
    //   make a song look played in a session where it wasn't.
    //
    //   appleMusicMetaByPath is keyed by path, so a track in five playlists is considered once.
    //   importExternalPlays() de-dupes against what's already recorded and runs in one
    //   transaction, so resyncing repeatedly costs one no-op query per track and inserts nothing.
    importAppleMusicLastPlayedDates();

    // qDebug() << "allAppleMusicPlaylistNames =========\n" << allAppleMusicPlaylistNames;
    // qDebug() << "allAppleMusicPlaylists =============\n" << allAppleMusicPlaylists;

    appleMusicImportCurrent = true;   // findMusic() can keep this until something invalidates it (issue #1784)

    // One line per import, so an "Apple Music is slow" report comes with numbers.  The read is
    //   almost all ITLibrary resolving each song's file location, ~0.1-0.3ms apiece, and is paid
    //   in full by every read, because nothing carries over from one ITLibrary to the next
    //   (issue #1784).
    qDebug().noquote() << QString("getAppleMusicInfo: %1 playlist memberships, %2 playable songs, %3 rows imported;"
                                  " read %4 ms, total %5 ms")
                              .arg(tracks.size()).arg(appleMusicAllTracks.size())
                              .arg(pathStackNewApplePlaylists->size())
                              .arg(readMS).arg(importTimer.elapsed());

    // ---- DIAGNOSTIC: say what was dropped from each playlist, and why (issue #1740).  Songs
    //   vanish silently otherwise, and "is that really all of them?" is not a question the UI can
    //   answer.  OFF by default, so it can't spam the log file: uncomment DEBUGAPPLEMUSICIMPORT in
    //   globaldefines.h to turn it on.  Deliberately self-contained, recomputing the same three
    //   outcomes rather than counting inside the import loop above, so switching it on or off
    //   never touches the import; fileExists is still warm, so it costs no extra filesystem calls.
    //   Only playlists that actually lost something are listed.
#ifdef DEBUGAPPLEMUSICIMPORT
    reportAppleMusicImportDrops(tracks, fileExists, appleMusicFilter, applyFilter);
#endif
}
#endif

#ifdef OLDAPPLEMUSICPLAYLISTS
void MainWindow::getAppleMusicPlaylists() {
    // qDebug() << "getAppleMusicPlaylists ==================";

    pathStackApplePlaylists->clear(); // start from nothing
    allAppleMusicPlaylists.clear();

    QFile applescriptfile(":/applescript/getAppleMusicPlaylists.txt");

    if (!applescriptfile.open(QIODevice::ReadOnly | QIODevice::Text)) {
        // Handle error, e.g., return an empty string or throw an exception
        qDebug() << "Could not find getAppleMusicPlaylists.txt file in resources";
        return;
    }

    QTextStream in(&applescriptfile);
    QString aScript = in.readAll();
    applescriptfile.close();

    // qDebug() << aScript;

    // RUN IT -----------------
    QString osascript = "/usr/bin/osascript";
    QStringList processArguments;
    processArguments << "-l" << "AppleScript";

    QProcess p;
    p.start(osascript, processArguments);
    p.write(aScript.toUtf8());
    p.closeWriteChannel();
    p.waitForReadyRead(-1);
    QByteArray result = p.readAll();
    QString resultAsString(result); // <-- RESULT IS HERE

    // qDebug() << "the result of the script is --------\n" << resultAsString;

    // qDebug() << "in nicer format --------";
    QStringList s = resultAsString.split("\r"); // split into lines

    QString currentPlaylistName = "";
    int currentItemNumber = 1;

    for (int i = 1; i < s.size(); ++i) { // skip the header line, process lines one at a time
        // qDebug() << "--------";
        QStringList sl = parseCSV(s[i]);
        if (sl.size() != 3) continue;  // removes empty Apple Music playlists
        // qDebug() << "LINE: " << qUtf8Printable(s[i]);
        // qDebug() << "RESULT:" << parseCSV(s[i]);

        QString playlistName = sl[0];

        if (playlistName != currentPlaylistName) {
            currentPlaylistName = playlistName;
            currentItemNumber = 1;
        }

        QString shortTitle = sl[1];
        QString pathName = sl[2];
        allAppleMusicPlaylistNames.append(playlistName);

        // append an entry to the pathStack for Apple Music playlist items, that looks like
        //   "Christmas$!$currentItemNumber$!$Use This Title#!#/Users/mpogue/foo/bar/baz/Use This Title.mp3"
        //   => "Type$!$currentItemNumber$!$Title#!#AbsolutePath"
        QString AppleMusicPathStackEntry(playlistName); // type == AppleMusicPlaylistName, e.g. "Christmas"
        AppleMusicPathStackEntry += "$!$";
        if (currentItemNumber >= 100) {
            AppleMusicPathStackEntry += "!"; // 3-digit numbers look like "foo !100" (Yes, this is a kludge for now)
        }
        if (currentItemNumber < 10) {
            AppleMusicPathStackEntry += "0"; // numbers < 100 look like 2 digit with leading zero, "foo 03"
        }
        AppleMusicPathStackEntry += QString::number(currentItemNumber++);
        AppleMusicPathStackEntry += "$!$";
        AppleMusicPathStackEntry += shortTitle; // title to use for the title column
        AppleMusicPathStackEntry += "#!#";
        AppleMusicPathStackEntry += pathName; // full path to audio file
        // qDebug() << "Appending: " << AppleMusicPathStackEntry;
        pathStackApplePlaylists->append(AppleMusicPathStackEntry);

        allAppleMusicPlaylists.append(sl); // FIX: is this still needed?
    }

    allAppleMusicPlaylistNames.removeDuplicates();          // Remove duplicates
    allAppleMusicPlaylistNames.sort(Qt::CaseInsensitive);   // Sort (case INsensitive)

    // qDebug() << "allAppleMusicPlaylistNames" << allAppleMusicPlaylistNames;
    // qDebug() << "allAppleMusicPlaylists" << allAppleMusicPlaylists;

    p.waitForFinished();
}
#endif

void MainWindow::getLocalPlaylists() {
    // qDebug() << "getLocalPlaylists ==================";
}

QString MainWindow::makeCanonicalRelativePath(QString s) {
    // input:  "/patter/Hello Test Backwards - AAA 102.mp3"
    // output: "/patter/AAA 102 - Hello Test Backwards.mp3"
    //
    // input:  "/patter/AAA 102 - Hello Test Canonical.mp3"
    // output: "/patter/AAA 102 - Hello Test Canonical.mp3"

    // qDebug() << "makeCanonicalRelativePath:" << s;

    QStringList sl1 = s.split("/");
    int lastItem = sl1.count() - 1;

    QFileInfo fi1(sl1[lastItem]);
    QString name = fi1.completeBaseName();
    QString suffix = fi1.suffix();

    // Use the shared filename parser (same one used by songTable and playlist CSV reload),
    //   so that all paths agree on how e.g. "Shivers - NB-334NM.mp3" is parsed (issue #1665)
    QString label, labelnum, labelnum_extra, title, shortTitle;
    if (breakFilenameIntoParts(name, label, labelnum, labelnum_extra, title, shortTitle)
        && label != "" && title != "") {
        QString labelPart = label;
        if (labelnum != "") {
            labelPart += " " + labelnum;
        }
        labelPart += labelnum_extra;
        sl1[lastItem] = labelPart.simplified() + " - " + title.simplified() + (suffix == "" ? "" : "." + suffix);
        return sl1.join("/");
    }

    // If no match, just consider the whole thing as title
    return s;
}

// Apple Music files are not named after their titles on disk (e.g. "10 Five Foot Two Eyes of
//   Blue.m4a"), so deriving a title from the filename picks up the track number and whatever else
//   is in the filename.  Look up the title Apple Music has for the file instead, and hand it back
//   as a fake relative path, because setTitleField() uses the last path component as the title.
//   Returns "" when this isn't a file we got from Apple Music (issue #1740).
QString MainWindow::appleMusicTitleAsRelativePath(const QString &absPath) {
    auto it = appleMusicTitleByPath.constFind(absPath);
    if (it == appleMusicTitleByPath.constEnd()) {
        return "";
    }
    QString appleTitle = it.value();
    appleTitle.replace("/", QChar(APPLE_MUSIC_SLASH_UNICODE)); // '/' is a path separator in setTitleField (issue #1778)
    return "/xtras/" + appleTitle;
}
