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

// MainWindow: the tree on the left of the Music tab (Tracks, Playlists, Apple Music)
//   and its context menu.

#include "globaldefines.h"
#include "playlist_constants.h"

#include <QAction>        // for the QActions customTreeWidgetMenuRequested() holds on to
#include <QMenu>
#include <QTreeWidgetItemIterator>  // updateTreeWidget() walks the tree to save/restore its state (issue #1774)
#include <utility>

// Disable warning, see: https://github.com/llvm/llvm-project/issues/48757
#pragma clang diagnostic push
#pragma clang diagnostic ignored "-Welaborated-enum-base"
#include "mainwindow.h"
#pragma clang diagnostic pop

#include "ui_mainwindow.h"
#include "mainwindow_internal.h"
#include "utility.h"

using namespace std;



// Add one hierarchical playlist name, e.g. "Jokers/2024/Jokers_2024.01.12", to the treeWidget
//   underneath the given top-level item, creating whatever folder items along the way aren't
//   there yet, and returning the leaf item so the caller can hang a tooltip on it.
// Shared by the Playlists and the Apple Music sections (issue #1751): they build identical
//   hierarchies, and differ only in which root item they hang from and where the names came from.
static QTreeWidgetItem *addPlaylistToTree(QTreeWidgetItem *rootItem, const QString &hierName)
{
    const QStringList parts = hierName.split("/");

    QTreeWidgetItem *parentItem = rootItem;
    for (int i = 0; i < parts.size() - 1; ++i) { // every part but the last is a folder
        QTreeWidgetItem *folderItem = nullptr;
        for (int j = 0; j < parentItem->childCount(); ++j) {
            if (parts[i] == parentItem->child(j)->text(0)) {
                folderItem = parentItem->child(j); // this folder is already here, from a sibling playlist
                break;
            }
        }

        if (folderItem == nullptr) {
            folderItem = new QTreeWidgetItem(parentItem);
            folderItem->setText(0, parts[i]);
        }

        parentItem = folderItem;
    }

    QTreeWidgetItem *leafItem = new QTreeWidgetItem(parentItem);
    leafItem->setText(0, parts.last());
    return leafItem;
}

// The slash-separated path of a treeWidget item, e.g. "Apple Music/Flor/Christmas", used to
//   find the same item again after updateTreeWidget() rebuilds the tree (issue #1774).
static QString treeItemPath(const QTreeWidgetItem *item)
{
    QString path = item->text(0);
    for (const QTreeWidgetItem *parent = item->parent(); parent != nullptr; parent = parent->parent()) {
        path = parent->text(0) + "/" + path;
    }
    return path;
}

// Remember which treeWidget items are expanded, in treeWidgetExpandedPaths and in the prefs, so
//   that updateTreeWidget() can put them back after a rebuild, and so they survive a restart
//   (issue #1774).  Called whenever the user expands or collapses an item.
void MainWindow::saveTreeWidgetExpandedPaths() {
    if (rebuildingTreeWidget) {
        return; // updateTreeWidget() is expanding/collapsing items itself, from treeWidgetExpandedPaths
    }

    // Keep what we know about any top-level section that isn't in the tree right now (e.g. Apple
    //   Music while it's turned off), so that it comes back the way the user left it.
    QSet<QString> topLevelTexts;
    for (int i = 0; i < ui->treeWidget->topLevelItemCount(); ++i) {
        topLevelTexts.insert(ui->treeWidget->topLevelItem(i)->text(0));
    }
    QSet<QString> expandedPaths;
    for (const QString &path : std::as_const(treeWidgetExpandedPaths)) {
        if (!topLevelTexts.contains(path.section("/", 0, 0))) {
            expandedPaths.insert(path);
        }
    }

    for (QTreeWidgetItemIterator it(ui->treeWidget); *it; ++it) {
        if ((*it)->isExpanded()) {
            expandedPaths.insert(treeItemPath(*it));
        }
    }

    treeWidgetExpandedPaths = expandedPaths;

    QStringList sortedPaths(expandedPaths.begin(), expandedPaths.end());
    sortedPaths.sort();
    prefsManager.SettreeWidgetExpandedPaths(sortedPaths.join("\n") + "\n"); // trailing newline: "all collapsed" must not look unset
}


// The top-level items (Tracks, Playlists, Apple Music) are section headings, not things to pick:
//   small, spaced-out capitals in a muted gray that reads in both themes.  Only the LOOK changes;
//   their text, which the code matches on, stays as it is.
static void styleTreeSection(QTreeWidgetItem *item)
{
    QFont f = item->font(0);
    f.setCapitalization(QFont::AllUppercase);
    f.setLetterSpacing(QFont::AbsoluteSpacing, 0.8);
    f.setWeight(QFont::DemiBold);
    if (f.pointSizeF() > 0) {
        f.setPointSizeF(f.pointSizeF() - 1.5);
    }
    item->setFont(0, f);
    item->setForeground(0, QBrush(QColor("#808890")));
    item->setIcon(0, QIcon()); // a heading needs no picture; the old colored icons were the loudest thing in the sidebar
}

void MainWindow::updateTreeWidget() {

    // updateTreeWidget() throws the whole tree away and rebuilds it, so the items the user had
    //   expanded (treeWidgetExpandedPaths) and the one that was highlighted are put back at the
    //   bottom.  Without this, every rebuild (Prefs OK, a FileWatcher rescan, saving or deleting a
    //   playlist, Resync with Apple Music) collapsed the Apple Music section and every playlist
    //   folder, and lost the highlight (issue #1774).
    rebuildingTreeWidget = true;
    QString previousCurrentPath;
    if (ui->treeWidget->currentItem() != nullptr) {
        previousCurrentPath = treeItemPath(ui->treeWidget->currentItem());
    }

    // updateTreeWidget always rescans for playlists, so we need to clear pathStackPlaylists here.
    pathStackPlaylists->clear();
    // but do NOT clear pathStackNewApplePlaylists, which has a cache of the tracks from new Apple Music playlists

    // GET LIST OF TYPES AND POPULATE TREEWIDGET > TRACKS -------------
    QListIterator<QString> iter(*pathStack); // Tracks = search thru music (MP3, M4A) files

    QStringList types;

    while (iter.hasNext()) {
        QString s = iter.next();
        QString type1 = (s.replace(musicRootPath + "/", "").split("/"))[0];
        QStringList sl1 = type1.split("#!#");
        QString theType = sl1[0];  // the type (of original pathname, before following aliases)

        if (theType != "" && theType != "lyrics" && !theType.contains("$!$")) {  // screen OUT the Apple Music entries
//            types[theType] += 1;
            types.append(theType);
        }
    }

    types.removeDuplicates();
    types.sort(Qt::CaseInsensitive);  // sort them


    QTreeWidgetItem *tracksItem = new QTreeWidgetItem();
    tracksItem->setText(0, kCharStarStringTracks);
//    tracksItem->setIcon(0, QIcon(":/graphics/darkiTunes.png"));
    tracksItem->setIcon(0, QIcon(":/graphics/icons8-musical-note-60.png"));

//    QMapIterator<QString, int> i(types);
    QStringListIterator i(types);
    while (i.hasNext()) {
        QString s = i.next();
        QTreeWidgetItem *trackTypeItem = new QTreeWidgetItem(tracksItem); // child of tracksItem
//        trackTypeItem->setText(0, i.key());
        trackTypeItem->setText(0, s);
    }

    ui->treeWidget->clear();
    ui->treeWidget->insertTopLevelItem(0, tracksItem);
    styleTreeSection(tracksItem);

    // --------------------------------------------------------------------
    // GET LIST OF LOCAL PLAYLISTS AND POPULATE TREEWIDGET > PLAYLISTS ----------
    QStringList playlists;

    QDirIterator it(musicRootPath + "/playlists", QStringList() << "*.csv", QDir::Files, QDirIterator::Subdirectories | QDirIterator::FollowSymlinks);

    while(it.hasNext()) {
        QString thePath = it.next().replace(musicRootPath + "/", "");
        QString theType = (thePath.split("/"))[0];


        if (theType == "playlists") {
            QString thePath2 = thePath.replace("playlists/", "");
            if (thePath2.endsWith("csv") && !thePath2.startsWith("templates/")) {
                playlists.append(thePath2.replace(".csv", ""));
            }
        }
    }

    playlists.sort(Qt::CaseInsensitive);

    // NOTE: Apple Music playlists used to be merged into this list, so that they showed up under
    //   Playlists with an Apple symbol in front of each name to tell them apart.  They have their
    //   own top-level item now, built further down from their own pathStack (issue #1751), so
    //   Playlists holds local SquareDesk playlists and nothing else.

    // top level Playlists item with icon
    QTreeWidgetItem *playlistsItem = new QTreeWidgetItem();
    playlistsItem->setText(0, kCharStarStringPlaylists);
//    playlistsItem->setIcon(0, QIcon(":/graphics/darkPlaylists.png"));
    playlistsItem->setIcon(0, QIcon(":/graphics/icons8-menu-64.png"));
    ui->treeWidget->addTopLevelItem(playlistsItem);  // add this one to the tree
    styleTreeSection(playlistsItem);

    // insert filenames
    for (const auto &fileName : std::as_const(playlists))
    {
        addPlaylistToTree(playlistsItem, fileName);
    }

    // Now, find all of the playlist entries, and stick the songs into the pathStack without Greek Xi
    //   (the old entries are gone: pathStackPlaylists was cleared at the top of this function)
    for (const auto &fileName : std::as_const(playlists)) {

        QString fullPathName = musicRootPath + "/playlists/" + fileName + ".csv";
        QFile file(fullPathName);
        if (file.open(QIODevice::ReadOnly | QIODevice::Text)) {
            QTextStream in(&file);
            QString line;

            // header
            line = in.readLine();
            if (line == "relpath,pitch,tempo") {
            } else {
                continue; // skip playlists whose format we do not understand
            }

            int currentLineNumber = 1;
            while (!in.atEnd()) {
                line = in.readLine();
                QStringList SL = parseCSV(line);
                // relpath,pitch,tempo
                if (SL.length() != 3) {
                    continue; // ignore lines that don't parse to exactly 3 fields
                }
                QString relpath = SL[0];
                QString fullPath = musicRootPath + relpath;
                // QStringList relPathSplit = relpath.split("/");
                // int lastIndex = relPathSplit.size() - 1;
                QString extraZero = (currentLineNumber < 10 ? "0" : "");   // playlists can contain line numbers up to 99 == 01, 02, ... 10, 11, ... 99
                extraZero        += (currentLineNumber < 100 ? "0" : "");  // playlists can contain line numbers up to 999 == 001, 002, ... 099, 100, ... 999
                // relPathSplit[lastIndex] = extraZero + QString::number(currentLineNumber++)  + " - " + relPathSplit[lastIndex];
                // QString revisedrelpath = relPathSplit.join("/");
                // QString revisedFullPath = musicRootPath + revisedrelpath;
                QString pitch = SL[1];
                QString tempo = SL[2];
                // e.g. "SquareDeskPlaylistName%!%pitch,tempo,currentPlaylistLineNumber#!#FullPathname"
                QString pathStackEntry = fileName + "%!%" + pitch + "," + tempo + "," + extraZero + QString::number(currentLineNumber++) + "#!#" + fullPath;
                pathStackPlaylists->append(pathStackEntry);
            }

            file.close();
        } else {
            // Handle file opening error
        }

    }

    // --------------------------------------------------------------------
    // GET LIST OF PLAYLISTS AND POPULATE TREEWIDGET > APPLE MUSIC ----------
    // Apple Music playlists get their own top-level item, hierarchical exactly like Playlists
    //   (issue #1751).  The Apple symbol goes on THIS item and nowhere below it, the same way
    //   the Tracks and Playlists icons sit on their top-level item alone -- being in this
    //   section is what identifies a playlist as Apple's, so repeating the mark on every child
    //   says nothing extra.
    // These names come out of allAppleMusicPlaylists rather than off the disk, and their tracks
    //   live in pathStackNewApplePlaylists, which getAppleMusicInfo() filled on the last resync
    //   and which we deliberately do NOT clear at the top of this function.
    if (prefsManager.GetenableAppleMusic()) {
        QStringList appleMusicPlaylists;
        for (const QStringList &list : std::as_const(allAppleMusicPlaylists)) {
            if (!list.isEmpty()) {
                appleMusicPlaylists.append(list.first()); // hierarchical playlist name, e.g. "Flor/Christmas"
            }
        }

        appleMusicPlaylists.removeDuplicates(); // one entry per TRACK comes in, and we want one per PLAYLIST
        appleMusicPlaylists.sort(Qt::CaseInsensitive);

        // If nothing came back -- the user has no playlists, or Music isn't set up on this Mac --
        //   don't put up an empty section for them to click on.
        if (!appleMusicPlaylists.isEmpty()) {
            QTreeWidgetItem *appleMusicItem = new QTreeWidgetItem();
            appleMusicItem->setText(0, kCharStarStringAppleMusic);
            appleMusicItem->setIcon(0, QIcon(":/graphics/icons8-apple-48.png"));
            ui->treeWidget->addTopLevelItem(appleMusicItem);
            styleTreeSection(appleMusicItem);

            for (const auto &hierName : std::as_const(appleMusicPlaylists)) {
                QTreeWidgetItem *leafItem = addPlaylistToTree(appleMusicItem, hierName);

                // Smart Apple Music playlists look exactly like static ones here (both read-only,
                //   both imported the same way), but their contents are maintained by Music and
                //   can change between resyncs, so say so in a tooltip (issue #1740).
                if (allAppleMusicSmartPlaylistNames.contains(hierName)) {
                    leafItem->setToolTip(0, "Apple Music smart playlist - contents are maintained by Music");
                }
            }
        }
    }

    // --------------------------------------------------------------------
    // PUT BACK THE USER'S EXPANDED ITEMS AND HIGHLIGHT (issue #1774) ----------
    // Items the user has never expanded (e.g. a new playlist folder) come out collapsed.  A
    //   first-time user gets Tracks and Playlists expanded, from the pref's default value.
    QTreeWidgetItem *previousCurrentItem = nullptr;
    for (QTreeWidgetItemIterator it(ui->treeWidget); *it; ++it) {
        QString path = treeItemPath(*it);
        if (path == previousCurrentPath) {
            previousCurrentItem = *it;
        }
        if ((*it)->childCount() > 0) {
            (*it)->setExpanded(treeWidgetExpandedPaths.contains(path));
        }
    }

    // Re-highlighting the item must not go through on_treeWidget_itemSelectionChanged(), which
    //   would clear the search field and reload the songTable -- the songTable is still showing
    //   what this item selected, so there is nothing to reload.
    // If the item is gone (e.g. the playlist was just deleted), nothing is highlighted, which is
    //   what clear() left us with anyway.
    if (previousCurrentItem != nullptr) {
        const QSignalBlocker blocker(ui->treeWidget);
        ui->treeWidget->setCurrentItem(previousCurrentItem);
    }

    rebuildingTreeWidget = false;
}


void MainWindow::on_treeWidget_itemSelectionChanged()
{
    QList<QTreeWidgetItem *> items = ui->treeWidget->selectedItems();
    if (items.length() > 0) {
        QTreeWidgetItem *thisItem = items[0];
        QTreeWidgetItem *maybeParentsItem = thisItem->parent();

        if (thisItem != nullptr) {
            QString theText = thisItem->text(0);
            if (!doNotCallLoadMusicList) {
                ui->search->setText(""); // clear the search to show all Local Tracks
                if (theText == kCharStarStringTracks) {
                    loadMusicList(pathStack, kCharStarStringTracks, true, false);  // show MUSIC
                    return;
                } else if (theText == kCharStarStringPlaylists) {
                    loadMusicList(pathStackPlaylists, kCharStarStringPlaylists, true, false);  // show PLAYLISTS
                    return;
                } else if (theText == kCharStarStringAppleMusic) {
                    // Every Apple Music track, de-duped: loadMusicList() takes the whole stack
                    //   for a top-level item, and collapses a song that is on several playlists
                    //   down to one row (issue #1750).
                    loadMusicList(pathStackNewApplePlaylists, kCharStarStringAppleMusic, true, false);  // show APPLE MUSIC
                    return;
                }
            }
        }

        // let's get the full path of the thing the user clicked on, e.g. "Playlists/Jokers/2024/Jokers_2024.01.12"
        // thisItem is a pointer to a QTreeWidgetItem, which is what we clicked on

        QString treePath = thisItem->text(0);
        QTreeWidgetItem *parent = thisItem->parent();
        while (parent != nullptr) {
            treePath = parent->text(0) + "/" + treePath;
            parent = parent->parent();
        }


        if (thisItem->childCount() > 0) {
            treePath += "/"; // SLASH AT THE END MEANS THIS IS NOT A LEAF, SO USE treePath/* to search
        }


        QString shortTreePath = treePath;
        const QRegularExpression firstItem("^.*?/");
        shortTreePath.replace(firstItem, "");

        // clicked on some item (not a top level category) -------
        if (maybeParentsItem == nullptr) {
            ui->search->setText(""); // clear the search to show all Tracks
            if (!doNotCallLoadMusicList) {
                currentTreePath = "Tracks/";
                loadMusicList(pathStack, kCharStarStringTracks, true, false);  // show MUSIC TRACKS
            }
        } else {
            ui->search->setText(""); // clear the search to show all Tracks
            if (!doNotCallLoadMusicList) {
                currentTreePath = treePath; // e.g. "Tracks/patter", "Playlists/CPSD/" "Apple Music/CuriousBlend"
                if (treePath.startsWith(kCharStarStringTracks)) {
                    loadMusicList(pathStack, shortTreePath, true, false);  // show MUSIC TRACKS
                } else if (treePath.startsWith(kCharStarStringPlaylists)) {
                    loadMusicList(pathStackPlaylists, shortTreePath, true, false);  // show MUSIC TRACKS
                } else if (treePath.startsWith(kCharStarStringAppleMusic)) {
                    // shortTreePath is the hierarchical Apple Music playlist name, e.g.
                    //   "Flor/Christmas" for a leaf, or "Flor/" for a folder -- which is exactly
                    //   how getAppleMusicInfo() keyed the entries in this stack (issue #1751).
                    loadMusicList(pathStackNewApplePlaylists, shortTreePath, true, false);  // show MUSIC TRACKS
                } else {
                }
            }
        }
    } else {
    }
}

// ===============================================
void MainWindow::customTreeWidgetMenuRequested(QPoint pos) {
    Q_UNUSED(pos)

    QTreeWidgetItem *treeItem = ui->treeWidget->itemAt(pos);

    if (treeItem == nullptr) {
        return; // if you didn't click on an item, fuggedabout it
    }

    QMenu *twMenu = new QMenu(this);
    twMenu->setProperty("theme", currentThemeString);

    // Build full path to the clicked item and determine the top-level category
    QString fullPathToLeaf = treeItem->text(0);
    QTreeWidgetItem *currentItem = treeItem;

    while (currentItem->parent() != NULL)
    {
        fullPathToLeaf = currentItem->parent()->text(0) + "/" + fullPathToLeaf;
        currentItem = currentItem->parent();
    }

    // The top-level category is the root of the path
    QString topLevelCategory = fullPathToLeaf.split("/")[0];

    // Check if this is a top-level item (don't show reveal for these)
    bool isTopLevel = (treeItem->parent() == NULL);

    // Check if this is a leaf node (no children)
    bool isLeafNode = (treeItem->childCount() == 0);

    // The three "Show in palette slot #N" actions, and the greying out that the 0/1/2 palette
    //   slots preference does to them.  All three sections want exactly this, so it lives here
    //   once rather than being pasted a third time for Apple Music (issue #1751).
    // updateRecents is false for the read-only sections: a Track filter and an Apple Music
    //   playlist are not files, and don't belong on the Recent Playlists menu.
    auto addPaletteSlotActions = [this, twMenu](const QString &PlaylistFileName, bool updateRecents) {
        QAction *slotAction[3];
        for (int slot = 0; slot < 3; ++slot) {
            slotAction[slot] = twMenu->addAction(QString("Show in palette slot #%1").arg(slot + 1),
                                                 [this, PlaylistFileName, slot, updateRecents](){
                                                     int songCount;
                                                     loadPlaylistFromFileToPaletteSlot(PlaylistFileName, slot, songCount);
                                                     if (updateRecents) {
                                                         updateRecentPlaylistsList(PlaylistFileName);
                                                     }
                                                 }
                                                 );
        }

        // Hold on to the QActions rather than indexing twMenu->actions(), which only worked
        //   because these happened to be the first three items in the menu.
        if (ui->action0paletteSlots->isChecked()) {
            slotAction[0]->setEnabled(false);
            slotAction[1]->setEnabled(false);
            slotAction[2]->setEnabled(false);
        } else if (ui->action1paletteSlots->isChecked()) {
            slotAction[1]->setEnabled(false);
            slotAction[2]->setEnabled(false);
        } else if (ui->action2paletteSlots->isChecked()) {
            slotAction[2]->setEnabled(false);
        }
    };

    // Handle based on the section
    if (topLevelCategory == kCharStarStringAppleMusic) {
        // Apple Music section (issue #1751).  Read-only, because ITLibrary has no write API and
        //   there is no .csv file behind any of this: a leaf playlist can be shown in a palette
        //   slot, and that is all.  Nothing to reveal in the Finder, nothing to move to the Trash.
        if (!isTopLevel && isLeafNode) {
            QString relativePath = fullPathToLeaf;
            relativePath.remove(0, QString(kCharStarStringAppleMusic).length() + 1); // + 1 for the "/"

            // A fake /Apple Music/ path, which loadPlaylistFromFileToPaletteSlot() dispatches to
            //   loadAppleMusicPlaylistToSlot().  No such file exists, and none is ever written.
            QString PlaylistFileName = musicRootPath + APPLE_MUSIC_PATH_PREFIX + relativePath + CSV_FILE_EXTENSION;
            addPaletteSlotActions(PlaylistFileName, false);
        }
    } else if (topLevelCategory == kCharStarStringPlaylists) {
        // Playlists section
        if (!isTopLevel) {
            // Remove "Playlists/" prefix to get relative path
            QString relativePath = fullPathToLeaf;
            relativePath.remove(0, QString("Playlists/").length());

            if (isLeafNode) {
                // Every leaf here is a local SquareDesk .csv playlist.  Apple Music playlists used
                //   to land in this branch too, and were picked out by the Apple symbol in their
                //   name; they have their own section now (issue #1751).
                QString PlaylistFileName = musicRootPath + "/playlists/" + relativePath + CSV_FILE_EXTENSION;

                // Add palette slot menu items
                addPaletteSlotActions(PlaylistFileName, true);

                // Add separator before reveal action
                twMenu->addSeparator();

                // Add "Reveal Playlist in Finder"
                twMenu->addAction("Reveal Playlist in Finder",
                                  [this, PlaylistFileName](){
                                      QString pathToReveal = PlaylistFileName;
                                      QFileInfo fileInfo(pathToReveal);

                                      // If .csv doesn't exist, reveal the folder instead
                                      if (!fileInfo.exists()) {
                                          pathToReveal = fileInfo.absolutePath();
                                      }

                                      QFileInfo finalFileInfo(pathToReveal);

                                      if (finalFileInfo.exists()) {
                                          showInFinderOrExplorer(pathToReveal);
                                      }
                                  }
                                  );

                twMenu->addSeparator();

                // Add "Move Playlist to Trash"
                twMenu->addAction("Move Playlist to Trash",
                                  [this, PlaylistFileName, relativePath](){
                                      QMessageBox msgBox;
                                      msgBox.setText("Playlist \"" + relativePath + "\" will be moved to the Trash.\nThis operation cannot be undone.");
                                      msgBox.setIcon(QMessageBox::Question);
                                      msgBox.setStandardButtons(QMessageBox::No | QMessageBox::Yes);
                                      msgBox.setDefaultButton(QMessageBox::No);
                                      int ret = msgBox.exec();

                                      if (ret != QMessageBox::Yes) {
                                          return;
                                      }

                                      // If this playlist is loaded in a palette slot, save any pending
                                      //  modifications first (so the trashed file is fully recoverable),
                                      //  then clear that slot.
                                      clearDuplicateSlots(relativePath);

                                      if (QFile::moveToTrash(PlaylistFileName)) {
                                          removeFromRecentPlaylistsList(PlaylistFileName);
                                          updateTreeWidget();

                                          // the songTable may be showing the contents of the now-deleted
                                          //  playlist (right-click selected it), so go back to showing all Tracks,
                                          //  like at app-start time
                                          currentTreePath = "Tracks/";
                                          ui->treeWidget->setCurrentItem(treeWidgetTrackItem()); // triggers reload of songTable

                                          ui->statusBar->showMessage(QString("Moved playlist \"%1\" to the Trash").arg(relativePath));
                                      } else {
                                          ui->statusBar->showMessage(QString("ERROR: could not move playlist \"%1\" to the Trash").arg(relativePath));
                                      }
                                  }
                                  );
            } else {
                // NON-LEAF node: this is a folder containing playlists
                QString folderPath = musicRootPath + "/playlists/" + relativePath;

                // Add "Reveal Folder in Finder"
                twMenu->addAction("Reveal Folder in Finder",
                                  [this, folderPath](){
                                      QFileInfo fileInfo(folderPath);

                                      if (fileInfo.exists()) {
                                          showInFinderOrExplorer(folderPath);
                                      }
                                  }
                                  );
            }
        }
    } else if (topLevelCategory == kCharStarStringTracks) {
        // Tracks section
        if (!isTopLevel) {
            // Remove "Tracks/" prefix to get relative path
            QString relativePath = fullPathToLeaf;
            relativePath.remove(0, QString("Tracks/").length());

            QString folderPath = musicRootPath + "/" + relativePath;

            if (isLeafNode) {
                // Track Filter leaf: use the fake path that identifies this filter
                QString TrackFilterFileName = musicRootPath + "/" + fullPathToLeaf + ".csv";

                addPaletteSlotActions(TrackFilterFileName, false);

                twMenu->addSeparator();
            }

            // Add "Reveal Folder in Finder"
            twMenu->addAction("Reveal Folder in Finder",
                              [this, folderPath](){
                                  QFileInfo fileInfo(folderPath);

                                  if (fileInfo.exists()) {
                                      showInFinderOrExplorer(folderPath);
                                  }
                              }
                              );
        }
    }

    twMenu->popup(QCursor::pos());
    twMenu->exec();

    // delete(twMenu);
}


void MainWindow::on_treeWidget_itemDoubleClicked(QTreeWidgetItem *treeItem, int column)
{
    Q_UNUSED(treeItem)
    Q_UNUSED(column)
}

// The File > "Resync with Apple Music" menu item is meaningless when the user has turned
//   Apple Music sync off in Preferences > Apple Music, so hide it entirely in that case
//   (issue #1740).  Call this at startup, and again whenever the Prefs dialog is accepted.
void MainWindow::updateAppleMusicMenuItems()
{
    ui->actionResync_to_Apple_Music->setVisible(prefsManager.GetenableAppleMusic());
}

void MainWindow::on_actionResync_to_Apple_Music_triggered()
{
    ui->statusBar->showMessage("Getting playlist info from Apple Music...");
    qApp->processEvents();
    invalidateAppleMusicImport(); // this is the one place the user asks for a fresh read, by name (issue #1784)
    findMusic(musicRootPath, true);
    loadMusicList(nullptr, currentTypeFilter, true, true);
    filterMusic();
    refreshAllPlaylists();
    adjustFontSizes();
    QString msg1 = QString("Songs found: %1").arg(QString::number(pathStack->size()));
    ui->statusBar->showMessage(msg1);
}
