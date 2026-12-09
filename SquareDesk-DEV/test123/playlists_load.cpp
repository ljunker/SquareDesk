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

// MainWindow, playlists: loading a playlist, track filter, Apple Music playlist or
//   template into a palette slot, and double-clicking a playlist entry.

// Disable warning, see: https://github.com/llvm/llvm-project/issues/48757
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Welaborated-enum-base"
#include "mainwindow.h"
#pragma clang diagnostic pop

#include "ui_mainwindow.h"
#include "mainwindow_internal.h"
#include "utility.h"
#include "songlistmodel.h"
#include "tablenumberitem.h"
#include "playlist_constants.h"
#include <algorithm>
#include <functional>
#include <utility>

#include "palettetablebulkupdate.h"



// ============================================================================================================
// updates the songCount as it goes (1 return value via reference)
// returns false if the user cancelled (because the slot held an unsaved Untitled playlist), true otherwise
bool MainWindow::loadPlaylistFromFileToPaletteSlot(QString PlaylistFileName, int slotNumber, int &songCount) {

    // qDebug() << "===== loadPlaylistFromFileToPaletteSlot: " << PlaylistFileName << slotNumber << songCount;

    // NOTE: Slot number is 0 to 2
    // --------
    // PlaylistFileName could be either a playlist relPath
    //  e.g. "/Users/mpogue/Library/CloudStorage/Box-Box/__squareDanceMusic_Box/playlists/Jokers/2018/Jokers_2018.02.14.csv"
    // OR it could be a FAKE Track filter specifier path
    //  e.g. "/Users/mpogue/Library/CloudStorage/Box-Box/__squareDanceMusic_Box/Tracks/vocals.csv"
    // OR it could be a FAKE Apple Music playlist specifier
    //  e.g. "/Users/mpogue/Library/CloudStorage/Box-Box/__squareDanceMusic_Box/Apple Music/Mike's playlist.csv" // FAKE APPLE MUSIC

    if (slotModified[slotNumber]) {
        if (relPathInSlot[slotNumber] == "") {
            // It's an unsaved Untitled playlist -- ask the user whether to save it before we overwrite the slot.
            //   This is the ONLY place we still ask: an Untitled playlist is autosaved and restored at app
            //   start, so quitting can't lose it, but loading something else on top of it really does throw
            //   it away, and there's no undo for that (issue #1688).
            if (!maybeSavePlaylist(slotNumber)) {
                songCount = 0;
                return false; // user cancelled, so don't load anything
            }
        } else {
            // if the current resident of the slot has been modified, and the playlistSlotWatcherTimer
            //   hasn't gone off yet, and so that playlist hasn't been saved yet, save it now, before we
            //   overwrite the slot.
            saveSlotNow(slotNumber);
        }
    }

    QString relativePath = PlaylistFileName;
    relativePath.replace(musicRootPath, "");

    // Dispatcher logic
    if (relativePath.startsWith("/Tracks") || relativePath.startsWith("Tracks")) {
        loadTrackFilterToSlot(PlaylistFileName, relativePath, slotNumber, songCount);
    }
    else if (relativePath.startsWith(APPLE_MUSIC_PATH_PREFIX)) {
        loadAppleMusicPlaylistToSlot(PlaylistFileName, relativePath, slotNumber, songCount);
    }
    else {
        loadRegularPlaylistToSlot(PlaylistFileName, relativePath, slotNumber, songCount);
    }

    adjustFontSizes(); // restore user's font size for the newly-built title labels (issue #1630)

    return true;
}

// ============================================================================================================
// Handler for Track filters (e.g., from /Tracks directory)
void MainWindow::loadTrackFilterToSlot(QString PlaylistFileName, QString relativePath, int slotNumber, int &songCount) {
    relativePath.replace("/Tracks/", "").replace("Tracks/", "").replace(CSV_FILE_EXTENSION, "");

    QString rPath = QString(TRACKS_PATH_PREFIX) + relativePath;

    // ALLOW ONLY ONE COPY OF A TRACK FILTER LOADED IN THE SLOT PALETTE AT A TIME ------
    clearDuplicateSlots(rPath);

    // Set up table widget and label based on slot number
    auto [theTableWidget, theLabel] = getSlotWidgets(slotNumber);
    
    setLastPlaylistLoaded(slotNumber, "tracks/" + relativePath);

    theTableWidget->hide();
    theTableWidget->setSortingEnabled(false);
    theTableWidget->setRowCount(0); // delete all the rows in the slot

    // Row heights get recomputed once, when this goes out of scope at the end of the function,
    //   rather than once per item we touch below.  See palettetablebulkupdate.h (issue #1695).
    PaletteTableBulkUpdate bulk(theTableWidget);

    // The only way to get here is to RIGHT-CLICK on a Tracks/filterName in the TreeWidget.
    // In that case, the songTable has already been loaded with the filtered rows.
    // We just need to transfer them up to the playlist.

    static QRegularExpression title_tags_remover("(\\&nbsp\\;)*\\<\\/?span( .*?)?>");
    static QRegularExpression spanPrefixRemover("<span style=\"color:.*\">(.*)</span>", QRegularExpression::InvertedGreedinessOption);

    // One SELECT for every song, instead of one per row inside setTitleField() (issue #1695)
    QHash<QString, SongSetting> settingsCache;
    songSettings.loadSettingsForAllSongs(settingsCache);

    // Pre-size the table to the most rows we could possibly need, and trim after the loop, so
    //   we don't grow it one row at a time.  (issue #1695)
    theTableWidget->setRowCount(ui->songTable->rowCount());

    songCount = 0;
    bool currentlyUnderMarker = false;  // Track if we're in a section under a marker (issue #1547)
    for (int i = 0; i < ui->songTable->rowCount(); i++) {
        if (true || !ui->songTable->isRowHidden(i)) {

            // make sure this song has the "type" that we're looking for...
            QString pathToMP3 = ui->songTable->item(i,kPathCol)->data(Qt::UserRole).toString();
            QString p1 = pathToMP3;
            p1 = p1.replace(musicRootPath + "/", "");

            QString typeOfFile = p1.split("/").first();

            if (typeOfFile != relativePath) {
                continue; // skip this one, if the type is not what we want
            }

            // type IS what we want, so add it to the playlist slot -----
            QString label = ui->songTable->item(i, kLabelCol)->text();
            QString shortTitle = dynamic_cast<QLabel*>(ui->songTable->cellWidget(i, kTitleCol))->text();
            QString coloredTitle = shortTitle; // title with coloring AND tags with coloring

            shortTitle.replace(spanPrefixRemover, "\\1"); // remove <span style="color:#000000"> and </span> title string coloring

            int where = shortTitle.indexOf(title_tags_remover);
            if (where >= 0) {
                shortTitle.truncate(where);
            }

            shortTitle.replace("&quot;","\"").replace("&amp;","&").replace("&gt;",">").replace("&lt;","<");  // if title contains HTML encoded chars, put originals back

            if (shortTitle.contains("span")) { // DEBUG DEBUG
                // qDebug() << "FOUND SPAN BEFORE: " << dynamic_cast<QLabel*>(ui->songTable->cellWidget(i, kTitleCol))->text();
                // qDebug() << "FOUND SPAN AFTER: " << shortTitle;
            }

            QString pitch = ui->songTable->item(i, kPitchCol)->text();
            QString tempo = ui->songTable->item(i, kTempoCol)->text();

            songCount++;

            // make a new row, if needed (the pre-size above normally covers us, but a filter
            //   that somehow matches more rows than songTable has must still work)
            if (songCount > theTableWidget->rowCount()) {
                theTableWidget->insertRow(theTableWidget->rowCount());
            }

            // # column
            QTableWidgetItem *num = new TableNumberItem(QString::number(songCount)); // use TableNumberItem so that it sorts numerically
            theTableWidget->setItem(songCount-1, COLUMN_NUMBER, num);

            // TITLE column ================================
            QString s12 = QString("/") + p1;
            QString categoryName = filepath2SongCategoryName(s12);
            // kLabelCol holds "label labelnum", which is blank when neither one could be parsed out of the
            //   filename (e.g. markers like "CLOSER - ===============").  Don't emit a stray " - " then (issue #1675)
            QString labelPart = label.simplified();
            QString fakePath = "/" + categoryName + "/" + (labelPart == "" ? shortTitle : labelPart + " - " + shortTitle);
            if (!songTypeNamesForCalled.contains(categoryName) &&
                !songTypeNamesForExtras.contains(categoryName) &&
                !songTypeNamesForPatter.contains(categoryName) &&
                !songTypeNamesForSinging.contains(categoryName)
                ) {
                fakePath = "/xtras" + fakePath;
            }

            // Determine if this row is a marker and if it should be indented (issue #1547)
            bool thisRowIsMarker = isPlaylistMarker(pathToMP3);
            bool shouldIndent;
            if (thisRowIsMarker) {
                currentlyUnderMarker = true;  // Start a new marker section
                shouldIndent = false;         // Markers themselves are NOT indented
            } else {
                shouldIndent = currentlyUnderMarker;  // Indent if we're under a marker
            }

            setTitleField(theTableWidget, songCount-1, fakePath, false, PlaylistFileName, "", shouldIndent, &settingsCache); // whichTable, whichRow, relativePath or pre-colored title, bool isPlaylist, PlaylistFilename (for errors and for filters it's colored)

            // LEVELS column
            QString levels = ui->songTable->item(i, kLevelsCol)->text();
            QTableWidgetItem *lev = new QTableWidgetItem(levels);
            lev->setTextAlignment(Qt::AlignCenter);
            theTableWidget->setItem(songCount-1, COLUMN_LEVELS, lev);

            // PITCH column
            QTableWidgetItem *pit = new QTableWidgetItem(pitch);
            theTableWidget->setItem(songCount-1, COLUMN_PITCH, pit);

            // TEMPO column
            QTableWidgetItem *tem = new QTableWidgetItem(tempo);
            theTableWidget->setItem(songCount-1, COLUMN_TEMPO, tem);

            // PATH column
            QTableWidgetItem *fullPath = new QTableWidgetItem(pathToMP3); // full ABSOLUTE path
            theTableWidget->setItem(songCount-1, COLUMN_PATH, fullPath);

            // LOADED column
            QTableWidgetItem *loaded = new QTableWidgetItem("");
            theTableWidget->setItem(songCount-1, COLUMN_LOADED, loaded);
        }
    }

    theTableWidget->setRowCount(songCount); // drop the unused rows left over from the pre-size

    theTableWidget->resizeColumnToContents(COLUMN_NUMBER);
    updatePlaylistTipNumbers(theTableWidget); // issue #1714
    updatePlaylistDuplicateWarnings(theTableWidget); // issue #1794
    updatePlaylistCurrentLevels(theTableWidget, QString(), &settingsCache); // issue #1803

    // NOTE: sorting stays OFF on palette slot tables (issue #1701).  It used to be turned back ON
    //   here, but nothing ever turned it off again, so a slot that had once held a Track Filter kept
    //   sorting enabled forever -- including after a regular/Untitled playlist was later loaded into
    //   that same slot.  With sorting enabled, QTableModel::setItem() does a *sorted insertion* on
    //   the sort indicator column (column 0 by default), which moves a half-filled row out from
    //   under the drag-and-drop reorder loop in MyTableWidget::dropEvent() and leaves rows with
    //   NULL items (and then a crash when the slot is saved).  The palette tables have no visible
    //   header to click on anyway, and explicit re-sorts still work: QTableWidget::sortItems()
    //   sorts regardless of this flag.
    theTableWidget->setSortingEnabled(false);
    theTableWidget->show();

    // redo the label, but with an indicator that these are Tracks, not a Playlist
    QString playlistShortName = relativePath;
    theLabel->setText(QString("<img src=\":/graphics/icons8-musical-note-60.png\" width=\"%1\" height=\"%2\">").arg(TRACK_ICON_WIDTH).arg(TRACK_ICON_HEIGHT) + playlistShortName);

    relPathInSlot[slotNumber] = TRACKS_PATH_PREFIX + relativePath;

    slotModified[slotNumber] = false;

    return; // no errors
}

// ============================================================================================================
// Handler for Apple Music playlists
void MainWindow::loadAppleMusicPlaylistToSlot(QString PlaylistFileName, QString relativePath, int slotNumber, int &songCount) {
    QString relPath = relativePath;     // e.g. /Apple Music/foo.csv
    relPath.replace(CSV_FILE_EXTENSION, "");          // e.g. /Apple Music/foo

    // ALLOW ONLY ONE COPY OF A PLAYLIST LOADED IN THE SLOT PALETTE AT A TIME ------
    clearDuplicateSlots(relPath);

    relPath.replace(APPLE_MUSIC_PATH_PREFIX, ""); // relPath is e.g. "foo"

    QString applePlaylistName = relPath;


    auto [theTableWidget, theLabel] = getSlotWidgets(slotNumber);
    
    setLastPlaylistLoaded(slotNumber, "Apple Music/" + relPath);

    theTableWidget->setRowCount(0); // delete all the rows

    // This table is never hidden while we fill it, so without this guard every item we set
    //   below re-measures every row in the table.  See palettetablebulkupdate.h (issue #1695).
    PaletteTableBulkUpdate bulk(theTableWidget);

    // One SELECT for every song, instead of one per row inside setTitleField() (issue #1695)
    QHash<QString, SongSetting> settingsCache;
    songSettings.loadSettingsForAllSongs(settingsCache);

    linesInCurrentPlaylist = 0;
    songCount = 0;
    bool currentlyUnderMarker = false;  // Track if we're in a section under a marker (issue #1547)

    for (const auto& sl : std::as_const(allAppleMusicPlaylists)) {
        // NOTE: no extension test needed here.  getAppleMusicInfo() already dropped everything
        //   SquareDesk can't play, so allAppleMusicPlaylists holds only playable files.  The test
        //   that used to live here accepted wav/mp3/m4a but not flac, which silently dropped flac
        //   tracks from palette slots even though the song table showed them (issue #1740).
        if (sl[0] == applePlaylistName)  {
            // YES! it belongs to the playlist we want
            songCount++;

            // make a new row, if needed
            if (songCount > theTableWidget->rowCount()) {
                theTableWidget->insertRow(theTableWidget->rowCount());
            }

            // # column
            QTableWidgetItem *num = new TableNumberItem(QString::number(songCount)); // use TableNumberItem so that it sorts numerically
            theTableWidget->setItem(songCount-1, COLUMN_NUMBER, num);

            // TITLE column
            QString appleSymbol = QChar(APPLE_SYMBOL_UNICODE); // TODO: factor into global?
            QString shortTitle = sl[1];
            shortTitle.replace("/", QChar(APPLE_MUSIC_SLASH_UNICODE)); // '/' is a path separator in setTitleField (issue #1778)
            shortTitle = appleSymbol + " " + shortTitle;

            // Determine if this row is a marker and if it should be indented (issue #1547)
            bool thisRowIsMarker = isPlaylistMarker(sl[2]);
            bool shouldIndent;
            if (thisRowIsMarker) {
                currentlyUnderMarker = true;  // Start a new marker section
                shouldIndent = false;         // Markers themselves are NOT indented
            } else {
                shouldIndent = currentlyUnderMarker;  // Indent if we're under a marker
            }

            setTitleField(theTableWidget, songCount-1, "/xtras/" + shortTitle, false, sl[1], sl[2], shouldIndent, &settingsCache); // sl[2] = real path, so tags can be found (issue #1782) // whichTable, whichRow, relativePath or pre-colored title, bool isPlaylist, PlaylistFilename (for errors and for filters it's colored)

            // LEVELS column
            QTableWidgetItem *lev = new QTableWidgetItem(songLevelsByPath.value(sl[2], ""));
            lev->setTextAlignment(Qt::AlignCenter);
            theTableWidget->setItem(songCount-1, COLUMN_LEVELS, lev);

            // PITCH column
            QTableWidgetItem *pit = new QTableWidgetItem("0"); // defaults to no pitch change
            theTableWidget->setItem(songCount-1, COLUMN_PITCH, pit);

            // TEMPO column
            QTableWidgetItem *tem = new QTableWidgetItem("0"); // defaults to tempo 0 = "unknown".  Set to midpoint on load.
            theTableWidget->setItem(songCount-1, COLUMN_TEMPO, tem);

            // PATH column
            QTableWidgetItem *fullPath = new QTableWidgetItem(sl[2]); // full ABSOLUTE path
            theTableWidget->setItem(songCount-1, COLUMN_PATH, fullPath);

            // LOADED column
            QTableWidgetItem *loaded = new QTableWidgetItem("");  // NOT LOADED
            theTableWidget->setItem(songCount-1, COLUMN_LOADED, loaded);
        }
    }

    theTableWidget->resizeColumnToContents(COLUMN_NUMBER);
    updatePlaylistTipNumbers(theTableWidget); // issue #1714
    updatePlaylistDuplicateWarnings(theTableWidget); // issue #1794
    updatePlaylistCurrentLevels(theTableWidget, QString(), &settingsCache); // issue #1803

    QString theRelativePath = relativePath.replace(APPLE_MUSIC_PATH_PREFIX,"").replace(CSV_FILE_EXTENSION,"");
    theLabel->setText(QString("<img src=\":/graphics/icons8-apple-48.png\" width=\"%1\" height=\"%2\">").arg(APPLE_MUSIC_ICON_WIDTH).arg(APPLE_MUSIC_ICON_HEIGHT) + theRelativePath);

    relPathInSlot[slotNumber] = PlaylistFileName;
    relPathInSlot[slotNumber].replace(musicRootPath, "").replace(CSV_FILE_EXTENSION,""); // e.g. /Apple Music/Second Playlist
    slotModified[slotNumber] = false; // this is a filter so nothing to save here

    theTableWidget->setCurrentItem(theTableWidget->item(0, COLUMN_NUMBER)); // select first item
    theTableWidget->setFocus();

    return; // no errors
}

// ============================================================================================================
// Handler for regular CSV playlists
void MainWindow::loadRegularPlaylistToSlot(QString PlaylistFileName, QString relativePath, int slotNumber, int &songCount) {
    QString relPath = relativePath; // this is the name of a playlist
    relPath.replace(PLAYLISTS_PATH_PREFIX, "").replace(CSV_FILE_EXTENSION, ""); // relPath is e.g. "5thWed/5thWed_2021.12.29" same as relPathInSlot now

    // ALLOW ONLY ONE COPY OF A PLAYLIST LOADED IN THE SLOT PALETTE AT A TIME ------
    clearDuplicateSlots(relPath);
    QFile inputFile(PlaylistFileName);
    if (inputFile.open(QIODevice::ReadOnly)) { // defaults to Text mode

        auto [theTableWidget, theLabel] = getSlotWidgets(slotNumber);
        
        setLastPlaylistLoaded(slotNumber, "playlists/" + relPath);

        theTableWidget->setRowCount(0); // delete all the rows

        // This table is never hidden while we fill it, so without this guard every item we set
        //   below re-measures every row in the table.  See palettetablebulkupdate.h (issue #1695).
        PaletteTableBulkUpdate bulk(theTableWidget);

        // One SELECT for every song, instead of one per row inside setTitleField() (issue #1695)
        QHash<QString, SongSetting> settingsCache;
        songSettings.loadSettingsForAllSongs(settingsCache);

        linesInCurrentPlaylist = 0;

        QTextStream in(&inputFile);

        if (PlaylistFileName.endsWith(CSV_FILE_EXTENSION, Qt::CaseInsensitive)) {
            // CSV FILE =================================

            QString header = in.readLine();  // read header (and throw away for now), should be "abspath,pitch,tempo"
            Q_UNUSED(header) // turn off the warning (actually need the readLine to happen);

            songCount = 0;
            bool currentlyUnderMarker = false;  // Track if we're in a section under a marker (issue #1547)

            while (!in.atEnd()) {
                QString line = in.readLine();

                if (line == "") {
                    // ignore, it's a blank line
                }
                else {
                    QStringList list1 = parseCSV(line);  // This is more robust than split(). Handles commas inside double quotes, double double quotes, etc.

                    if (list1.length() != 3) {
                        continue;  // skip lines that don't have exactly 3 fields
                    }

                    songCount++;  // it's a real song path

                    // make a new row, if needed
                    if (songCount > theTableWidget->rowCount()) {
                        theTableWidget->insertRow(theTableWidget->rowCount());
                    }

                    // # column
                    QTableWidgetItem *num = new TableNumberItem(QString::number(songCount)); // use TableNumberItem so that it sorts numerically
                    theTableWidget->setItem(songCount-1, COLUMN_NUMBER, num);

                    // TITLE column
                    QString absPath = musicRootPath + list1[0];
                    if (list1[0].startsWith("/Users/")) {
                        absPath = list1[0]; // override for absolute pathnames
                    }

                    QFileInfo fi(absPath);
                    QString theBaseName = fi.completeBaseName();
                    QString theSuffix = fi.suffix();

                    // Markers are dividers, not songs, so don't try to split them into label/title at all (issue #1675)
                    bool thisRowIsMarker = isPlaylistMarker(list1[0]);

                    QString theDisplayName = theBaseName;  // markers show exactly as named, e.g. "CLOSER - ==============="
                    if (!thisRowIsMarker) {
                        QString theLabel, theLabelNum, theLabelNumExtra, theTitle, theShortTitle;
                        breakFilenameIntoParts(theBaseName, theLabel, theLabelNum, theLabelNumExtra, theTitle, theShortTitle);

                        QString theLabelPart = (theLabel + " " + theLabelNum).simplified();
                        if (theLabelPart == "") {
                            theDisplayName = theTitle;  // no label was found, so no " - " separator either (issue #1675)
                        } else {
                            theDisplayName = theLabelPart + " - " + theTitle;  // e.g. "RIV 307 - Going to Ceili"
                        }
                    }

                    // check to see if it needs to be colored like "/xtras"
                    QString categoryName = filepath2SongCategoryName(fi.absolutePath());
                    if (!songTypeNamesForCalled.contains(categoryName) &&
                        !songTypeNamesForExtras.contains(categoryName) &&
                        !songTypeNamesForPatter.contains(categoryName) &&
                        !songTypeNamesForSinging.contains(categoryName)
                        ) {
                        categoryName = "xtras";
                    }

                    QString theFakePath = "/" + categoryName + "/" + theDisplayName + "." + theSuffix;

                    // Apple Music songs can be in an ordinary CSV playlist, having been dragged
                    //   into a slot.  Their filenames have nothing to do with their titles, so use
                    //   the title Apple Music has, or the row comes back as e.g. "10 Five Foot Two
                    //   Eyes of Blue" every time the slot is loaded from its CSV -- including the
                    //   untitled-slot autosave restored at app start (issue #1740).
                    QString appleRelativePath = appleMusicTitleAsRelativePath(absPath);
                    if (!appleRelativePath.isEmpty()) {
                        theFakePath = appleRelativePath;
                    } else if (absPath.contains("/iTunes/iTunes Media/") ||
                               absPath.contains("/Music/Music/Media/")) {
                        theFakePath = absPath; // over in Apple Music, but we don't know its title
                    }

                    // Determine whether this row should be indented (issue #1547)
                    bool shouldIndent;
                    if (thisRowIsMarker) {
                        currentlyUnderMarker = true;  // Start a new marker section
                        shouldIndent = false;         // Markers themselves are NOT indented
                    } else {
                        shouldIndent = currentlyUnderMarker;  // Indent if we're under a marker
                    }

                    setTitleField(theTableWidget, songCount-1, theFakePath, true, PlaylistFileName, list1[0], shouldIndent, &settingsCache); // list1[0] points at the file, theFakePath might have been reversed, e.g. Foo - RIV123.mp3

                    // LEVELS column
                    QTableWidgetItem *lev = new QTableWidgetItem(songLevelsByPath.value(absPath, ""));
                    lev->setTextAlignment(Qt::AlignCenter);
                    theTableWidget->setItem(songCount-1, COLUMN_LEVELS, lev);

                    // PITCH column
                    QTableWidgetItem *pit = new QTableWidgetItem(list1[1]);
                    theTableWidget->setItem(songCount-1, COLUMN_PITCH, pit);

                    // TEMPO column
                    QTableWidgetItem *tem = new QTableWidgetItem(list1[2]);
                    theTableWidget->setItem(songCount-1, COLUMN_TEMPO, tem);

                    // PATH column
                    QTableWidgetItem *fullPath = new QTableWidgetItem(absPath); // full ABSOLUTE path
                    theTableWidget->setItem(songCount-1, COLUMN_PATH, fullPath);

                    // LOADED column
                    QTableWidgetItem *loaded = new QTableWidgetItem("");
                    theTableWidget->setItem(songCount-1, COLUMN_LOADED, loaded);
                }
            } // while
        }

        inputFile.close();

        theTableWidget->resizeColumnToContents(COLUMN_NUMBER);
        updatePlaylistTipNumbers(theTableWidget); // issue #1714
        updatePlaylistDuplicateWarnings(theTableWidget); // issue #1794
        updatePlaylistCurrentLevels(theTableWidget, QString(), &settingsCache); // issue #1803

        QString theRelativePath = relativePath.replace(PLAYLISTS_PATH_PREFIX,"").replace(CSV_FILE_EXTENSION,"");
        theLabel->setText(QString("<img src=\":/graphics/icons8-menu-64.png\" width=\"%1\" height=\"%2\">").arg(PLAYLIST_ICON_WIDTH).arg(PLAYLIST_ICON_HEIGHT) + theRelativePath);

        relPathInSlot[slotNumber] = PlaylistFileName;
        relPathInSlot[slotNumber] = relPathInSlot[slotNumber].replace(musicRootPath + PLAYLISTS_PATH_PREFIX, "").replace(CSV_FILE_EXTENSION,"");

        theTableWidget->setCurrentItem(theTableWidget->item(0, COLUMN_NUMBER)); // select first item
        theTableWidget->setFocus();
    }
    else {
        // file didn't open...
        return;
    }
}

void MainWindow::handlePlaylistDoubleClick(QTableWidgetItem *item)
{
    if (!item) return;
    auto tableWidget = item->tableWidget();

    int slotNumber = -1;
    if (tableWidget == ui->playlist1Table) {
        slotNumber = 0;
    } else if (tableWidget == ui->playlist2Table) {
        slotNumber = 1;
    } else if (tableWidget == ui->playlist3Table) {
        slotNumber = 2;
    }

    if (slotNumber == -1) {
        return;
    }

    PerfTimer t("on_playlistTable_itemDoubleClicked", __LINE__);
    t.start(__LINE__);

    on_stopButton_clicked();  // if we're loading a new MP3 file, stop current playback
    saveCurrentSongSettings();

    t.elapsed(__LINE__);

    int row = item->row();
    QString pathToMP3 = tableWidget->item(row, COLUMN_PATH)->text();

    currentSongPlaylistTable = tableWidget;
    currentSongPlaylistRow = tableWidget->selectedRanges()[0].topRow();
    // qDebug() << "currentSongPlaylistRow" << currentSongPlaylistRow;

    QFileInfo fi(pathToMP3);
    if (!fi.exists()) {
        qDebug() << "ERROR: File does not exist " << pathToMP3;
        return;  // can't load a file that doesn't exist
    }

    QString nextFile = "";
    if (row+1 < tableWidget->rowCount()) {
        nextFile = tableWidget->item(row+1, COLUMN_PATH)->text();
    }
    static QRegularExpression dotMusicSuffix(SUPPORTED_AUDIO_EXTENSIONS_REGEX, QRegularExpression::CaseInsensitiveOption); // match with music extensions
    QString songTitle = pathToMP3.split('/').last().replace(dotMusicSuffix,"");

    // Apple Music files are not named after their titles on disk, so the NowPlaying title has to
    //   come from Apple Music, or it shows up as e.g. "13 Jai Ho" (issue #1740).
    QString appleTitle = appleMusicTitleByPath.value(pathToMP3);
    if (!appleTitle.isEmpty()) {
        songTitle = appleTitle;
    } else {
        // parse the filename into parts, so we can use the shortTitle -----
        QString label;
        QString labelNumber;
        QString labelExtra;
        QString realTitle;
        QString realShortTitle;

        bool success = breakFilenameIntoParts(songTitle, label, labelNumber, labelExtra, realTitle, realShortTitle);
        if (success) {
            songTitle = realShortTitle;
        }
    }

    QString songType = (fi.path().replace(musicRootPath + "/","").split("/"))[0]; // e.g. "hoedown" or "patter"
    QString songLabel = "RIV 123";

    // these must be up here to get the correct values...
    QString pitch  = tableWidget->item(row, COLUMN_PITCH)->text();
    QString tempo  = tableWidget->item(row, COLUMN_TEMPO)->text();

    targetPitch = pitch;  // save this string, and set pitch slider AFTER base BPM has been figured out
    targetTempo = tempo;  // save this string, and set tempo slider AFTER base BPM has been figured out

    // secondHalfOfLoad() applies targetPitch/targetTempo once the decode is done, so the song plays at
    //   this row's pitch and tempo (issue #1819).  A Track Filter slot shows the songTable's values,
    //   so loading from one is just like loading from the songTable.
    playlistPitchTempoForPath = (relPathInSlot[slotNumber].startsWith("/tracks") ? "" : pathToMP3);

    t.elapsed(__LINE__);

    loadMP3File(pathToMP3, songTitle, songType, songLabel, nextFile);

    t.elapsed(__LINE__);

    // clear all the "1"s and arrows from palette slots (IF and only IF one of the palette slots is being currently edited
    MyTableWidget *tables[] = {ui->playlist1Table, ui->playlist2Table, ui->playlist3Table};
    for (int i = 0; i < 3; i++) {
        MyTableWidget *table = tables[i];
        for (int j = 0; j < table->rowCount(); j++) {
            if (table->item(j, COLUMN_LOADED)->text() == "1") {
                QFont currentFont = table->item(j, COLUMN_NUMBER)->font(); // font goes to neutral (not bold or italic, and normal size) for NOT-loaded items
                currentFont.setBold(false);
                currentFont.setItalic(false);
                table->item(j, COLUMN_NUMBER)->setFont(currentFont);
                // For COLUMN_TITLE, we need to modify the QLabel widget's HTML (issue #1547)
                QLabel *titleLabel = dynamic_cast<QLabel*>(table->cellWidget(j, COLUMN_TITLE));
                if (titleLabel) {
                    QString html = titleLabel->text();
                    // Remove <b><i> tags if present
                    html.replace(QRegularExpression("</?b>"), "");
                    html.replace(QRegularExpression("</?i>"), "");
                    titleLabel->setText(html);
                }
                if (table->item(j, COLUMN_LEVELS)) table->item(j, COLUMN_LEVELS)->setFont(currentFont);
                table->item(j, COLUMN_PITCH)->setFont(currentFont);
                table->item(j, COLUMN_TEMPO)->setFont(currentFont);
            }
            table->item(j, COLUMN_LOADED)->setText(""); // clear out the old table
        }
    }

    sourceForLoadedSong = qobject_cast<MyTableWidget*>(tableWidget); // THIS is where we got the currently loaded song (this is the NEW table)

    for (int i = 0; i < sourceForLoadedSong->rowCount(); i++) {
        if (i == row) {
            QFont currentFont = sourceForLoadedSong->item(i, COLUMN_NUMBER)->font();  // font goes to BOLD ITALIC BIGGER for loaded items
            currentFont.setBold(true);
            currentFont.setItalic(true);
            sourceForLoadedSong->item(i, COLUMN_NUMBER)->setFont(currentFont);
            // For COLUMN_TITLE, we need to modify the QLabel widget's HTML (issue #1547)
            QLabel *titleLabel = dynamic_cast<QLabel*>(sourceForLoadedSong->cellWidget(i, COLUMN_TITLE));
            if (titleLabel) {
                QString html = titleLabel->text();
                // Remove any existing <b><i> tags first to avoid nesting issues (e.g., from marker rows)
                html.replace(QRegularExpression("</?b>"), "");
                html.replace(QRegularExpression("</?i>"), "");
                // Wrap in <b><i> for loaded items
                html = "<b><i>" + html + "</i></b>";
                titleLabel->setText(html);
            }
            if (sourceForLoadedSong->item(i, COLUMN_LEVELS)) sourceForLoadedSong->item(i, COLUMN_LEVELS)->setFont(currentFont);
            sourceForLoadedSong->item(i, COLUMN_PITCH)->setFont(currentFont);
            sourceForLoadedSong->item(i, COLUMN_TEMPO)->setFont(currentFont);
        }
        sourceForLoadedSong->item(i, COLUMN_LOADED)->setText((i == row) ? "1" : ""); // and this is the one being edited (clear out others)
    }

    // these must be down here, to set the correct values...
    int pitchInt = pitch.toInt();

    ui->pitchSlider->setValue(pitchInt);

    on_pitchSlider_valueChanged(pitchInt); // manually call this, in case the setValue() line doesn't call valueChanged() when the value set is
        //   exactly the same as the previous value.  This will ensure that cBass->setPitch() gets called (right now) on the new stream.
    if (ui->actionAutostart_playback->isChecked()) {
        on_playButton_clicked();
    }

    tableWidget->setFocus();
    tableWidget->resizeColumnToContents(COLUMN_NUMBER); // number column needs to be resized, if bolded

    t.elapsed(__LINE__);
}

// ========================
// Load a playlist template (from musicRootPath/playlists/templates) into a slot as an
// UNTITLED playlist, so the user is forced to choose a name when they later save it (issue #1629).
void MainWindow::loadTemplateToSlot(QString templateFullPath, int whichSlot)
{
    int songCount;
    if (!loadPlaylistFromFileToPaletteSlot(templateFullPath, whichSlot, songCount)) {
        return; // user cancelled (slot held an unsaved Untitled playlist), so leave the slot untouched
    }

    auto [theTableWidget, theLabel] = getSlotWidgets(whichSlot);
    Q_UNUSED(theTableWidget)

    relPathInSlot[whichSlot] = "";
    slotModified[whichSlot] = true; // unsaved content, so quit/close should prompt to save it
    setLastPlaylistLoaded(whichSlot, "");

    theLabel->setText(QString("<img src=\":/graphics/icons8-menu-64.png\" width=\"%1\" height=\"%2\">Untitled playlist").arg(PLAYLIST_ICON_WIDTH).arg(PLAYLIST_ICON_HEIGHT));
}

void MainWindow::loadPlaylistFromFileToSlot(int whichSlot)
{
    // on_stopButton_clicked();  // if we're loading a new PLAYLIST file, stop current playback

    // http://stackoverflow.com/questions/3597900/qsettings-file-chooser-should-remember-the-last-directory
    //    const QString DEFAULT_PLAYLIST_DIR_KEY("default_playlist_dir");
    //    QString musicRootPath = prefsManager.GetmusicPath();
    QString startingPlaylistDirectory = prefsManager.Getdefault_playlist_dir();

    trapKeypresses = false;
    QString PlaylistFileName =
        QFileDialog::getOpenFileName(this,
                                     tr("Load Playlist"),
                                     startingPlaylistDirectory,
                                     tr("Playlist Files (*.csv)"));
    trapKeypresses = true;
    if (PlaylistFileName.isNull()) {
        return;  // user cancelled...so don't do anything, just return
    }

    // not null, so save it in Settings (File Dialog will open in same dir next time)
    //    QDir CurrentDir;
    QFileInfo fInfo(PlaylistFileName);
    prefsManager.Setdefault_playlist_dir(fInfo.absolutePath());

    int songCount;
    if (!loadPlaylistFromFileToPaletteSlot(PlaylistFileName, whichSlot, songCount)) {
        return; // user cancelled (slot held an unsaved Untitled playlist)
    }

    // Update the recent playlists list with the newly loaded playlist
    // Only update for real playlist files (not track filters or Apple Music playlists)
    if (PlaylistFileName.endsWith(CSV_FILE_EXTENSION) &&
        !PlaylistFileName.contains("/Tracks/") &&
        !PlaylistFileName.contains(APPLE_MUSIC_PATH_PREFIX)) {
        updateRecentPlaylistsList(PlaylistFileName);
    }
}
