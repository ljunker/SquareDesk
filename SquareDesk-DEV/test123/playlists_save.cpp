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

// MainWindow, playlists: saving palette slots (as playlists, as templates, and the
//   untitled-slot cache), watching playlist files, recent playlists, and printing.

// Disable warning, see: https://github.com/llvm/llvm-project/issues/48757
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Welaborated-enum-base"
#include "mainwindow.h"
#pragma clang diagnostic pop

#include "ui_mainwindow.h"
#include "mainwindow_internal.h"
#include "utility.h"
#include "playlistnumberdelegate.h"
#include "playlist_constants.h"
#include "playlistprinter.h"
#include <algorithm>
#include <functional>
#include <utility>
#include <QTextBlock>
#include <QTextDocument>

#include "palettetablebulkupdate.h"



// ========================
// Shared CSV row writer, used by saveSlotAsPlaylist, saveSlotNow, and saveSlotAsTemplate
void MainWindow::writePlaylistRowsToStream(QTextStream &stream, QTableWidget *theTableWidget) {
    stream << CSV_HEADER_STRING << ENDL;  // NOTE: This is a RELATIVE PATH, and "relpath" is used to detect that.

    for (int i = 0; i < theTableWidget->rowCount(); i++) {
        // A row with no PATH item is not a song, so there's nothing to write out for it.  This should
        //   never happen, but saving a playlist must never be able to take the app down (issue #1701).
        QTableWidgetItem *pathItem = theTableWidget->item(i, COLUMN_PATH);
        if (pathItem == nullptr) {
            qDebug() << "WARNING: writePlaylistRowsToStream: skipping row" << i << "with no PATH item in" << theTableWidget->objectName();
            continue;
        }

        QString path = pathItem->text();
        path = path.replace(musicRootPath,"").replace("\"","\"\""); // if path contains a QUOTE, it needs to be changed to DOUBLE QUOTE in CSV

        QTableWidgetItem *pitchItem = theTableWidget->item(i, COLUMN_PITCH);
        QTableWidgetItem *tempoItem = theTableWidget->item(i, COLUMN_TEMPO);
        QString pitch = (pitchItem == nullptr ? "0" : pitchItem->text()); // "0" is the same default the CSV loader uses
        QString tempo = (tempoItem == nullptr ? "0" : tempoItem->text());
        // qDebug() << path + "," + pitch + "," + tempo;
        stream << "\"" + path + "\"," + pitch + "," + tempo << ENDL; // relative path with quotes, then pitch then tempo (% or bpm)
    }
}

// ========================
// DARK MODE: file dialog to ask for a file name, then save slot to that file
void MainWindow::saveSlotAsPlaylist(int whichSlot)  // slots 0 - 2
{
    auto [theTableWidget, theLabel] = getSlotWidgets(whichSlot);

    // // http://stackoverflow.com/questions/3597900/qsettings-file-chooser-should-remember-the-last-directory
    // const QString DEFAULT_PLAYLIST_DIR_KEY("default_playlist_dir");

    // QString startingPlaylistDirectory = prefsManager.MySettings.value(DEFAULT_PLAYLIST_DIR_KEY).toString();
    // if (startingPlaylistDirectory.isNull()) {
    //     // first time through, start at HOME
    //     startingPlaylistDirectory = QDir::homePath();
    // }

    QString startingPlaylistDirectory;

    if (relPathInSlot[whichSlot] == "") {
        QString tomorrowString = QDate::currentDate().addDays(1).toString("yyyy.MM.dd");
        startingPlaylistDirectory = musicRootPath + "/playlists/" + tomorrowString + ".csv";
    } else {
        startingPlaylistDirectory = musicRootPath + PLAYLISTS_PATH_PREFIX + relPathInSlot[whichSlot] + "_copy.csv";
    }

    QString preferred("CSV files (*.csv)");
    trapKeypresses = false;

    QString startHere = startingPlaylistDirectory;  // if we haven't saved yet

    QString PlaylistFileName =
        QFileDialog::getSaveFileName(this,
                                     tr("Save Playlist"),
                                     startHere,
                                     tr("CSV files (*.csv)"),
                                     &preferred);  // CSV required now
    trapKeypresses = true;
    if (PlaylistFileName.isNull()) {
        return;  // user cancelled...so don't do anything, just return
    }

    QString fullFilePath = PlaylistFileName;
    // qDebug() << "fullFilePath Save Playlist As: " << fullFilePath;

    // // not null, so save it in Settings (File Dialog will open in same dir next time)
    // QFileInfo fInfo(PlaylistFileName);
    // prefsManager.Setdefault_playlist_dir(fInfo.absolutePath());

    QString playlistShortName = PlaylistFileName.replace(musicRootPath,"").split('/').last().replace(CSV_FILE_EXTENSION,""); // PlaylistFileName is now altered
//    qDebug() << "playlistShortName: " << playlistShortName;

    // ACTUAL SAVE TO FILE ============
    filewatcherShouldIgnoreOneFileSave = true;  // I don't know why we have to do this, but rootDir is being watched, which causes this to be needed.

    // add on .CSV if user didn't specify (File Options Dialog?)
    if (!fullFilePath.endsWith(CSV_FILE_EXTENSION, Qt::CaseInsensitive)) {
        fullFilePath = fullFilePath + CSV_FILE_EXTENSION;
    }

    QFile file(fullFilePath);

    if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        QTextStream stream(&file);
        writePlaylistRowsToStream(stream, theTableWidget);

        file.close(); // OK, we're done saving the file, so...
        slotModified[whichSlot] = false;

        deleteUntitledSlotCache(whichSlot); // it has a name and a file of its own now (issue #1688)

        // and update the QString array (for later use)
        QString rel = fullFilePath;
        relPathInSlot[whichSlot] = rel.replace(musicRootPath + PLAYLISTS_PATH_PREFIX, "").replace(CSV_FILE_EXTENSION,""); // relative to musicDir/playlists
        // qDebug() << "saveSlotsAsPlaylist, relPathInSlot set to: " << relPathInSlot[whichSlot];

        // update the label with the partial path, e.g. "Jokers/2024/playlist_06.05"
        theLabel->setText(QString("<img src=\":/graphics/icons8-menu-64.png\" width=\"%1\" height=\"%2\">%3").arg(PLAYLIST_ICON_WIDTH).arg(PLAYLIST_ICON_HEIGHT).arg(relPathInSlot[whichSlot]));

        // and refresh the TreeWidget, because we have a new playlist now...
        updateTreeWidget();

        // NOW, make it so at app restart we reload this one that now has a name...
        setLastPlaylistLoaded(whichSlot, "playlists/" + relPathInSlot[whichSlot]);

        ui->statusBar->showMessage(QString("Saved Playlist %1").arg(playlistShortName));

        updateRecentPlaylistsList(fullFilePath); // remember this one in the "recently-used playlists" menu
    } else {
        ui->statusBar->showMessage(QString("ERROR: could not save playlist to CSV file."));
    }

}

// ========================
// Save the current contents of a slot out to the playlist templates folder, as a named template.
// Unlike saveSlotAsPlaylist, this does NOT change the slot's saved/unsaved state (issue #1629).
void MainWindow::saveSlotAsTemplate(int whichSlot)  // slots 0 - 2
{
    auto [theTableWidget, theLabel] = getSlotWidgets(whichSlot);
    Q_UNUSED(theLabel)

    QString templatesDirPath = musicRootPath + "/playlists/templates";
    QString startHere = templatesDirPath + "/";

    QString preferred("CSV files (*.csv)");
    trapKeypresses = false;

    QString templateFileName =
        QFileDialog::getSaveFileName(this,
                                     tr("Save Playlist As Template"),
                                     startHere,
                                     tr("CSV files (*.csv)"),
                                     &preferred);  // CSV required now
    trapKeypresses = true;
    if (templateFileName.isNull()) {
        return;  // user cancelled...so don't do anything, just return
    }

    if (!templateFileName.endsWith(CSV_FILE_EXTENSION, Qt::CaseInsensitive)) {
        templateFileName = templateFileName + CSV_FILE_EXTENSION;
    }

    filewatcherShouldIgnoreOneFileSave = true;  // rootDir is being watched, which causes this to be needed.

    QFile file(templateFileName);
    if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        QTextStream stream(&file);
        writePlaylistRowsToStream(stream, theTableWidget);
        file.close();

        QString templateShortName = templateFileName.split('/').last().replace(CSV_FILE_EXTENSION,"");
        ui->statusBar->showMessage(QString("Saved Template %1").arg(templateShortName));
    } else {
        ui->statusBar->showMessage(QString("ERROR: could not save template to CSV file."));
    }
}

// ========================
// AUTOSAVE/RESTORE OF UNSAVED "Untitled playlist" SLOTS (issue #1688)
//
// A slot whose relPathInSlot[] is "" holds an Untitled playlist, which has no playlist file of
// its own to be saved into.  So we autosave it to <musicDir>/.squaredesk/unsaved/slotN.csv, where
// the user won't trip over it: .squaredesk is where all of the SquareDesk internals already live,
// it's a hidden folder, so it's skipped by both findFilesRecursively() and the musicRootWatcher
// (neither passes QDir::Hidden, so autosave writes don't kick off a rescan), and it's not under
// musicDir/playlists, so it never shows up in the Playlists tree.  At app start,
// reloadPaletteSlots() reloads any of these that are left over, so an Untitled playlist survives
// a crash or an app restart.
//
// Because this is completely transparent to the user, we don't ask them what to do about an unsaved
// Untitled playlist at quit time anymore -- it just comes back.  To get rid of one, clear the slot;
// to keep one under a real name, Save As... it.
//
// INVARIANT: slotN.csv exists iff slot N currently holds a non-empty Untitled playlist.

QString MainWindow::untitledSlotCachePath(int whichSlot) {
    return musicRootPath + "/.squaredesk/unsaved/slot" + QString::number(whichSlot + 1) + CSV_FILE_EXTENSION;
}

void MainWindow::deleteUntitledSlotCache(int whichSlot) {
    QFile::remove(untitledSlotCachePath(whichSlot)); // OK if it doesn't exist
}

void MainWindow::saveUntitledSlotNow(int whichSlot) {
    auto [theTableWidget, theLabel] = getSlotWidgets(whichSlot);
    Q_UNUSED(theLabel)

    QString cachePath = untitledSlotCachePath(whichSlot);

    if (theTableWidget->rowCount() == 0) {
        // an empty Untitled playlist is indistinguishable from an empty slot, so there's nothing to restore
        QFile::remove(cachePath);
        return;
    }

    QDir().mkpath(musicRootPath + "/.squaredesk/unsaved");

    QFile file(cachePath);
    if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        QTextStream stream(&file);
        writePlaylistRowsToStream(stream, theTableWidget); // same CSV format as a normal playlist
        file.close();
    } else {
        qDebug() << "ERROR: could not autosave Untitled playlist to CSV file: " << cachePath;
    }

    // NOTE: slotModified[whichSlot] is intentionally NOT cleared here.  For an Untitled playlist it
    //   means "there is unnamed, unsaved content here", which is still true after an autosave, and
    //   which maybeSavePlaylist() relies on when something else is loaded on top of this slot.
}

// Bring back the Untitled playlist that was in this slot when we last quit (or crashed).
void MainWindow::restoreUntitledSlotFromCache(int whichSlot) {
    QString cachePath = untitledSlotCachePath(whichSlot);

    if (!QFile::exists(cachePath)) {
        return; // no Untitled playlist was in this slot
    }

    // Exactly the end state we want: contents loaded into the slot, but the slot is still an
    //   unnamed, unsaved playlist, so the user is forced to choose a name if they ever save it.
    loadTemplateToSlot(cachePath, whichSlot);
}

// -----------
// DARK MODE: NO file dialog, just save slot to that same file where it came from
// SAVE a playlist in a slot to a CSV file

void MainWindow::saveSlotNow(MyTableWidget *mtw) {
    if (mtw == ui->playlist1Table) {
        saveSlotNow(0);
    } else if (mtw == ui->playlist2Table) {
        saveSlotNow(1);
    } else if (mtw == ui->playlist3Table) {
        saveSlotNow(2);
    }
    return;
}

void MainWindow::saveSlotNow(int whichSlot) {

    // qDebug() << "saveSlotNow" << whichSlot;

    if (relPathInSlot[whichSlot] == "") {
        // it's an Untitled playlist (or an empty slot), so there's no playlist file of its own to save to.
        //   Autosave it to the hidden cache instead, so that it survives a crash or an app restart (issue #1688).
        saveUntitledSlotNow(whichSlot);
        return;
    }

    if (!slotModified[whichSlot]) {
        // if there's something in the slot, BUT it has not been modified, don't bother to save it on top of itself (no changes)
        return;
    }

    QString PlaylistFileName = musicRootPath + PLAYLISTS_PATH_PREFIX + relPathInSlot[whichSlot] + CSV_FILE_EXTENSION;
//    qDebug() << "Let's save this slot:" << whichSlot << ":" << PlaylistFileName;

//    return; // TEST TEST TEST

    // which tableWidget are we dealing with?
    auto [theTableWidget, theLabel] = getSlotWidgets(whichSlot);
    QString theTableLabelText = theLabel->text();

    QString playlistShortName = PlaylistFileName;
    playlistShortName = playlistShortName.replace(musicRootPath,"").split('/').last().replace(CSV_FILE_EXTENSION,""); // PlaylistFileName is now altered
//    qDebug() << "playlistShortName: " << playlistShortName;

    // ACTUAL SAVE TO FILE ============
    filewatcherShouldIgnoreOneFileSave = true;  // I don't know why we have to do this, but rootDir is being watched, which causes this to be needed.

    QFile file(PlaylistFileName);

    if (PlaylistFileName.contains(APPLE_MUSIC_PATH_PREFIX, Qt::CaseInsensitive)) {
        // Apple Music playlists are not SquareDesk CSV playlists, so they don't need to be saved
        return;
    }

    // qDebug() << "***** Saving playlist: " << PlaylistFileName;

    if (file.open(QIODevice::WriteOnly | QIODevice::Truncate)) {
        QTextStream stream(&file);
        writePlaylistRowsToStream(stream, theTableWidget);

        file.close(); // OK, we're done saving the file, so...
        slotModified[whichSlot] = false;
    } else {
        qDebug() << "ERROR: could not save playlist to CSV file: " << relPathInSlot[whichSlot];
    }

    // special case:  If a CSV playlist is in a Palette Slot, and also is visible as a playlist in the songTable,
    //   we need to reload the songTable when the Palette Slot is changed (10s after the last change).

    // qDebug() << "saveSlotNow: currentTreePath = " << currentTreePath; // e.g. "Playlists/Jokers/2025/"
    // qDebug() << "saveSlotNow: header title = " << theTableLabelText; // e.g. "<img src=\":/graphics/icons8-menu-64.png\" width=\"10\" height=\"9\">Jokers/2025/Test_2025.05.22"

    if (currentTreePath.startsWith("Playlists/")) {
        QString ctp = currentTreePath;
        ctp.replace(QRegularExpression("^Playlists/"), ""); // e.g. "Jokers/2025/" or "Jokers/2025/Test_2025.05.22"
        QString headerTitle = theTableLabelText.replace(QRegularExpression("^<img.*>"), "");
        // qDebug() << "ctp and headerTitle:" << ctp << headerTitle;
        if (headerTitle.startsWith(ctp)) {
            // it's a playlist, and the title of the modified playlist would be visible in the songTable right now
            // qDebug() << "***** NEED TO RELOAD THE SONG TABLE: ";

            // // before removal
            // for (const auto &item : *pathStackPlaylists) {
            //     qDebug() << "before: " << item;
            // }

            // first we get rid of the old playlist items in pathStackPlaylists
            // items look like e.g. "Jokers/2025/Test_2025.05.22%!%-3,122,01#!#/Users/mpogue/Library/Mobile Documents/com~apple~CloudDocs/SquareDance/squareDanceMusic_iCloud/patter/ESP 451 - 'Cuda.mp3"
            pathStackPlaylists->removeIf([headerTitle](const QString& path) {
                                            return path.startsWith(headerTitle + "%!%"); // e.g. "Jokers/2025/Test_2025.05.22%!%"
                                        });

            // then we stick in the new playlist
            // for (const auto &item : *pathStackPlaylists) {
            //     qDebug() << "after 1: " << item;
            // }

            for (int i = 0; i < theTableWidget->rowCount(); i++) {
                // what we need to append to pathStackPlaylists is an item like:
                //   "Jokers/2025/Test_2025.05.22%!%-3,122,01#!#/Users/mpogue/Library/Mobile Documents/com~apple~CloudDocs/SquareDance/squareDanceMusic_iCloud/patter/ESP 451 - 'Cuda.mp3"
                QString itemNumber = QString::number(i+1);
                if (itemNumber.length() < 2) {
                    itemNumber = "0" + itemNumber; // 9 --> 09
                }
                QString path = theTableWidget->item(i, COLUMN_PATH)->text();
                QString pitch = theTableWidget->item(i, COLUMN_PITCH)->text();
                QString tempo = theTableWidget->item(i, COLUMN_TEMPO)->text();

                QString newItem = headerTitle + "%!%" + pitch + "," + tempo + "," + itemNumber + "#!#" + path;
                // qDebug() << "newItem:" << newItem;
                pathStackPlaylists->append(newItem);
            }

            // for (const auto &item : *pathStackPlaylists) {
            //     qDebug() << "after 2: " << item;
            // }
            // then finally we force a refresh of the songTable
            loadMusicList(pathStackPlaylists, currentTypeFilter, true, false, true);  // refresh and force same filter, and YES suppress focus/selection change
        }
    }
}

void MainWindow::playlistSlotWatcherTriggered() {
    // NOTE: This QTimer is retriggerable, so we only get here if there were no
    //  triggers (modifications to any slots) in the last 10 sec.
    for (int i = 0; i < 3; i++) {
        if (slotModified[i]) {
            saveSlotNow(i);
            // qDebug() << "SAVING SLOT " << i << "which was modified";
//            slotModified[i] = false; // redundant for testing  // THIS SHOULD NOT BE ACTIVE CODE UNDER NORMAL OPERATION
        }
    }

    // for sure, all slots are saved now, so disable the timer until some slot is modified again
    playlistSlotWatcherTimer->stop();
}

// ----------------------------
void MainWindow::updateRecentPlaylistsList(const QString &playlistPath)
{
    // Convert full path to relative path for storage
    QString relativePath = playlistPath;
    QString playlistsPrefix = musicRootPath + PLAYLISTS_PATH_PREFIX;
    
    // Remove the musicRootPath + PLAYLISTS_PATH_PREFIX prefix and CSV_FILE_EXTENSION suffix
    if (relativePath.startsWith(playlistsPrefix)) {
        relativePath = relativePath.mid(playlistsPrefix.length());
    }
    if (relativePath.endsWith(CSV_FILE_EXTENSION)) {
        relativePath = relativePath.left(relativePath.length() - 4);
    }
    
    QString currentList = prefsManager.GetlastNPlaylistsLoaded();
    QStringList recentPlaylists;
    
    if (!currentList.isEmpty()) {
        recentPlaylists = currentList.split(";", Qt::SkipEmptyParts);
    }
    
    // Remove the playlist if it already exists in the list
    recentPlaylists.removeAll(relativePath);
    
    // Add the new playlist to the front of the list
    recentPlaylists.prepend(relativePath);
    
    // Keep only the last 5 playlists
    while (recentPlaylists.size() > MAX_RECENT_PLAYLISTS) {
        recentPlaylists.removeLast();
    }
    
    // Save the updated list
    QString updatedList = recentPlaylists.join(";");
    prefsManager.SetlastNPlaylistsLoaded(updatedList);
}

// Remove a playlist from the "recently-used playlists" menu, e.g. when it has been moved to the Trash
void MainWindow::removeFromRecentPlaylistsList(const QString &playlistPath)
{
    // Convert full path to relative path for storage
    QString relativePath = playlistPath;
    QString playlistsPrefix = musicRootPath + PLAYLISTS_PATH_PREFIX;

    if (relativePath.startsWith(playlistsPrefix)) {
        relativePath = relativePath.mid(playlistsPrefix.length());
    }
    if (relativePath.endsWith(CSV_FILE_EXTENSION)) {
        relativePath = relativePath.left(relativePath.length() - 4);
    }

    QString currentList = prefsManager.GetlastNPlaylistsLoaded();
    QStringList recentPlaylists = currentList.split(";", Qt::SkipEmptyParts);

    recentPlaylists.removeAll(relativePath);

    prefsManager.SetlastNPlaylistsLoaded(recentPlaylists.join(";"));
}

// ----------------------------
// Reads a palette slot title label back into the title, its color, and its tags (issue #1804).
//   The label's HTML is exactly what's on screen, so printing needs nothing extra stored in the
//   table: the first run of text is the title, and every later run with a background is a tag.
static void readTitleLabel(const QLabel *label, PlaylistPrintRow &row) {
    QTextDocument doc;
    doc.setHtml(label->text());
    for (QTextBlock block = doc.begin(); block.isValid(); block = block.next()) {
        for (auto it = block.begin(); !it.atEnd(); ++it) {
            QTextFragment fragment = it.fragment();
            QString text = fragment.text().replace(QChar::Nbsp, ' ').trimmed();
            if (text.isEmpty()) {
                continue;  // indentation, or the space between tags
            }
            QTextCharFormat format = fragment.charFormat();
            if (row.title.isEmpty()) {
                row.title = text;
                row.titleColor = format.foreground().color();
            } else if (format.background().style() != Qt::NoBrush) {
                row.tags.append({ text, format.foreground().color(), format.background().color() });
            } else {
                row.title += " " + text;
            }
        }
    }
    row.missing = label->font().strikeOut();  // setTitleField() strikes out a file that isn't there
}

void MainWindow::printPlaylistFromSlot(int whichSlot)
{
    // Playlist > Print Playlist...
    QPrinter printer;
    QPrintDialog printDialog(&printer, this);
    printDialog.setWindowTitle("Print Playlist");

    if (printDialog.exec() == QDialog::Rejected) {
        return;
    }

    MyTableWidget *tables[] = {ui->playlist1Table, ui->playlist2Table, ui->playlist3Table};
    MyTableWidget *table = tables[whichSlot];

    PlaylistPrintJob job;

    // e.g. "Jokers/2026/Jokers_2026.10.14", "/tracks/patter", "/Apple Music/Second Playlist"
    QStringList parts = relPathInSlot[whichSlot].split('/', Qt::SkipEmptyParts);
    job.name = parts.isEmpty() ? QString("Untitled Playlist") : parts.takeLast();
    if (!parts.isEmpty() && parts.first() == "tracks") {
        parts.first() = "Tracks";
    } else if (!parts.isEmpty() && parts.first() == "Apple Music") {
        // already reads well
    } else if (!relPathInSlot[whichSlot].isEmpty()) {
        parts.prepend("Playlists");
    }
    job.folders = parts;
    job.dateLine = QDate::currentDate().toString("dddd, MMMM d, yyyy");

    for (int i = 0; i < table->rowCount(); i++) {
        PlaylistPrintRow row;

        QTableWidgetItem *pathItem = table->item(i, COLUMN_PATH);
        QString path = (pathItem != nullptr) ? pathItem->text() : QString();
        row.isMarker = isPlaylistMarker(path);

        // the # column paints PLAYLIST_TIPNUMBER_ROLE when it's set, and the line number otherwise (issue #1714)
        if (QTableWidgetItem *numItem = table->item(i, COLUMN_NUMBER)) {
            QVariant tipNumber = numItem->data(PLAYLIST_TIPNUMBER_ROLE);
            if (tipNumber.isValid()) {
                job.tipNumbers = true;
                row.number = tipNumber.toString();
            } else {
                row.number = numItem->text();
            }
        }

        if (const QLabel *label = qobject_cast<const QLabel *>(table->cellWidget(i, COLUMN_TITLE))) {
            readTitleLabel(label, row);
        }
        if (row.title.isEmpty()) {
            static QRegularExpression dotMusicSuffix(SUPPORTED_AUDIO_EXTENSIONS_REGEX, QRegularExpression::CaseInsensitiveOption);
            row.title = path.split('/').last().replace(dotMusicSuffix, "");
        }

        if (QTableWidgetItem *levelsItem = table->item(i, COLUMN_LEVELS)) {
            row.levels = levelsItem->text();
        }
        if (QTableWidgetItem *pitchItem = table->item(i, COLUMN_PITCH)) {
            row.pitch = pitchItem->text();
        }
        if (QTableWidgetItem *tempoItem = table->item(i, COLUMN_TEMPO)) {
            row.tempo = tempoItem->text();
        }

        job.rows.append(row);
    }

    printPlaylist(&printer, job);
}

// ----------------------------------------------
void MainWindow::paletteTitleLabelDoubleClicked(QMouseEvent * e)
{
    Q_UNUSED(e)
    // qDebug() << "SOME PALETTE TITLE FIELD HAS BEEN DOUBLE-CLICKED.";

    // Let's figure out which palette slot has a selected item. THAT is the double-clicked one.
    QTableWidget *playlistTables[3] = {ui->playlist1Table, ui->playlist2Table, ui->playlist3Table};

    for (int i = 0; i < 3; i++) {
        // qDebug() << "LOOK AT SLOT:" << i;
        QTableWidget *theTable = playlistTables[i];

        QItemSelectionModel *selectionModel = theTable->selectionModel();
        QModelIndexList selected = selectionModel->selectedRows();
        int row = -1;

        if (selected.count() == 1) {
            // exactly 1 row was selected (good)
            QModelIndex index = selected.at(0);
            row = index.row();

            // qDebug() << "Table:" << i << ", Row:" << row << " DOUBLE CLICKED";

            QString path = theTable->item(row, COLUMN_PATH)->text();
            // qDebug() << "Path: " << path;

            // pretend we clicked on the tempo label of that row, and let the existing functions do the work...
            handlePlaylistDoubleClick(theTable->item(row, COLUMN_TEMPO));

            break; // break out of the for loop, because we found what was clicked on
        } // else more than 1 row or no rows, just return -1

    }
}

void MainWindow::refreshAllPlaylists() {
    // qDebug() << "Refreshing playlist views, because TAGS visibility changed.";
    // bool tagsAreVisible = ui->actionViewTags->isChecked();

    QTableWidget *playlistTables[3] = {ui->playlist1Table, ui->playlist2Table, ui->playlist3Table};

    // One SELECT for every song, instead of one per row inside setTitleField() (issue #1695)
    QHash<QString, SongSetting> settingsCache;
    songSettings.loadSettingsForAllSongs(settingsCache);

    for (int i = 0; i < 3; i++) {
        // qDebug() << "LOOK AT SLOT:" << i;

        // Tip numbers depend only on which rows are markers, so they're valid for every kind of
        //   slot, and they must be redone here because rows may have just moved (issue #1714)
        updatePlaylistTipNumbers(playlistTables[i]);

        // Apple Music slots store absolute paths outside musicRootPath; re-deriving titles from
        // filenames would overwrite the Apple Music titles (with track numbers, no colons), so
        // their rows are rebuilt from the Apple Music title instead.  They used to be skipped
        // entirely, which left their tags stale after a tag change (issue #1782).
        bool isAppleMusicSlot = relPathInSlot[i].startsWith(APPLE_MUSIC_PATH_PREFIX);

        QTableWidget *theTable = playlistTables[i];

        // This table is visible while we rewrite every title in it, so without this guard each
        //   row we touch re-measures every row.  See palettetablebulkupdate.h (issue #1695).
        PaletteTableBulkUpdate bulk(theTable);

        for (int j = 0; j < theTable->rowCount(); j++) {
            // for each title in the table
            QString relativePath;
            QString PlaylistFileName;
            if (dynamic_cast<QLabel*>(theTable->cellWidget(j, 1)) != nullptr) {
                // QString title = dynamic_cast<QLabel*>(theTable->cellWidget(j, 1))->text(); // don't need this right now...
                QString absPath = theTable->item(j, COLUMN_PATH)->text();
                relativePath = absPath;
                relativePath.replace(musicRootPath, "");

                PlaylistFileName = musicRootPath + PLAYLISTS_PATH_PREFIX + relPathInSlot[i] + CSV_FILE_EXTENSION;
                // qDebug() << "refreshAllPlaylists: relativePath, PlaylistFileName:" << relativePath << PlaylistFileName;

                // Determine if this row should be indented (issue #1547)
                bool shouldIndent = shouldIndentPlaylistRow(theTable, j);

                if (isAppleMusicSlot) {
                    // same arguments loadAppleMusicPlaylistToSlot() uses (setTitleField() adds the Apple symbol)
                    QString appleRelativePath = appleMusicTitleAsRelativePath(absPath);
                    if (appleRelativePath.isEmpty()) {
                        continue;  // don't know its Apple Music title any more, so leave the row alone
                    }
                    setTitleField(theTable, j, appleRelativePath, false, relPathInSlot[i], absPath, shouldIndent, &settingsCache);
                } else {
                    // this is what we want: "/patter/RIV 1180 - Sea Chanty.mp3" "/Users/mpogue/Library/CloudStorage/Box-Box/__squareDanceMusic_Box/playlists/Jokers/2024/Jokers_2024.06.05.csv"
                    QString theCanonicalRelativePath = makeCanonicalRelativePath(relativePath); // display as "LABEL NUM - Title", even if filename is reversed (issue #1665)

                    // A single Apple Music song can be dragged into any slot, not just a slot holding a
                    //   whole Apple Music playlist, so the Apple Music title has to be recovered per ROW.
                    //   Without this, the title set by addPlaylistItemAt() was immediately rebuilt
                    //   from the filename here, e.g. "10 Five Foot Two Eyes of Blue" (issue #1740).
                    QString appleRelativePath = appleMusicTitleAsRelativePath(absPath);
                    if (!appleRelativePath.isEmpty()) {
                        theCanonicalRelativePath = appleRelativePath;
                    }

                    setTitleField(theTable, j, theCanonicalRelativePath, true, PlaylistFileName, relativePath, shouldIndent, &settingsCache);
                }

                // Re-apply loaded-song highlighting (bold+italic) if setTitleField() just replaced it (issue #1601)
                if (theTable->item(j, COLUMN_LOADED) && theTable->item(j, COLUMN_LOADED)->text() == "1") {
                    QLabel *titleLabel = dynamic_cast<QLabel*>(theTable->cellWidget(j, COLUMN_TITLE));
                    if (titleLabel) {
                        QString html = titleLabel->text();
                        html.replace(QRegularExpression("</?b>"), "");
                        html.replace(QRegularExpression("</?i>"), "");
                        titleLabel->setText("<b><i>" + html + "</i></b>");
                    }
                    QFont boldItalic;
                    boldItalic.setBold(true);
                    boldItalic.setItalic(true);
                    if (theTable->item(j, COLUMN_NUMBER)) theTable->item(j, COLUMN_NUMBER)->setFont(boldItalic);
                    if (theTable->item(j, COLUMN_PITCH))  theTable->item(j, COLUMN_PITCH)->setFont(boldItalic);
                    if (theTable->item(j, COLUMN_TEMPO))  theTable->item(j, COLUMN_TEMPO)->setFont(boldItalic);
                }
            }

        }

        // after the titles, because setTitleField() just replaced every title label (issue #1794)
        updatePlaylistDuplicateWarnings(theTable);
    }

    // setTitleField() replaces each title label with a new default-font one, so
    //   restore the user's font size here, where no caller can forget it (issues #1588, #1630)
    adjustFontSizes();
}
