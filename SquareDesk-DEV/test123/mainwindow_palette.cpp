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

// MainWindow: the palette -- the three playlist slots below the song table,
//   their context menu, and adding songs to them.

#include "globaldefines.h"
#include "playlist_constants.h"

#include <QAction>        // for the QActions customTreeWidgetMenuRequested() holds on to
#include <QMenu>
#include <QProcess>
#include <utility>

// Disable warning, see: https://github.com/llvm/llvm-project/issues/48757
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Welaborated-enum-base"
#include "mainwindow.h"
#pragma clang diagnostic pop

#include "ui_mainwindow.h"
#include "mainwindow_internal.h"
#include "utility.h"
#include "tablenumberitem.h"
#include "songlistmodel.h"
#include "mytablewidget.h"

using namespace std;



// ----------------------------------------------------------------------
// load up the palette slots from what was in those slots before...
void MainWindow::reloadPaletteSlots() {
    QString loadThisPlaylist[MAX_PLAYLIST_SLOTS];
    loadThisPlaylist[0] = prefsManager.GetlastPlaylistLoaded();  // "" if no NAMED playlist was loaded
    loadThisPlaylist[1] = prefsManager.GetlastPlaylistLoaded2();
    loadThisPlaylist[2] = prefsManager.GetlastPlaylistLoaded3();

    for (int i = 0; i < MAX_PLAYLIST_SLOTS; i++) {
        if (loadThisPlaylist[i] != "") {
            QString fullPlaylistPath = musicRootPath + "/" + loadThisPlaylist[i] + ".csv";
            if (loadThisPlaylist[i].startsWith("tracks/")) {
                // it's a TRACK FILTER
                fullPlaylistPath.replace("/tracks/", "/Tracks/"); // create fake file path for track filter
            }
            int songCount;
            loadPlaylistFromFileToPaletteSlot(fullPlaylistPath, i, songCount); // load it!

            deleteUntitledSlotCache(i); // this slot has a NAMED playlist, so any leftover autosave is stale (issue #1688)
        } else {
            auto [theTableWidget, theLabel] = getSlotWidgets(i);
            Q_UNUSED(theLabel)
            if (theTableWidget->rowCount() == 0) {
                // The slot is empty (i.e. we're starting up, rather than just re-rendering the slots after a
                //   Preferences change), so bring back the Untitled playlist that was here last time, if any.
                restoreUntitledSlotFromCache(i); // issue #1688
            }
        }
    }

    // Initialize the recent playlists list if it's empty
    QString currentRecentPlaylists = prefsManager.GetlastNPlaylistsLoaded();
    if (currentRecentPlaylists.isEmpty()) {
        QStringList initialRecentPlaylists;

        // Add loaded playlists to the recent list (only real playlists, not tracks or Apple Music)
        for (int i = 0; i < MAX_PLAYLIST_SLOTS; i++) {
            if (loadThisPlaylist[i] == "" ||
                loadThisPlaylist[i].startsWith("tracks/") ||
                loadThisPlaylist[i].startsWith("/Apple Music/")) {
                continue;
            }

            // Remove "playlists/" prefix if present for consistency
            QString relativePath = loadThisPlaylist[i];
            if (relativePath.startsWith("playlists/")) {
                relativePath = relativePath.mid(10); // Remove "playlists/" prefix
            }

            if (!initialRecentPlaylists.contains(relativePath)) {
                initialRecentPlaylists.append(relativePath);
            }
        }

        // Save the initial recent playlists list
        if (!initialRecentPlaylists.isEmpty()) {
            QString initialRecentPlaylistsString = initialRecentPlaylists.join(";");
            prefsManager.SetlastNPlaylistsLoaded(initialRecentPlaylistsString);
        }
    }
}


// --------------
// Asks what to do about an unsaved 'Untitled playlist' that is about to be REPLACED by something else
//   being loaded into its slot.  Returns false iff the user cancelled (so don't replace it).
// NOTE: this is no longer called at quit time, or when the music directory changes.  In both of those
//   cases the Untitled playlist is autosaved and comes back by itself, so there's nothing to ask about.
bool MainWindow::maybeSavePlaylist(int whichSlot) {
    if (!slotModified[whichSlot]) {
        // slot has not been modified
//        qDebug() << "SLOT HAS NOT BEEN MODIFIED" << whichSlot;
        return true; // all is well
    }

    if (relPathInSlot[whichSlot] != "") {
        // slot has a named something in it
//        qDebug() << "SLOT HAS A NAMED SOMETHING IN IT" << whichSlot << relPathInSlot[whichSlot];
        return true; // all is well
    }

    QMessageBox msgBox;
    msgBox.setText(QString("The 'Untitled playlist' in slot ") + QString::number(whichSlot + 1) + " has been modified.");
    msgBox.setIcon(QMessageBox::Warning);
    msgBox.setInformativeText("It will be replaced by what you're loading into that slot. Do you want to save your changes first?");
    msgBox.setStandardButtons(QMessageBox::Save | QMessageBox::Discard | QMessageBox::Cancel);
    msgBox.setDefaultButton(QMessageBox::Save);
    int ret = msgBox.exec();

    switch (ret) {

        case QMessageBox::Save:
            saveSlotAsPlaylist(whichSlot); // Save As it gives it a name
            return true; // all is well

        case QMessageBox::Cancel:
            //            qDebug() << "User clicked CANCEL, returning FALSE";
            return false; // STOP THE QUIT!

        default:
            //            qDebug() << "DEFAULT (DISCARD)";
            deleteUntitledSlotCache(whichSlot); // user threw it away on purpose, so don't restore it later (issue #1688)
            break;
    }

    //    qDebug() << "RETURNING TRUE, ALL IS WELL.";
    return true;
}


void MainWindow::on_toggleShowPaletteTables_toggled(bool checked)
{
    Q_UNUSED(checked)
}

// ===============================================
void MainWindow::customPlaylistMenuRequested(QPoint pos) {
    Q_UNUSED(pos)

    QMenu *plMenu = new QMenu(this);

    plMenu->setProperty("theme", currentThemeString);

    int whichSlot = 0;
    MyTableWidget *theTableWidget = ui->playlist1Table;

    if (sender()->objectName() == "playlist2Label") {
        whichSlot = 1;
        theTableWidget = ui->playlist2Table;
    } else if (sender()->objectName() == "playlist3Label") {
        whichSlot = 2;
        theTableWidget = ui->playlist3Table;
    }

    plMenu->addAction(QString("Load Playlist..."), // to THIS slot
                      [whichSlot, this]() {
                          Q_UNUSED(this)
                          loadPlaylistFromFileToSlot(whichSlot);
                      }
                      );

    // Add "Load Recent Playlist" submenu
    QString recentPlaylistsString = prefsManager.GetlastNPlaylistsLoaded();
    if (!recentPlaylistsString.isEmpty()) {
        QStringList recentPlaylists = recentPlaylistsString.split(";", Qt::SkipEmptyParts);

        // Prune entries whose files no longer exist (issue #1584)
        QStringList existingPlaylists;
        for (const QString &relativePath : recentPlaylists) {
            if (!relativePath.isEmpty()) {
                QString fullPath = musicRootPath + "/playlists/" + relativePath + ".csv";
                if (QFile::exists(fullPath))
                    existingPlaylists.append(relativePath);
            }
        }
        if (existingPlaylists.size() < recentPlaylists.size())
            prefsManager.SetlastNPlaylistsLoaded(existingPlaylists.join(";"));

        if (!existingPlaylists.isEmpty()) {
            QMenu *recentMenu = new QMenu("Load Recent Playlist", this);
            recentMenu->setProperty("theme", currentThemeString);

            for (const QString &relativePath : existingPlaylists) {
                recentMenu->addAction(relativePath, [this, whichSlot, relativePath]() {
                    QString fullPath = musicRootPath + "/playlists/" + relativePath + ".csv";
                    int songCount;
                    if (loadPlaylistFromFileToPaletteSlot(fullPath, whichSlot, songCount)) {
                        updateRecentPlaylistsList(fullPath);
                    }
                });
            }

            plMenu->addMenu(recentMenu);

            // Add "Clear Recent Playlists" menu item (only when there are recent playlists)
            plMenu->addAction(QString("Clear Recent Playlists"), [this]() {
                prefsManager.SetlastNPlaylistsLoaded("");
            });
        }
    }

    if (relPathInSlot[whichSlot] != "" &&
            !relPathInSlot[whichSlot].startsWith("/tracks/") &&
            !relPathInSlot[whichSlot].startsWith("/Apple Music/")
            ) {
        // context menu only available if something is actually in this slot

        // PLAYLIST IS IN SLOT ---------
        QString playlistFilePath = musicRootPath + "/playlists/" + relPathInSlot[whichSlot] + ".csv";
        QString playlistShortName = playlistFilePath.split('/').last().replace(".csv","");

//        qDebug() << "customPlaylistMenuRequested:" << playlistFilePath << playlistShortName << relPathInSlot[whichSlot];

        plMenu->addAction(QString("Save Playlist As..."), // from THIS slot
                          [whichSlot, this]() {
                              Q_UNUSED(this)
                              // qDebug() << "Save Playlist As..." << whichSlot;
                              saveSlotAsPlaylist(whichSlot);
                          }
                          );

        plMenu->addAction(QString("Print Playlist..."), // to THIS slot
                          [whichSlot, this]() {
                              Q_UNUSED(this)
                              // qDebug() << "Print Playlist..." << whichSlot;
                              printPlaylistFromSlot(whichSlot);
                          }
                          );

        plMenu->addSeparator();

        plMenu->addAction(QString("Edit '%1' in text editor").arg(relPathInSlot[whichSlot]),
                          [playlistFilePath]() {
#if defined(Q_OS_MAC)
                              QStringList args;
                              args << "-e";
                              args << "tell application \"TextEdit\"";
                              args << "-e";
                              args << "activate";
                              args << "-e";
                              args << "open POSIX file \"" + playlistFilePath + "\"";
                              args << "-e";
                              args << "end tell";

                              //    QProcess::startDetached("osascript", args);

                              // same as startDetached, but suppresses output from osascript to console
                              //   as per: https://www.qt.io/blog/2017/08/25/a-new-qprocessstartdetached
                              QProcess process;
                              process.setProgram("osascript");
                              process.setArguments(args);
                              process.setStandardOutputFile(QProcess::nullDevice());
                              process.setStandardErrorFile(QProcess::nullDevice());
                              qint64 pid;
                              process.startDetached(&pid);
#endif
                          });

        // NOTE: RELOAD DOESN'T GET BACK TO THE ORIGINAL STATE, IF A SONG WAS LOADED FROM THAT PLAYLIST.
        //  SO, I AM DISABLING THIS FOR NOW.  IT WAS ONLY USED FOR ONE USE CASE:
        //  MANUAL EDITING THE FILE VIA "EDIT IN TEXT EDITOR", and THEN HIT RELOAD.
        //  SINCE MANUAL EDITING IS INFREQUENT, JUST RESTART THE APP TO GET BACK TO A KNOWN STATE.
//         plMenu->addAction(QString("Reload '%1'").arg(relPathInSlot[whichSlot]),
//                           [this, playlistFilePath, whichSlot]() {
// //                              qDebug() << "RELOAD PLAYLIST: " << playlistFilePath;
//                               int songCount;
//                               this->loadPlaylistFromFileToPaletteSlot(playlistFilePath, whichSlot, songCount);
//                           });

        plMenu->addSeparator();

        plMenu->addAction(QString("Remove from Palette"),
                          [this, whichSlot]() {
                              saveSlotNow(whichSlot);  // if modified, save it now
                              clearSlot(whichSlot);    // clear table and label, mark not modified, and no relPath
                              switch (whichSlot) {
                                  case 0: prefsManager.SetlastPlaylistLoaded(""); break;
                                  case 1: prefsManager.SetlastPlaylistLoaded2(""); break;
                                  case 2: prefsManager.SetlastPlaylistLoaded3(""); break;
                                  default: break;
                              }
                          }
                          );


    } else {
        // NOTHING OR TRACKS FILTER OR APPLE MUSIC IS IN SLOT ---------

        // if (!relPathInSlot[whichSlot].startsWith("/tracks/")) {
        if (relPathInSlot[whichSlot] == "") {
            // it's an UNTITLED PLAYLIST ---------
            int playlistRowCount = theTableWidget->rowCount();

            if (playlistRowCount > 0 ) {
                plMenu->addAction(QString("Save 'Untitled playlist' As..."),
                                  [whichSlot, this]() {
                                      Q_UNUSED(this)
//                                      qDebug() << "SAVE AS..." << whichSlot;
                                      saveSlotAsPlaylist(whichSlot);
                                  }
                                  );
            }
            if (theTableWidget->rowCount() > 0) {
                plMenu->addSeparator();

                plMenu->addAction(QString("Remove All Songs from 'Untitled playlist'"),
                                  [this, whichSlot]() {
                                      // removes without asking to save it
                                      clearSlot(whichSlot);    // then clear out the slot, mark not modified, and no relPathInSlot
                                  }
                                  );
            }
        } else if (relPathInSlot[whichSlot].startsWith("/Apple Music/")) {
            // IT'S AN APPLE MUSIC FILTER
            int playlistRowCount = theTableWidget->rowCount();

            // NOT NEEDED: just multiple select the Apple Music songs, and drag to an Untitled Playlist, then Right-click Save As...
            // if (playlistRowCount > 0 ) {
            //     plMenu->addAction(QString("Save Apple Music List As SquareDesk Playlist..."),
            //                       [whichSlot, this]() {
            //                           Q_UNUSED(this)
            //                           qDebug() << "TBD: SAVE APPLE MUSIC AS SQUAREDESK PLAYLIST..." << whichSlot;
            //                           // saveSlotAsPlaylist(whichSlot);
            //                       }
            //                       );
            // }
            // plMenu->addSeparator();

            if (playlistRowCount > 0 ) {
                plMenu->addAction(QString("Update Apple Music List from Apple Music"),
                                  [whichSlot, this]() {
                                      Q_UNUSED(this)
                                      // qDebug() << "Update Apple Music List from Apple Music" << whichSlot;
                                      if (prefsManager.GetenableAppleMusic()) {
#ifdef OLDAPPLEMUSICPLAYLISTS
                                          getAppleMusicPlaylists(); // update from Apple Music
#endif
#ifdef NEWAPPLEMUSICINTEGRATION
                                          getAppleMusicInfo(); // update from Apple Music
#endif
                                      }
                                      // saveSlotAsPlaylist(whichSlot);
                                      // now filter into the table
                                      int songCount;
                                      loadPlaylistFromFileToPaletteSlot(relPathInSlot[whichSlot], whichSlot, songCount);
                                  }
                                  );
            }
            plMenu->addSeparator();

            plMenu->addAction(QString("Remove from Palette"),
                              [this, whichSlot]() {
                                  saveSlotNow(whichSlot);  // save contents of that slot, if it was modified
                                  clearSlot(whichSlot);    // then clear out the slot, mark not modified, and no relPathInSlot

                                  // and do NOT reload this slot when app starts
                                  switch (whichSlot) {
                                      case 0: prefsManager.SetlastPlaylistLoaded(""); break;
                                      case 1: prefsManager.SetlastPlaylistLoaded2(""); break;
                                      case 2: prefsManager.SetlastPlaylistLoaded3(""); break;
                                      default: break;
                                  }
                              }
                              );

        } else {
            // it's a TRACK filter ------------
            plMenu->addSeparator();

            plMenu->addAction(QString("Remove from Palette"),
                              [this, whichSlot]() {
                                  saveSlotNow(whichSlot);  // save contents of that slot, if it was modified
                                  clearSlot(whichSlot);    // then clear out the slot, mark not modified, and no relPathInSlot

                                  // and do NOT reload this slot when app starts
                                  switch (whichSlot) {
                                      case 0: prefsManager.SetlastPlaylistLoaded(""); break;
                                      case 1: prefsManager.SetlastPlaylistLoaded2(""); break;
                                      case 2: prefsManager.SetlastPlaylistLoaded3(""); break;
                                      default: break;
                                  }
                              }
                              );
        }
    }

    plMenu->addSeparator();

    // Add "New From Template" submenu (issue #1629)
    QMenu *newFromTemplateMenu = new QMenu("New Playlist From Template", this);
    newFromTemplateMenu->setProperty("theme", currentThemeString);

    QString templatesDirPath = musicRootPath + "/playlists/templates";
    QDir templatesDir(templatesDirPath);
    QStringList templateFiles = templatesDir.entryList(QStringList("*.csv"), QDir::Files | QDir::NoSymLinks, QDir::Name);

    if (templateFiles.isEmpty()) {
        QAction *noTemplatesAction = newFromTemplateMenu->addAction("(no templates found)");
        noTemplatesAction->setEnabled(false);
    } else {
        for (const QString &templateFile : templateFiles) {
            QString templateName = templateFile;
            templateName.replace(CSV_FILE_EXTENSION, "");
            QString templateFullPath = templatesDirPath + "/" + templateFile;
            newFromTemplateMenu->addAction(templateName, [this, whichSlot, templateFullPath]() {
                loadTemplateToSlot(templateFullPath, whichSlot);
            });
        }
    }

    plMenu->addMenu(newFromTemplateMenu);

    // Add "Save As Template..." action (issue #1629)
    QAction *saveAsTemplateAction = plMenu->addAction(QString("Save Playlist As Template..."), [whichSlot, this]() {
        saveSlotAsTemplate(whichSlot);
    });
    saveAsTemplateAction->setEnabled(theTableWidget->rowCount() > 0);

    plMenu->popup(QCursor::pos());
    plMenu->exec();

    // delete(plMenu);
}

void MainWindow::on_playlist1Table_itemSelectionChanged()
{
//    qDebug() << "playlist1Table_itemSelectionChanged";

    ui->playlist2Table->blockSignals(true);
    ui->playlist3Table->blockSignals(true);

    ui->playlist2Table->clearSelection();
    ui->playlist3Table->clearSelection();

    ui->playlist2Table->blockSignals(false);
    ui->playlist3Table->blockSignals(false);

    // ------
    ui->songTable->blockSignals(true);

    ui->songTable->clearSelection();

    ui->songTable->blockSignals(false);

    // ------
    QItemSelectionModel *selectionModel = ui->playlist1Table->selectionModel();
    QModelIndexList selected = selectionModel->selectedRows();
    int row = -1;

    if (selected.count() == 1) {
        // exactly 1 row was selected (good)
        QModelIndex index = selected.at(0);
        row = index.row();
    } // else more than 1 row or no rows, just return -1

    if (row >= 0) {
//        qDebug() << "playlist1 selection changed to: " << row << ui->playlist1Table->item(row, 1)->text();
    }
}

void MainWindow::on_playlist2Table_itemSelectionChanged()
{
//    qDebug() << "playlist2Table_itemSelectionChanged";
    ui->playlist1Table->blockSignals(true);
    ui->playlist3Table->blockSignals(true);

    ui->playlist1Table->clearSelection();
    ui->playlist3Table->clearSelection();

    ui->playlist1Table->blockSignals(false);
    ui->playlist3Table->blockSignals(false);

    // ------
    ui->songTable->blockSignals(true);

    ui->songTable->clearSelection();

    ui->songTable->blockSignals(false);

    // ------
    QItemSelectionModel *selectionModel = ui->playlist2Table->selectionModel();
    QModelIndexList selected = selectionModel->selectedRows();
    int row = -1;

    if (selected.count() == 1) {
        // exactly 1 row was selected (good)
        QModelIndex index = selected.at(0);
        row = index.row();
    } // else more than 1 row or no rows, just return -1

    if (row >= 0) {
//        qDebug() << "playlist2 selection changed to: " << row << ui->playlist2Table->item(row, 1)->text();
    }
}

void MainWindow::on_playlist3Table_itemSelectionChanged()
{
//    qDebug() << "playlist3Table_itemSelectionChanged";
    ui->playlist1Table->blockSignals(true);
    ui->playlist2Table->blockSignals(true);

    ui->playlist1Table->clearSelection();
    ui->playlist2Table->clearSelection();

    ui->playlist1Table->blockSignals(false);
    ui->playlist2Table->blockSignals(false);

    // ------
    ui->songTable->blockSignals(true);

    ui->songTable->clearSelection();

    ui->songTable->blockSignals(false);

    // ------
    QItemSelectionModel *selectionModel = ui->playlist3Table->selectionModel();
    QModelIndexList selected = selectionModel->selectedRows();
    int row = -1;

    if (selected.count() == 1) {
        // exactly 1 row was selected (good)
        QModelIndex index = selected.at(0);
        row = index.row();
    } // else more than 1 row or no rows, just return -1

    if (row >= 0) {
//        qDebug() << "playlist3 selection changed to: " << row << ui->playlist3Table->item(row, 1)->text();
    }
}

// -----------------------------------------------
void MainWindow::addPlaylistItemsToBottom(int whichSlot) { // slot is 0 - 2

    qDebug() << "playlistItemToBottom:" << whichSlot;

    // DDD(relPathInSlot[0])
    // DDD(relPathInSlot[1])
    // DDD(relPathInSlot[2])

    MyTableWidget *theTableWidget;
    QString PlaylistFileName = "foobar";
    switch (whichSlot) {
        case 0: theTableWidget = ui->playlist1Table; break;
        case 1: theTableWidget = ui->playlist2Table; break;
        case 2: theTableWidget = ui->playlist3Table; break;
    }

    // ------------------------------------------------------------------------------------
    for (const auto &mi : ui->songTable->selectionModel()->selectedRows()) {
        int row = mi.row();  // this is the actual row number of each selected row
        // qDebug() << "ROW ADD TO BOTTOM:" << row;

        QString theFullPath = ui->songTable->item(row, kPathCol)->data(Qt::UserRole).toString();
        // qDebug() << "playlistItemToBottom will add THIS: " << whichSlot << theFullPath;

        if (ui->songTable->isRowHidden(row)) {
            // qDebug() << "SLOT " << whichSlot << ", ROW" << row << "IS HIDDEN: " << theFullPath;
            continue;
        } else {
            // qDebug() << "SLOT " << whichSlot << ", ROW" << row << "WILL BE ADDED: " << theFullPath;
        }

        // make a new row, after all the other ones
        theTableWidget->insertRow(theTableWidget->rowCount()); // always make a new row
        int songCount = theTableWidget->rowCount();

        // # column
        QTableWidgetItem *num = new TableNumberItem(QString::number(songCount)); // use TableNumberItem so that it sorts numerically
        theTableWidget->setItem(songCount-1, 0, num);

        // TITLE column
        QString theRelativePath = theFullPath;
        QString absPath = theFullPath; // already is fully qualified

        theRelativePath.replace(musicRootPath, "");
        QString theCanonicalRelativePath = makeCanonicalRelativePath(theRelativePath); // display as "LABEL NUM - Title", even if filename is reversed (issue #1665)
        setTitleField(theTableWidget, songCount-1, theCanonicalRelativePath, true, PlaylistFileName, theRelativePath); // whichTable, whichRow, fullPath, bool isPlaylist, PlaylistFilename (for errors)

        // LEVELS column
        QTableWidgetItem *lev = new QTableWidgetItem(songLevelsByPath.value(absPath, ""));
        lev->setTextAlignment(Qt::AlignCenter);
        theTableWidget->setItem(songCount-1, COLUMN_LEVELS, lev);

        // PITCH column
        QString thePitch = ui->songTable->item(row, kPitchCol)->text();
        QTableWidgetItem *pit = new QTableWidgetItem(thePitch);
        theTableWidget->setItem(songCount-1, COLUMN_PITCH, pit);

        // TEMPO column
        QString theTempo = ui->songTable->item(row, kTempoCol)->text();
        QTableWidgetItem *tem = new QTableWidgetItem(theTempo);
        theTableWidget->setItem(songCount-1, COLUMN_TEMPO, tem);

        // PATH column
        QTableWidgetItem *fullPath = new QTableWidgetItem(absPath); // full ABSOLUTE path
        theTableWidget->setItem(songCount-1, COLUMN_PATH, fullPath);

        // LOADED column
        QTableWidgetItem *loaded = new QTableWidgetItem("");
        theTableWidget->setItem(songCount-1, COLUMN_LOADED, loaded);

        theTableWidget->resizeColumnToContents(COLUMN_NUMBER); // FIX: perhaps only if this is the first row?
    //    theTableWidget->resizeColumnToContents(COLUMN_PITCH);
    //    theTableWidget->resizeColumnToContents(COLUMN_TEMPO);
    }

    updatePlaylistTipNumbers(theTableWidget); // issue #1714
    updatePlaylistDuplicateWarnings(theTableWidget); // issue #1794
    updatePlaylistCurrentLevels(theTableWidget); // issue #1803

    QTimer::singleShot(250, [theTableWidget]{
        // NOTE: We have to do it this way with a single-shot timer, because you can't scroll immediately to a new item, until it's been processed
        //   after insertion by the table.  So, there's a delay.  Yeah, this is kludgey, but it works.

        // theTableWidget->selectRow(songCount-1); // for some reason this has to be here, or it won't scroll all the way to the bottom.
        // theTableWidget->scrollToItem(theTableWidget->item(songCount-1,1), QAbstractItemView::PositionAtCenter); // ensure that the new item is visible

        // same thing, but without forcing us to select the last item in the playlist
        theTableWidget->verticalScrollBar()->setSliderPosition(theTableWidget->verticalScrollBar()->maximum());
        });

    slotModified[whichSlot] = true;
    saveSlotNow(whichSlot);
    // playlistSlotWatcherTimer->start(std::chrono::seconds(10)); // no need for this now, it's immediate

    // DDD(relPathInSlot[0])
    // DDD(relPathInSlot[1])
    // DDD(relPathInSlot[2])
}

// -----------------------------------------------
void MainWindow::addPlaylistItemToBottom(int whichSlot, QString title, QString thePitch, QString theTempo, QString theFullPath, QString isLoaded) { // slot is 0 - 2

    Q_UNUSED(title)
    Q_UNUSED(isLoaded)

    MyTableWidget *theTableWidget;
    QString PlaylistFileName = "foobar";
    switch (whichSlot) {
        default:
        case 0: theTableWidget = ui->playlist1Table; break;
        case 1: theTableWidget = ui->playlist2Table; break;
        case 2: theTableWidget = ui->playlist3Table; break;
    }

    // make a new row, after all the other ones
    theTableWidget->insertRow(theTableWidget->rowCount()); // always make a new row
    int songCount = theTableWidget->rowCount();

    // # column
    QTableWidgetItem *num = new TableNumberItem(QString::number(songCount)); // use TableNumberItem so that it sorts numerically
    theTableWidget->setItem(songCount-1, 0, num);

    // TITLE column
    QString theRelativePath = theFullPath;
    QString absPath = theFullPath; // already is fully qualified

    theRelativePath.replace(musicRootPath, "");
    QString theCanonicalRelativePath = makeCanonicalRelativePath(theRelativePath); // display as "LABEL NUM - Title", even if filename is reversed (issue #1665)
    setTitleField(theTableWidget, songCount-1, theCanonicalRelativePath, true, PlaylistFileName, theRelativePath); // whichTable, whichRow, fullPath, bool isPlaylist, PlaylistFilename (for errors)

    // LEVELS column
    QTableWidgetItem *lev2 = new QTableWidgetItem(songLevelsByPath.value(absPath, ""));
    lev2->setTextAlignment(Qt::AlignCenter);
    theTableWidget->setItem(songCount-1, COLUMN_LEVELS, lev2);

    // PITCH column
    QTableWidgetItem *pit = new QTableWidgetItem(thePitch);
    theTableWidget->setItem(songCount-1, COLUMN_PITCH, pit);

    // TEMPO column
    QTableWidgetItem *tem = new QTableWidgetItem(theTempo);
    theTableWidget->setItem(songCount-1, COLUMN_TEMPO, tem);

    // PATH column
    QTableWidgetItem *fullPath = new QTableWidgetItem(absPath); // full ABSOLUTE path
    theTableWidget->setItem(songCount-1, COLUMN_PATH, fullPath);

    // LOADED column
    QTableWidgetItem *loaded = new QTableWidgetItem("");
    theTableWidget->setItem(songCount-1, COLUMN_LOADED, loaded);

    theTableWidget->resizeColumnToContents(COLUMN_NUMBER); // FIX: perhaps only if this is the first row?
    updatePlaylistTipNumbers(theTableWidget); // issue #1714
    updatePlaylistDuplicateWarnings(theTableWidget); // issue #1794
    updatePlaylistCurrentLevels(theTableWidget, absPath); // just the added song's rows (issue #1803)
//    theTableWidget->resizeColumnToContents(COLUMN_PITCH);
//    theTableWidget->resizeColumnToContents(COLUMN_TEMPO);

    QTimer::singleShot(250, [theTableWidget]{
        // NOTE: We have to do it this way with a single-shot timer, because you can't scroll immediately to a new item, until it's been processed
        //   after insertion by the table.  So, there's a delay.  Yeah, this is kludgey, but it works.

        // theTableWidget->selectRow(songCount-1); // for some reason this has to be here, or it won't scroll all the way to the bottom.
        // theTableWidget->scrollToItem(theTableWidget->item(songCount-1,1), QAbstractItemView::PositionAtCenter); // ensure that the new item is visible

        // same thing, but without forcing us to select the last item in the playlist
        theTableWidget->verticalScrollBar()->setSliderPosition(theTableWidget->verticalScrollBar()->maximum());
        });

    slotModified[whichSlot] = true;
    // playlistSlotWatcherTimer->start(std::chrono::seconds(10));  // no need for this, it's immediate now
    saveSlotNow(whichSlot);
}
