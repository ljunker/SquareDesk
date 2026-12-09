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

// MainWindow: the Levels column -- which level each song's cuesheets are at, and
//   the song levels cache that keeps that cheap.

// Disable warning, see: https://github.com/llvm/llvm-project/issues/48757
#include "songlistmodel.h"
#include "mytablewidget.h"
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Welaborated-enum-base"
#include "mainwindow.h"
#include "playlistlevelsdelegate.h"
#pragma clang diagnostic pop

#include "ui_mainwindow.h"
#include "mainwindow_internal.h"
#include "mainwindow_cuesheets_internal.h"
#include "utility.h"
#include <QCryptographicHash>
#include <QSaveFile>
#include <algorithm>  // for random_shuffle
#include <atomic>
#include <functional>
#include <thread>
#include <vector>
#include <utility>


// ============================================================================
// SONG LEVELS CACHE (Issue #1669)
//
// computeSongLevels() is the single most expensive step of a music rescan
// (several seconds on a large library), but its output is a pure function of
// two inputs: the song filenames (pathStack) and the leveled-cuesheet entries
// (pathStackCuesheets, whose entries already carry the detected level name).
// Since the music directory rarely changes, we persist songLevelsByPath to a
// key/value cache file, tagged with a fingerprint (hash) of those two inputs.
// At startup, if the fingerprint still matches, we load the map from the cache
// file (milliseconds) instead of recomputing it (seconds). Any change to the
// music library or to a cuesheet's level line changes the fingerprint, so a
// stale cache can never be used -- worst case is a full recompute, which then
// rewrites the cache.

static const char *kSongLevelsCacheVersion = "3"; // bump if the cache file format or the level-matching algorithm changes,
                                                 //   or to force every existing cache to be discarded on upgrade
                                                 // 3: same format and algorithm as 2, bumped only to guarantee that no
                                                 //   cache written by a 1.1.12 build survives the upgrade unexamined,
                                                 //   since we could not confirm which cache caused the hang (Issue #1685)

QString MainWindow::songLevelsCacheFilename() {
    return musicRootPath + "/.squaredesk/cache/songLevels.cache";
}

// Hash of everything the computed song levels depend on. Entries are sorted
// first, so that filesystem iteration order doesn't matter, and the music
// directory prefix is stripped, so that (like the relative paths stored in the
// cache file itself) the fingerprint survives the music directory being
// moved/renamed (e.g. local vs iCloud).
QString MainWindow::songLevelsCacheFingerprint() {
    QStringList entries;
    entries.reserve(pathStack->size() + pathStackCuesheets->size());
    entries << *pathStack << *pathStackCuesheets;
    entries.sort();

    QCryptographicHash hash(QCryptographicHash::Sha1);
    hash.addData(QByteArrayView(kSongLevelsCacheVersion));
    for (QString e : entries) {
        e.replace(musicRootPath, "");
        hash.addData(e.toUtf8());
        hash.addData(QByteArrayView("\n"));
    }
    return QString(hash.result().toHex());
}

// Loads songLevelsByPath from the cache file, iff the file exists and its
// fingerprint matches the current pathStack/pathStackCuesheets contents.
// Returns true if the cache was valid and loaded.
bool MainWindow::loadSongLevelsCacheIfValid() {
    QFile file(songLevelsCacheFilename());
    if (!file.open(QIODevice::ReadOnly | QIODevice::Text)) {
        return false; // no cache yet
    }

    QTextStream in(&file);
    if (in.readLine() != QString("fingerprint=") + songLevelsCacheFingerprint()) {
        return false; // music library or cuesheet levels changed since the cache was written
    }

    songLevelsByPath.clear();
    while (!in.atEnd()) {
        // "<pathRelativeToMusicDir>\t<levels>" -- split at the LAST tab, since
        // the levels string never contains one but a pathname theoretically could
        QString line = in.readLine();
        int tabIndex = line.lastIndexOf('\t');
        if (tabIndex <= 0) {
            continue;
        }
        songLevelsByPath.insert(musicRootPath + line.left(tabIndex), line.mid(tabIndex + 1));
    }
    return true;
}

// Writes songLevelsByPath (plus the fingerprint of the inputs it was computed
// from) to the cache file, creating <musicDir>/.squaredesk/cache if needed.
void MainWindow::saveSongLevelsCache() {
    QDir().mkpath(musicRootPath + "/.squaredesk/cache");

    // QSaveFile, not QFile: written to a temp file and atomically renamed into place by
    //   commit(), so a crash part way through can never leave a half-written songLevels.cache
    //   behind for the next startup to read. (Issue #1685)
    QSaveFile file(songLevelsCacheFilename());
    if (!file.open(QIODevice::WriteOnly | QIODevice::Text)) {
        return; // not writable -- no cache, but no harm either (we'll just recompute next time)
    }

    QTextStream out(&file);
    out << "fingerprint=" << songLevelsCacheFingerprint() << "\n";
    for (auto it = songLevelsByPath.constBegin(); it != songLevelsByPath.constEnd(); ++it) {
        // Paths are stored relative to the music directory (e.g. "/singing/SSR 416 - Perhaps.mp3"),
        // so the cache survives the music directory being moved/renamed. Songs that live OUTSIDE
        // the music directory (Apple Music songs, present only if levels were computed after Apple
        // Music loaded) can't be stored relative, so they are skipped -- worst case, those few rows
        // just show no level letters when that cache is loaded.
        if (!it.key().startsWith(musicRootPath + "/")) {
            continue;
        }
        out << QStringView(it.key()).mid(musicRootPath.length()) << "\t" << it.value() << "\n";
    }

    out.flush();    // push the QTextStream's buffer into the QSaveFile...
    file.commit();  // ...then atomically rename the temp file into place (Issue #1685)
}

// Computes songLevelsByPath: for every song that has at least one matching cuesheet
// with a detected dance level, maps its origPath to a string containing some subset
// of "MPAC" (in that fixed order), one character per supported level category.
// Only cuesheets with a detected level are considered (a small subset of all
// cuesheets), and each is fuzzy-matched against every song using the same
// MP3FilenameVsCuesheetnameScore() scoring used elsewhere to decide cuesheet/song
// matches (see cuesheetMatchesSong()), so this stays consistent with what
// "available cuesheets for this song" means throughout the rest of the app.
// Results are cached on disk across runs (see loadSongLevelsCacheIfValid() above).
void MainWindow::computeSongLevels() {
    if (loadSongLevelsCacheIfValid()) {
        return; // music library unchanged since last run -- skip the expensive matching pass
    }

    songLevelsByPath.clear();

    QList<LeveledCuesheet> leveledCuesheets;

    for (const QString &s : *pathStackCuesheets) {
        QStringList parts = s.split("#!#");
        if (parts.size() < 3 || parts[2].isEmpty()) {
            continue;
        }
        QChar category = levelNameToCategory(parts[2]);
        if (category.isNull()) {
            continue;
        }
        leveledCuesheets.append(makeLeveledCuesheet(parts[0], parts[1], category));
    }

    if (leveledCuesheets.isEmpty()) {
        saveSongLevelsCache(); // cache the (empty) result, so the next startup skips even the cuesheet parse above
        return;
    }

    for (const QString &s : *pathStack) {
        QStringList parts = s.split("#!#");
        if (parts.size() < 2) {
            continue;
        }
        SongMatchInfo song = makeSongMatchInfo(parts[1]);

        QString levelsFound; // chars accumulate in no fixed order, since leveledCuesheets has no fixed order
        for (const auto &lc : leveledCuesheets) {
            if (levelsFound.contains(lc.category)) {
                continue; // already found this category for this song
            }
            if (cuesheetMatchesSong(song, lc)) {
                levelsFound.append(lc.category);
            }
            if (levelsFound.length() == 5) {
                break; // found all 5 categories, no need to keep checking
            }
        }

        if (!levelsFound.isEmpty()) {
            songLevelsByPath.insert(song.origPath, orderCategories(levelsFound));
        }
    }

    saveSongLevelsCache();
}

// Updates the Levels column cell text in songTable and all 3 playlist tables
// from the already-computed songLevelsByPath, without doing a full table reload.
// Used when the user toggles the Levels column on for the first time in a session
// (computeSongLevels() runs lazily at that point, rather than at every startup).
void MainWindow::refreshLevelsColumnDisplay() {
    for (int row = 0; row < ui->songTable->rowCount(); row++) {
        QTableWidgetItem *pathItem = ui->songTable->item(row, kPathCol);
        QTableWidgetItem *levelsItem = ui->songTable->item(row, kLevelsCol);
        if (pathItem && levelsItem) {
            QString origPath = pathItem->data(Qt::UserRole).toString();
            levelsItem->setText(songLevelsByPath.value(origPath, ""));
        }
    }

    MyTableWidget *playlistTables[3] = { ui->playlist1Table, ui->playlist2Table, ui->playlist3Table };
    for (MyTableWidget *table : playlistTables) {
        for (int row = 0; row < table->rowCount(); row++) {
            QTableWidgetItem *pathItem = table->item(row, COLUMN_PATH);
            QTableWidgetItem *levelsItem = table->item(row, COLUMN_LEVELS);
            if (pathItem && levelsItem) {
                levelsItem->setText(songLevelsByPath.value(pathItem->text(), ""));
            }
        }
        updatePlaylistCurrentLevels(table); // the Levels strings may have changed, so the highlighted letter might have, too (issue #1803)
    }
}

// ============================================================================
// CURRENT CUESHEET LEVEL in the palette slots (Issue #1803)
//
// A palette slot's Levels cell says which levels have a cuesheet for that song ("SMP"), but not
// which one will load when the song is double-clicked.  These functions work that out, the same
// way loadCuesheets() + loadSettingsForSong() do, and stash its level letter in the Levels item
// for PlaylistLevelsDelegate to paint in the singing call color:
//   1. the song's preferred cuesheet, if it is one of the song's matching cuesheets, else
//   2. the song's best-scoring matching cuesheet (ties broken by name, as CompareCuesheetWithRanking does).
// If the cuesheet that will load has no recognized level, no letter is highlighted.

// The song's preferred cuesheet, or "" if there is none.  For the song that is loaded right now,
//   that's whatever the cuesheet dropdown has selected, because that's what saveCurrentSongSettings()
//   will store before anything else is loaded -- so picking a different cuesheet updates the
//   highlight right away.  It mirrors saveCurrentSongSettings(): a cuesheet peeked from the next
//   song, or one picked automatically by a ?call search, is not this song's preference.
QString MainWindow::preferredCuesheetForSong(const QString &songPath, const QHash<QString, SongSetting> *settingsCache) {
    if (!currentMP3filenameWithPath.isEmpty() && !lyricsForDifferentSong && !cuesheetIsPeekedFromNextSong &&
        songSettings.songKeyFor(songPath) == songSettings.songKeyFor(currentMP3filenameWithPath)) {
        int index = ui->comboBoxCuesheetSelector->currentIndex();
        QString selected = (index >= 0) ? ui->comboBoxCuesheetSelector->itemData(index).toString() : QString();
        if (!selected.isEmpty() && selected != cuesheetSearchAutoSelectedCuesheet) {
            return selected;
        }
    }

    SongSetting settings;
    if (settingsCache != nullptr) {
        settings = settingsCache->value(songSettings.songKeyFor(songPath));
    } else if (!songSettings.loadSettings(songPath, settings)) {
        return QString();
    }
    return settings.isSetCuesheetName() ? settings.getCuesheetName() : QString();
}

// Level category ('S', 'M', 'P', 'A' or 'C') of the cuesheet that will load for this song, or a
//   null QChar if none will, or if it has no recognized level.  allCuesheets is every cuesheet
//   (leveled or not -- an unleveled one can still be the one that loads), from pathStackCuesheets.
QChar MainWindow::currentCuesheetCategoryForSong(const QString &songPath, const QList<LeveledCuesheet> &allCuesheets,
                                                 const QHash<QString, SongSetting> *settingsCache) {
    SongMatchInfo song = makeSongMatchInfo(songPath);
    QString preferred = preferredCuesheetForSong(songPath, settingsCache);

    if (!preferred.isEmpty() && compareCuesheetPathNamesRelative(preferred, songPath)) {
        return QChar(); // the preference is the lyrics embedded in the song file itself, which have no level
    }

    const LeveledCuesheet *best = nullptr;
    int bestScore = 0;
    for (const auto &cuesheet : allCuesheets) {
        if (!cuesheetCouldMatchSong(song, cuesheet)) {
            continue;
        }
        int score = MP3FilenameVsCuesheetnameScore(song.completeBaseName, cuesheet.completeBaseName);
        if (score <= 0) {
            continue;
        }
        if (!preferred.isEmpty() && compareCuesheetPathNamesRelative(cuesheet.absoluteFilePath, preferred)) {
            return cuesheet.category; // the preferred cuesheet is a match, so it's the one that loads
        }
        if (best == nullptr || score > bestScore ||
            (score == bestScore && cuesheet.completeBaseName < best->completeBaseName)) {
            best = &cuesheet;
            bestScore = score;
        }
    }
    return (best != nullptr) ? best->category : QChar();
}

// Sets (or clears) the highlighted letter in the Levels column of every row of a palette slot, or
//   of just the rows for onlySongPath, if that's given.  Rows with an empty Levels string cost
//   nothing, so when the Levels column has never been turned on this session, this is free.
void MainWindow::updatePlaylistCurrentLevels(QTableWidget *table, const QString &onlySongPath,
                                             const QHash<QString, SongSetting> *settingsCache) {
    if (table == nullptr) {
        return;
    }

    QString onlySongKey = onlySongPath.isEmpty() ? QString() : songSettings.songKeyFor(onlySongPath);
    QColor highlightColor(singingColorString);

    QList<LeveledCuesheet> allCuesheets; // built on first use, at most once per call
    bool allCuesheetsBuilt = false;

    for (int row = 0; row < table->rowCount(); row++) {
        QTableWidgetItem *pathItem = table->item(row, COLUMN_PATH);
        QTableWidgetItem *levelsItem = table->item(row, COLUMN_LEVELS);
        if (pathItem == nullptr || levelsItem == nullptr) {
            continue;
        }
        QString songPath = pathItem->text();
        if (!onlySongKey.isEmpty() && songSettings.songKeyFor(songPath) != onlySongKey) {
            continue;
        }

        QChar current;
        if (!levelsItem->text().isEmpty() && !isPlaylistMarker(songPath)) {
            if (!allCuesheetsBuilt) {
                allCuesheets.reserve(pathStackCuesheets->size());
                for (const QString &s : *pathStackCuesheets) {
                    QStringList parts = s.split("#!#");
                    if (parts.size() < 2) {
                        continue;
                    }
                    QChar category = (parts.size() >= 3) ? levelNameToCategory(parts[2]) : QChar();
                    allCuesheets.append(makeLeveledCuesheet(parts[0], parts[1], category));
                }
                allCuesheetsBuilt = true;
            }
            current = currentCuesheetCategoryForSong(songPath, allCuesheets, settingsCache);
        }

        if (current.isNull() || !levelsItem->text().contains(current)) {
            levelsItem->setData(PLAYLIST_CURRENTLEVEL_ROLE, QVariant());
            levelsItem->setData(PLAYLIST_CURRENTLEVEL_COLOR_ROLE, QVariant());
        } else {
            levelsItem->setData(PLAYLIST_CURRENTLEVEL_ROLE, QString(current));
            levelsItem->setData(PLAYLIST_CURRENTLEVEL_COLOR_ROLE, highlightColor);
        }
    }
}

// All 3 palette slots, for the rows of just one song if onlySongPath is given (issue #1803)
void MainWindow::updateAllPlaylistCurrentLevels(const QString &onlySongPath) {
    updatePlaylistCurrentLevels(ui->playlist1Table, onlySongPath);
    updatePlaylistCurrentLevels(ui->playlist2Table, onlySongPath);
    updatePlaylistCurrentLevels(ui->playlist3Table, onlySongPath);
}

// Re-detects the level for a single cuesheet that was just saved (new or edited), and
// updates its entry in pathStackCuesheets (or appends one, if this is a brand new
// cuesheet created via Save As or New from Template). Then incrementally updates the
// Levels strings of just the songs that this one cuesheet can affect (see
// updateSongLevelsForOneCuesheet()), rather than recomputing all song levels from
// scratch (which takes several seconds on a large library).
void MainWindow::updateCuesheetLevelInPathStack(const QString &absoluteFilePath) {
    QString levelName = detectCuesheetLevel(absoluteFilePath);

    for (int i = 0; i < pathStackCuesheets->size(); i++) {
        QStringList parts = (*pathStackCuesheets)[i].split("#!#");
        if (parts.size() >= 2 && parts[1] == absoluteFilePath) {
            QString oldLevelName = parts.size() >= 3 ? parts[2] : QString();
            (*pathStackCuesheets)[i] = parts[0] + "#!#" + absoluteFilePath + "#!#" + levelName;
            updateSongLevelsForOneCuesheet(absoluteFilePath, parts[0], oldLevelName, levelName);
            if (oldLevelName != levelName) {
                // The pathStack cache's Q record still carries the OLD level, and Tier 1 will
                // NOT notice this edit (the cuesheet was rewritten in place, so no directory
                // listing changed), so nothing would ever rewrite that record -- the new level
                // would silently revert on the next launch. Re-save the cache now. (Issue #1703)
                savePathStackCache();
                if (songLevelsComputed) {
                    saveSongLevelsCache(); // pathStackCuesheets entry changed, so re-save under the new fingerprint
                }
                // The Levels strings can stay the same (e.g. "SM") while the level of the cuesheet
                //   that loads changes, so the highlighted letter needs its own refresh (issue #1803)
                updateAllPlaylistCurrentLevels();
            }
            return;
        }
    }

    // not found -- this is a brand new cuesheet, so add it
    QFileInfo fi(absoluteFilePath);
    QStringList section = fi.path().split("/");
    QString type = section[section.length() - 1]; // must be the last item in the path
    pathStackCuesheets->append(type + "#!#" + absoluteFilePath + "#!#" + levelName);

    updateSongLevelsForOneCuesheet(absoluteFilePath, type, QString(), levelName);

    // A brand new cuesheet DOES change its directory's listing, so Tier 1 would eventually
    // catch this and force a full rescan. Saving the cache now (with the new file already in
    // both the pathStack and the fingerprints) keeps the two in sync, so that rescan never
    // has to happen. (Issue #1703)
    savePathStackCache();
    if (songLevelsComputed) {
        saveSongLevelsCache(); // pathStackCuesheets gained an entry, so re-save under the new fingerprint
    }

    updateAllPlaylistCurrentLevels(); // a brand new cuesheet may now be the best match for some song (issue #1803)
}

// Incrementally updates songLevelsByPath (and the visible Levels columns) after a
// single cuesheet's level changed from oldLevelName to newLevelName. A single
// cuesheet save can only change the Levels strings of the songs that fuzzy-match
// that one cuesheet, so this matches just that cuesheet against every song -- O(S)
// scorer calls -- instead of the full computeSongLevels() pass over every
// song x every leveled cuesheet, which takes several seconds on a large library.
// For each matched song: the new category is added, and the old category is removed
// only if no OTHER cuesheet of that same category still matches the song (checked
// against just the cuesheets in that one category). The just-saved cuesheet's own
// pathStackCuesheets entry already carries the new level, so it is excluded from
// that removal check by file path.
void MainWindow::updateSongLevelsForOneCuesheet(const QString &absoluteFilePath, const QString &type,
                                                const QString &oldLevelName, const QString &newLevelName) {
    if (!songLevelsComputed) {
        return; // Levels column has never been used this session, nothing to update
    }

    QChar oldCategory = levelNameToCategory(oldLevelName);
    QChar newCategory = levelNameToCategory(newLevelName);
    if (oldCategory == newCategory) {
        return; // includes both-null (e.g. Save As of a cuesheet with no L: line) and same-category renames (e.g. "Plus26" -> "Plus")
    }

    LeveledCuesheet savedCuesheet = makeLeveledCuesheet(type, absoluteFilePath, newCategory);

    // The other cuesheets in the OLD category, needed to decide whether a matched
    // song keeps that category via some other cuesheet.
    QList<LeveledCuesheet> oldCategoryCuesheets;
    if (!oldCategory.isNull()) {
        for (const QString &s : *pathStackCuesheets) {
            QStringList parts = s.split("#!#");
            if (parts.size() < 3 || parts[2].isEmpty() || parts[1] == absoluteFilePath) {
                continue;
            }
            if (levelNameToCategory(parts[2]) == oldCategory) {
                oldCategoryCuesheets.append(makeLeveledCuesheet(parts[0], parts[1], oldCategory));
            }
        }
    }

    bool anyChanged = false;
    for (const QString &s : *pathStack) {
        QStringList parts = s.split("#!#");
        if (parts.size() < 2) {
            continue;
        }
        SongMatchInfo song = makeSongMatchInfo(parts[1]);
        if (!cuesheetMatchesSong(song, savedCuesheet)) {
            continue;
        }

        QString oldLevels = songLevelsByPath.value(song.origPath, "");
        QString newLevels = oldLevels;

        if (!newCategory.isNull() && !newLevels.contains(newCategory)) {
            newLevels = orderCategories(newLevels + newCategory);
        }

        if (!oldCategory.isNull() && newLevels.contains(oldCategory)) {
            bool stillHasOldCategory = false;
            for (const auto &lc : oldCategoryCuesheets) {
                if (cuesheetMatchesSong(song, lc)) {
                    stillHasOldCategory = true;
                    break;
                }
            }
            if (!stillHasOldCategory) {
                newLevels.remove(oldCategory);
            }
        }

        if (newLevels != oldLevels) {
            if (newLevels.isEmpty()) {
                songLevelsByPath.remove(song.origPath);
            } else {
                songLevelsByPath.insert(song.origPath, newLevels);
            }
            anyChanged = true;
        }
    }

    if (anyChanged) {
        refreshLevelsColumnDisplay(); // updates songTable and all 3 palette slot tables (no I/O; scoring only for leveled palette rows)
    }
}
